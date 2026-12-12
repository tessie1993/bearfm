#!/usr/bin/env python3
"""bearfm's sample pack: modules/bear_sample/data/bear-samples.bin.

A data pack in fm1-dock's sense (firmware/dock/hb_module.h, "Data packs"): the host finds it by
name with hb_host_t.pack_find and the sampler reads it in place from flash, never through RAM.
Add and remove it as the synth is:

    python3 tools/gen_bear_pack.py                       # the committed pack
    tools/hbmod.py --pack BEAR-SMP modules/bear_sample/data/bear-samples.bin
    tools/dock.py deploy build/modules/BEAR-SMP.dock     # or the page's catalog

The file is a deterministic synthesis of six short one-shots, so the scaffold has something to
play with no assets and no network. Replace it with your own recordings by dropping 16-bit mono
WAV data in the same format (see BEAR_PACK below); keep the .bin under 272 KiB.

Layout (little-endian):
    header  16 B  'BSMP', version 1, n entries, reserved
    entry   40 B  name[12], off, len, loop, loop_len, root, flags, rate
    samples      16-bit mono at each entry's off, 4-byte aligned, from the start of the file"""
import math
import random
import struct
import sys
from pathlib import Path

MAGIC = 0x504D5342                       # 'BSMP'
FS = 44100
OUT = Path(__file__).resolve().parents[1] / "modules" / "bear_sample" / "data" / "bear-samples.bin"
ROOT = 60                                # every one-shot sits on C4


def env(n, a, d, s, r):
    """attack in a samples, decay to s, release at the end (a simple AD in + out)"""
    out = []
    for i in range(n):
        if i < a:
            v = i / max(a, 1)
        elif i < a + d:
            v = 1.0 - (1.0 - s) * (i - a) / max(d, 1)
        elif i < n - r:
            v = s
        else:
            v = s * (n - i) / max(r, 1)
        out.append(v)
    return out


def kick():
    n = int(0.18 * FS)
    out = []
    for i in range(n):
        t = i / FS
        f = 130 * math.exp(-t * 24) + 45
        v = math.sin(2 * math.pi * f * t) * (1 if t < 0.002 else min(1, 0.7 + 20 * (0.002 - t) * 0))
        v *= math.exp(-t * 9)
        out.append(v + 0.15 * math.sin(2 * math.pi * 45 * t) * math.exp(-t * 14))
    return out


def snare():
    n = int(0.14 * FS)
    rng = random.Random(7)
    e = env(n, 20, int(0.05 * FS), 0.25, int(0.06 * FS))
    return [(0.6 * rng.uniform(-1, 1) + 0.4 * math.sin(2 * math.pi * 190 * i / FS)) * e[i] for i in range(n)]


def hat():
    n = int(0.07 * FS)
    rng = random.Random(11)
    e = env(n, 5, int(0.02 * FS), 0.1, int(0.03 * FS))
    return [rng.uniform(-1, 1) * e[i] for i in range(n)]


def bass():
    n = int(0.30 * FS)
    e = env(n, 60, int(0.15 * FS), 0.6, int(0.08 * FS))
    out = []
    for i in range(n):
        t = i / FS
        s = math.sin(2 * math.pi * 110 * t) + 0.5 * math.sin(2 * math.pi * 220 * t)
        out.append(s / 1.5 * e[i])
    return out


def chord():
    n = int(0.45 * FS)
    e = env(n, 200, int(0.2 * FS), 0.5, int(0.2 * FS))
    f = [261.63, 329.63, 392.00, 523.25]
    return [sum(math.sin(2 * math.pi * k * i / FS) for k in f) / 4 * e[i] for i in range(n)]


def vowel():
    """a formant 'ah': a saw through three resonators"""
    n = int(0.35 * FS)
    e = env(n, 80, int(0.15 * FS), 0.7, int(0.12 * FS))
    out = []
    for i in range(n):
        t = i / FS
        s = sum(math.sin(2 * math.pi * 130 * k * t) / k for k in range(1, 24))
        for fc, g in ((730, 1.0), (1090, 0.6), (2440, 0.3)):
            s = s  # the resonators are a filter, not an addition: a rough version below
        out.append(s * e[i])
    # a crude three-pole resonator over the saw
    x = out
    y = [0.0] * n
    for fc, gain in ((730.0, 0.55), (1090.0, 0.3), (2440.0, 0.15)):
        a = math.exp(-2 * math.pi * fc / FS)
        b = 1 - a
        acc = 0.0
        for i in range(n):
            acc = a * acc + b * x[i]
            y[i] += acc * gain
    m = max(abs(v) for v in y) or 1
    return [v / m for v in y]


def to16(v):
    return [max(-32767, min(32767, int(round(x * 30000)))) for x in v]


def build():
    sets = [("KICK", kick(), 1.0), ("SNARE", snare(), 1.0), ("HAT", hat(), 1.0),
            ("BASS", bass(), 2.0), ("CHORD", chord(), 1.0), ("VOX", vowel(), 1.0)]
    entries, blobs, off = [], b"", 16 + 40 * len(sets)
    for name, w, gain in sets:
        pcm = to16([x * gain for x in w])
        data = struct.pack("<%dh" % len(pcm), *pcm)
        pad = (-off) % 4                     # every sample starts 4-byte aligned: no unaligned reads
        blobs += b"\0" * pad
        off += pad
        entries.append((name, off, len(pcm), 0xFFFFFFFF, 0, ROOT, 0, FS))
        blobs += data
        off += len(data)
    head = struct.pack("<IIII", MAGIC, 1, len(entries), 0)
    body = b"".join(struct.pack("<12sIIIIIII", e[0].encode(), *e[1:]) for e in entries)
    return head + body + blobs


def main():
    b = build()
    check = "--check" in sys.argv
    if check:
        sys.exit(0 if OUT.read_bytes() == b else "bear-samples.bin differs: run tools/gen_bear_pack.py")
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_bytes(b)
    print(f"{OUT}: {len(b)} B, {struct.unpack_from('<I', b, 8)[0]} samples")


if __name__ == "__main__":
    main()
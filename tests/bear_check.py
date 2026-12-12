#!/usr/bin/env python3
"""bearfm's host-side render check (tests/bear_host.c).

Builds each engine on this computer, renders its chord phrase to a WAV and checks what came out:
it sounds, it is not clipped, it has no DC worth the name, and it dies away after the keys are let
go. No FM-1, no toolchain, no hardware: the engine's host is the whole of what runs on the FM-1's
audio path, so a render here is the render there.

    python3 tests/bear_check.py           # -> build/host/bear-<engine>.wav, and the numbers
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
OUT = SRC / "build" / "host"
CC = "cc" if Path("/usr/bin/cc").exists() else "gcc"
ENGINES = {
    "wavetable": ("modules/bear_lib/eng_wavetable.c", None),
    "sample": ("modules/bear_lib/eng_sample.c", "modules/bear_sample/data/bear-samples.bin"),
    "fm": ("modules/bear_lib/eng_fm.c", None),
}
FLAGS = ["-O2", "-Wall", "-Wextra", "-Wno-unused-parameter",
         "-Imodules/bear_lib", "-Imodules/bear_lib/gen", "-Iengines/src"]
# (the render's RMS needs sqrt: -lm goes after the objects, or the linker has already passed it)
LIBS = ["-lm"]


def build(name, eng):
    OUT.mkdir(parents=True, exist_ok=True)
    exe = OUT / f"bear-{name}"
    cmd = [CC, *FLAGS, "-o", str(exe), "tests/bear_host.c",
           "modules/bear_lib/bear_host.c", eng, *LIBS]
    r = subprocess.run(cmd, cwd=SRC, capture_output=True, text=True)
    if r.returncode:
        print(r.stdout + r.stderr)
        raise SystemExit(f"bear_check: {name}: the build failed")
    if r.stderr.strip():
        print(r.stderr.strip())
    return exe


def render(name, exe, pack):
    wav = OUT / f"bear-{name}.wav"
    cmd = [str(exe), str(wav)] + ([pack] if pack else [])
    r = subprocess.run(cmd, cwd=SRC, capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"bear_check: {name}: the render failed\n{r.stderr}")
    return wav, [t for t in r.stdout.split() if "=" in t or t.replace(".", "").replace("-", "").isdigit()]


def stats(wav):
    """peak, rms, dc over the whole file, and the rms of its attack, first and last second"""
    b = wav.read_bytes()
    assert b[:4] == b"RIFF" and b[8:12] == b"WAVE", "not a WAV"
    n = struct.unpack_from("<I", b, 40)[0] // 4          # frames
    pcm = struct.unpack_from(f"<{2 * n}h", b, 44)
    peak = rms = dc = 0.0
    head = tail = atk = 0.0
    fs, atk_n, head_n, tail_n = 44100, 0, 0, 0
    for i, v in enumerate(pcm):
        f = i // 2
        peak = max(peak, abs(v))
        dc += v
        rms += v * v
        if f < fs // 8:
            atk += v * v
            atk_n += 1
        elif f < fs:
            head += v * v
            head_n += 1
        elif f >= n - fs:
            tail += v * v
            tail_n += 1
    count = len(pcm)
    return {"peak": peak, "rms": (rms / count) ** 0.5, "dc": dc / count,
            "atk": (atk / atk_n) ** 0.5 if atk_n else 0.0,
            "head": (head / head_n) ** 0.5 if head_n else 0.0,
            "tail": (tail / tail_n) ** 0.5 if tail_n else 0.0, "frames": n}


def main():
    bad = 0
    print(f"{'engine':<10} {'peak':>6} {'atk':>7} {'head':>7} {'tail':>7} {'dc':>8}")
    for name, (eng, pack) in ENGINES.items():
        exe = build(name, str(SRC / eng))
        wav, _ = render(name, exe, pack)
        s = stats(wav)
        print(f"{name:<10} {s['peak']:6.0f} {s['atk']:7.0f} {s['head']:7.0f} {s['tail']:7.0f} "
              f"{s['dc']:8.2f}")
        why = []
        if not 2000 < s["peak"] < 32767:
            why.append(f"peak {s['peak']:.0f} is not a sounding, unclipped voice")
        if s["atk"] < 1000:
            why.append(f"the attack is {s['atk']:.0f} rms: the chord does not sound")
        if s["rms"] < 200:
            why.append(f"rms {s['rms']:.0f}: nothing sounds")
        if abs(s["dc"]) > 0.02 * s["peak"]:
            why.append(f"dc {s['dc']:.2f} is {100 * s['dc'] / s['peak']:.2f} % of the peak")
        if s["tail"] > 0.4 * s["head"]:
            why.append(f"the tail is {s['tail']:.0f} against {s['head']:.0f}: the release is late")
        if why:
            bad += 1
            for w in why:
                print(f"  FAIL {name}: {w}")
        else:
            print(f"  ok   {name}: {s['frames']} frames")
    raise SystemExit(1 if bad else 0)


if __name__ == "__main__":
    main()
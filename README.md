# bearfm

A starting point for your own firmware on the **M-VAVE FM-1**: a synthesizer whose sound is three
engines you can read in an afternoon — a **wavetable**, a **sampler** and a four-operator **FM** —
over the plumbing that makes an FM-1 firmware an instrument.

<p align="center"><em>27 keys · 7 encoders · 240 x 240 · USB MIDI and audio · TRS MIDI in · installs over USB, recovers with OCT-</em></p>

bearfm is built on [fm1-dock](https://github.com/joakimeriksson/fm1-dock) (Joakim Eriksson,
GPL-3.0-only), which is built on [Dinghy](https://github.com/zvenson/dinghy), on the platform of
[Felucca](https://github.com/hugelton/Felucca) as [SLOOP](https://github.com/isod89/sloop-fm1)
carries it. The three engines are bearfm's own, written on the fixed-point helpers of
[Felucca-Engines](https://github.com/hugelton/Felucca-Engines) (MIT), which this repository carries
as a submodule at `engines/`.

Not affiliated with M-VAVE or JieLi. Installing firmware is at your own risk.

## What you get

| | |
| --- | --- |
| **A host that already works** | updates over USB, the USB rescue (hold **OCT-** at power-on), USB MIDI in and out, TRS MIDI in, USB audio, the panel (keys with velocity and pressure, knobs, LEDs), the 240 x 240 screen, flash storage, a crash screen and a render-load guard. Written once, by fm1-dock. |
| **Three engines, ~1 400 lines in all** | `modules/bear_lib/`: an `engine_t` each in the Felucca-Engines sense — its parameters, its presets, its per-voice render. Read [docs/ENGINES.md](docs/ENGINES.md) and change one. |
| **One front end** | the same panel and screen for all three, taken from the engine's own parameter descriptors: a new engine needs no new screen code. |
| **The DSP already written** | oscillators, the trapezoidal state-variable filter, soft clipping, the pitch tables: `engines/` (MIT), used as it comes. |
| **Tests that run here** | `python3 tests/bear_check.py` builds each engine on your computer and checks the render: it sounds, it is not clipped, it has no DC worth the name, and it dies away after the keys are let go. No FM-1, no toolchain, no hardware. |

## The engines

| Module | Engine | What it is |
| --- | --- | --- |
| `modules/bear_wavetable` | WAVETABLE | one of sixteen single cycles per voice, blended into the next, through a trapezoidal SVF; a detuned unison copy; the envelope over the cutoff |
| `modules/bear_sample` | SAMPLE | one-shots from a data pack, read in place from flash: tune, loop, reverse, a start offset, a filter, drive |
| `modules/bear_fm` | FM | four operators, six routings, feedback, all in fixed point; four levels are the depths |

Each is a directory of C plus a `module.cfg`, and each is a module of the host's: hold **HOME** on
the FM-1 to pick another one, with no reflashing. `modules/sine` is the fallback the host builds in
when a module fails, and the smallest one to copy.

## Read this first

| | |
| --- | --- |
| [docs/ENGINES.md](docs/ENGINES.md) | how the engines are put together, and how to write a fourth |
| [docs/BUILDING.md](docs/BUILDING.md) | the toolchain, the build, the install, the emulator |
| [docs/API.md](docs/API.md) | everything the host gives a module (fm1-dock's, unchanged) |
| [docs/RULES.md](docs/RULES.md) | the chip's rules and what the build refuses (fm1-dock's, unchanged) |
| [docs/MAKE-IT-YOURS.md](docs/MAKE-IT-YOURS.md) | your name, your package identity, a release, the Firmware Hub |

## Build it

You need Linux on x86-64 (or macOS / Windows with Docker or WSL), Python 3 with Pillow, the JieLi
toolchain and three files of the JieLi AC79 SDK. Everything is in [BUILDING.md](BUILDING.md):

```sh
pip3 install Pillow mido python-rtmidi
tools/get_toolchain.sh                                  # JieLi's clang for the chip
git clone --depth 1 --branch AC79NN_SDK_V1.2.1_2023-12-13 \
    https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git ~/fw-AC79_AIoT_SDK
git submodule update --init --recursive                 # engines/ (Felucca-Engines, MIT)
./build.sh                                              # -> build/bearfm.fwsc
```

Hear the engines without an FM-1, in seconds:

```sh
python3 tests/bear_check.py        # renders each engine's chord phrase and checks it
```

Then, with the FM-1 plugged in over USB:

```sh
python3 tools/fm1_install.py build/bearfm.fwsc
```

## The layout

```
firmware/          the host: dock.c (the module host), platform.c (Dinghy's platform), hal/, loader/
modules/
  sine/            the fallback: 4-voice sine, and the smallest module to copy
  bear_lib/        the engines, the engine host and the front end, shared by all three
    bear_host.c    the engine host: parts, voices, ADSR, the control-rate block loop
    eng_*.c        the three engines, an engine_t each
    bear_panel.c   the panel and the screen
    gen/           the tables, generated and committed (tools/gen_bear_tables.py, fe_tables.h)
  bear_wavetable/  bear_wavetable.c + module.cfg
  bear_sample/     bear_sample.c + module.cfg + data/ (the sample pack)
  bear_fm/         bear_fm.c + module.cfg
engines/           Felucca-Engines (MIT, git submodule): dsp.c, felucca_engine.h, the table generator
tests/             bear_check.py, bear_host.c (the host-side render), and fm1-dock's own suites
tools/             build.py, hbmod.py (build a module), dock.py (deploy, logs, banks), fm1_install.py
docs/              ENGINES.md (new here) and fm1-dock's API, RULES and MAKE-IT-YOURS
```

## Licence

GPL-3.0-only, as the firmware it is built from: you may change and share it, and whoever gets
bearfm gets its source. Who made what, file by file, and the third-party parts:
[LICENSING.md](LICENSING.md). The engines' DSP layer, `engines/`, stays MIT.
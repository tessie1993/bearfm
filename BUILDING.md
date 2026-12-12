# Building bearfm

bearfm builds firmware for the M-VAVE FM-1 (and, with `--board smk37`, the M-VAVE SMK-37 family).
Host-side tests are development tools, not supported application platforms.

The build makes three files in `build/`:

| File | What |
| --- | --- |
| `bearfm.bin` | the firmware app: the host, the slot table and the three modules |
| `loader/ota.bin` | the update loader |
| `bearfm.fwsc` | the installable package (app + loader) |

## The engines, without any of this

The engines' host (`modules/bear_lib/bear_host.c`) is the whole of what runs on the FM-1's audio
path, so it runs on your computer too. No toolchain, no hardware, seconds:

```sh
python3 tests/bear_check.py
```

builds each engine, renders a chord phrase to `build/host/bear-<engine>.wav` and checks it: it
sounds, it is not clipped, it has no DC worth the name, and it dies away after the keys are let go.
That is the loop to work in while changing a sound.

Dinghy's own host mode still works as well (the platform, on the computer, as a screen and a WAV):

```sh
sh tests/run_host.sh          # -> build/host/dinghy.wav and the screens as PNG
```

## Get the source

Two parts are git submodules: the engines (`engines/`, [Felucca-Engines](https://github.com/hugelton/Felucca-Engines),
MIT) and — through fm1-dock's layout, used in place — the hardware layer. Clone with
`--recurse-submodules`:

```sh
git clone --recurse-submodules https://github.com/<you>/bearfm
```

In a clone made without it, run `git submodule update --init` once. Without `engines/` the build
stops with "fe_tables.h: No such file or directory".

## Prerequisites

Linux on x86-64 builds natively. On macOS (or Windows) each tool runs in a `linux/amd64` Docker
container, so you need Docker or WSL running.

- Python 3 with Pillow, mido and python-rtmidi: `pip3 install Pillow mido python-rtmidi`
  (the UI font and icons are rasterised at build time; the installer needs mido)
- The JieLi Linux toolchain (clang 4.0.1 for pi32v2, from JieLi's package server):

  ```sh
  tools/get_toolchain.sh            # installs to ~/.jieli/toolchain
  ```

- The JieLi AC79 SDK (Apache-2.0). The package uses three of its files
  (`cpu/wl82/tools/uboot.boot`, `cfg_tool.bin`, `cfg/eq_cfg_hw.bin`); they are not part of this tree:

  ```sh
  git clone --depth 1 --branch AC79NN_SDK_V1.2.1_2023-12-13 \
      https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git ~/fw-AC79_AIoT_SDK
  ```

## Build and install

```sh
./build.sh                                       # -> build/bearfm.fwsc with the three modules
python3 tools/fm1_install.py build/bearfm.fwsc   # over USB; asks before it writes
python3 tools/fm1_install.py --info              # what runs on the connected FM-1
```

`JIELI_TOOLCHAIN` and `AC79_SDK` override the default locations (`~/.jieli/toolchain`,
`~/fw-AC79_AIoT_SDK`). From the browser instead, use the web installer of any firmware on the
[FM-1 Firmware Hub](https://thefirmwarehub.com): bearfm answers its updater like every firmware
there, so you can always go back.

`./build.sh --release 0.1.0` makes a release build: the package is `build/bearfm-0.1.0.fwsc` and
the version string `v0.1.0`.

Build options are the environment's (`0` or `1`, defaults in `firmware/src/felucca.c` and
`core.h`, all fm1-dock's): `FELUCCA_FLASH`, `FELUCCA_OTA`, `FELUCCA_CDC`, `FELUCCA_UAC`,
`FELUCCA_UAC_48K`, `FELUCCA_CPU2`, `FELUCCA_UART`, `FELUCCA_ICONS`, `FELUCCA_FM4`,
`FELUCCA_ADPCM`. See `docs/API.md` for what the host gives a module and `docs/RULES.md` for what
the build refuses (no float, no 64-bit division, no register access outside `hal/`).

## The modules

```sh
tools/hbmod.py modules/bear_wavetable                       # -> build/modules/bear_wavetable.dock
tools/hbmod.py --pack BEAR-SMP modules/bear_sample/data/bear-samples.bin
tools/dock.py deploy build/modules/bear_fm.dock             # into the running FM-1, over USB
tools/dock.py info                                          # the build, the board, the room
```

A module is a directory of C plus `module.cfg` (`name`, `version`, `sources`, `includes`,
`cflags`, `needs` for data packs). `modules/sine/sine.c` is the smallest one to copy.
`docs/ENGINES.md` has the engine interface and how to write a fourth.

## When it goes wrong

- **A module crashes twice at boot:** the host skips it and plays the sine, so you can still install
  a fix. **OCT-** at power-on is the USB rescue with no sound at all.
- **The build refuses:** `docs/RULES.md` says why each check matters.
- **Back to another firmware:** the [FM-1 Firmware Hub](https://thefirmwarehub.com) in Chrome or
  Edge installs any of them over the same USB path.

## Note on the tools

`tools/build.py`, `hbmod.py`, `dock.py`, `fm1_install.py`, `hbdeploy.py` and `probe.py` are
fm1-dock's (Joakim Eriksson, GPL-3.0-only), unchanged apart from the app's name and identity.
Their help text and `--info` output say `fm1-dock` where they mean the host; that is the host, and
it is in `LICENSING.md` as such.
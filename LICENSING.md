# Licensing

bearfm is **GPL-3.0-only**, as the firmware it is built from: you may change and share it, and
whoever gets bearfm gets its source.

Who made what, file by file:

| Part | By | Licence |
| --- | --- | --- |
| `firmware/` (the host: `dock.c`, `platform.c`, the `hal/` chip layer, the loader, `ota.c`, `usb.c`, the test suites in `tests/`) | Joakim Eriksson ([fm1-dock](https://github.com/joakimeriksson/fm1-dock), 2026), on the platform of Felucca (Leo Kuroshita, Hügelton Instruments) as SLOOP (isod89) carries it, with Dinghy (zvenson) underneath | GPL-3.0-only |
| `modules/bear_lib/` (the three engines, `bear_host.c`, `bear_panel.c`), `modules/bear_wavetable/`, `modules/bear_sample/`, `modules/bear_fm/`, `tools/gen_bear_tables.py`, `tools/gen_bear_pack.py`, `tests/bear_host.c`, `tests/bear_check.py`, `README.md`, `BUILDING.md`, `docs/ENGINES.md` | bearfm | GPL-3.0-only |
| `engines/` — Felucca-Engines: `dsp.c`, `felucca_engine.h`, the shared tables and their generator | Leo Kuroshita (Hügelton Instruments) | **MIT**, see `engines/LICENSE` |
| The JieLi AC79 SDK files the build fetches (`uboot.boot`, `cfg_tool.bin`, `cfg/eq_cfg_hw.bin`) | Jieli Technology | Apache-2.0, fetched by `tools/get_toolchain.sh`, never committed here |
| The font rasterised into `firmware/gen/felucca_font.h` | Terminus (SIL OFL 1.1), see `assets/fonts/` | SIL OFL 1.1 |
| `modules/sine/sine.c` | zvenson (Dinghy) | GPL-3.0-only |

**The engines' DSP layer stays MIT.** GPL-3.0 has no trouble with it: the firmware as a whole is
GPL-3.0-only, and the files of `engines/` keep their own licence, exactly as Felucca's README
records for the same arrangement. If you would rather not carry MIT code in a GPL firmware, drop
the submodule and write the three engines against your own helpers — the engine interface
(`engines/src/felucca_engine.h`) is the contract either way.

## Notices

- bearfm is an unofficial, community project. It is **not affiliated with, endorsed by, or
  connected to M-VAVE or JieLi**. Product and company names belong to their owners.
- Installing firmware on an FM-1 is at your own risk. The build refuses what would brick a unit
  (see `docs/RULES.md`), and the update path always recovers: hold **OCT-** while switching on for
  the USB rescue, or return to the official firmware from the FM-1 Firmware Hub.
- `fm1-dock`, the host this repository is built on, is GPL-3.0-only: keep its copyright lines, its
  `LICENSING.md` notes and this file's table when you publish.
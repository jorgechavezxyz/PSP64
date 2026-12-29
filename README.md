# PSP64

A Nintendo 64 emulator for the PSP. It is based on DaedalusX64 and carries a reworked recompiler, new graphics code, fixes from
mupen64plus and simpler menus. Maintained by jorgechavezxyz.

**[Download the latest version](https://github.com/jorgechavezxyz/daedalus/releases/latest)** ·
[What changed](CHANGELOG.md) · [Known issues](KNOWN_ISSUES.md) · [Roadmap](ROADMAP.md)

## Speed on a real PSP

100% is the speed of a real N64. These were measured on a PSP at 333 MHz by an automatic test that presses the buttons by itself,
**with sound off**:

| Game | 2026-12-24 (test7) | 2026-12-28 (test17) |
| --- | --- | --- |
| Super Mario 64 | 154% | **166%** |
| Mario Kart 64 | 88% | **101%** |
| Majora's Mask | 100% | **118%** |

- These are averages of one run per game. In Majora's Mask, 7 of 100 seconds were under 95%, the slowest at 40%.
- The numbers are from the code of 1.0.0 RC4. Version 1.0.0 has since only been checked in PPSSPP, which says nothing about PSP speed.
- With sound on it is slower. How much has not been measured yet.

### Compared with DaedalusX64

Not measured yet. [Tools/compare](Tools/compare/README.md) plays the same games, with sound, in the last official release
(DaedalusX64 1.1.8, 2019) and in PSP64 on the same PSP. The results will be added here when it has run.

## What is different from DaedalusX64

- **More games run.** 291 games were run with automatic button presses in PPSSPP, and the ones that stopped were fixed (Killer Instinct
  Gold still freezes now and then). That is not the same as playing them: about 30 have picture faults, and most were only seen for a
  few minutes. See the [survey](COMPATIBILITY-SURVEY.md).
- **Faster.** The recompiler makes shorter code, compiles more instructions, and keeps code it would have thrown away.
- **Better picture.** Fog, clip areas and full texture memory are handled, and there are new microcodes for games that drew nothing.
- **Safer.** A crash that switched the PSP off has not come back since its fix, and save files are written so that a failure cannot destroy the old one.
- **Simpler menus.** Plain names, a short explanation for each setting, and changes are kept when you go back. English and 11 translations, some of
  them incomplete.

## Install

You need a PSP with custom firmware.

1. Unzip the download and copy the `PSP64` folder to `PSP/GAME/` on the memory card (or the PSP Go's storage).
2. Put your own games (`.z64`, `.n64` or `.v64`) in `PSP/GAME/PSP64/Roms`. PSP64 comes without games. Unpack ZIP files first.
3. With ARK, switch on high memory for homebrew. It gives PSP64 all the memory of a PSP-2000, 3000 or Go.

Coming from DaedalusX64? Copy `Roms`, `SaveGames`, `SaveStates` and `ControllerConfigs` from your old folder into the PSP64 folder.
Keep a backup of your saves. Better start with fresh settings: the new defaults are the fastest ones.

## Controls

| N64 | PSP |
| --- | --- |
| Stick | Analog stick |
| A, B, Z | Cross, Square, Triangle |
| L, R, Start | L, R, Start |
| C buttons | Directional buttons |
| Control pad | Circle + directional buttons |
| PSP64's menu | Select |

Other layouts: Game Settings, Controls.

## Settings

The defaults are the fastest settings, so there is nothing to tune first. Two things you may want to change:

- **Sound is off**, because games run faster without it. Switch it on in Game Settings. "On" uses the PSP's second processor.
- **Frame Skip is off.** It shows fewer pictures. Try it in a game that is too slow.

"Load Games: Completely" puts the whole game in memory if it fits, so the memory card is not read while you play. Starting a game takes
longer. If you used an earlier version, your old choice is kept.

## Problems?

Look at [KNOWN_ISSUES.md](KNOWN_ISSUES.md) first. In a report, name the game and its region, your PSP model and firmware, and what you did.

## Build

With the [PSPDEV](https://pspdev.github.io) toolchain:

```sh
export PSPDEV=$HOME/pspdev
export PATH=$PSPDEV/bin:$PATH
sh Tools/package_psp64.sh          # makes packages/PSP64-v1.0.0.zip
```

- [Tools/autotest](Tools/autotest/README.md): the speed test on a PSP. [Tools/compare](Tools/compare/README.md): against DaedalusX64.
- [CONTRIBUTING.md](CONTRIBUTING.md): checks in PPSSPP. Its results are never PSP results.

## Credits and license

PSP64 is Copyright (C) 2026 jorgechavezxyz, and stands on the work of others:

- [DaedalusX64](https://github.com/DaedalusX64/daedalus) by StrmnNrmn and the DaedalusX64 Team. Sound emulation by Azimer.
- StrmnNrmn, DaedalusX64 Team, 71M, Azimer, Exophase, hlide, laxer3A, Lemmy, Lkb, Raphael, Schibo, Zilmar, Kreationz, Howard0Su, Salvy,
  Corn, Chilly Willy, Maxi_Jack, Wally, z2442, MasterFeizz, Xerpi, Rinnegatamante, TheOfficialFloW, TheMrIron2, mrneo240, re4thewin,
  motolegacy and fjtrujy.
- The mupen64plus developers, for the fixes used here, and GLideN64 for the ZSort microcodes.
- GBAdhoc, as an example for the menus. No code was copied.

Released under GPL-2.0-or-later: see [copying.txt](Data/copying.txt). PSP64 is not affiliated with Nintendo or Sony.

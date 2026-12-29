<div align="center">

<img src="docs/images/logo.png" alt="PSP64" width="170">

# PSP64

**Nintendo 64 games on the PSP.**<br>
Clean sound, a fast recompiler, many working games and simple menus.

[![Latest release](https://img.shields.io/github/v/release/jorgechavezxyz/PSP64?label=release&color=257de0)](https://github.com/jorgechavezxyz/PSP64/releases/latest)
[![License: GPL-2.0-or-later](https://img.shields.io/badge/license-GPL--2.0--or--later-008a17)](Data/copying.txt)
![Platform: PSP](https://img.shields.io/badge/platform-PSP-666666)

**[Download](https://github.com/jorgechavezxyz/PSP64/releases/latest)** ·
[Install](#install) · [Speed](#measured-on-a-real-psp) · [Controls](#controls) · [What changed](CHANGELOG.md) · [Known issues](KNOWN_ISSUES.md)

<img src="docs/images/mario64.png" alt="Super Mario 64" width="32%"> <img src="docs/images/mariokart.png" alt="Mario Kart 64" width="32%"> <img src="docs/images/majora.png" alt="Majora's Mask" width="32%">

<sub>Pictures taken by PSP64 on a real PSP.</sub>

</div>

## Measured on a real PSP

PSP64 1.0.0 against DaedalusX64 1.1.8 (2019), the emulator it grew out of: the same PSP, the same games, **sound on**, buttons pressed by a
[script](Tools/compare/README.md). Both programs exactly as released.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/sound-dark.svg">
  <img src="docs/images/sound-light.svg" alt="Broken sound. PSP64: 0.0, 0.2 and 0.4 percent. DaedalusX64 1.1.8: 12.8, 37.2 and 14.2 percent.">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/speed-dark.svg">
  <img src="docs/images/speed-light.svg" alt="Average speed with sound. PSP64: 99.7, 93.3 and 94.7 percent. DaedalusX64 1.1.8: 99.9, 89.8 and 93.0 percent.">
</picture>

- **Sound is where PSP64 is clearly better.** Almost no block of sound breaks off. In the old emulator 13 to 37 of every 100 do.
- **Speed with sound is close.** Super Mario 64 runs at full speed in both. PSP64 is a little faster on average in the two heavier games.
- **The old emulator wins some numbers too:** it spends more seconds at full speed, and PSP64's slowest second in Mario Kart 64 is slower.

<details>
<summary><b>All numbers</b></summary>

| Game, with sound | | DaedalusX64 1.1.8 | PSP64 1.0.0 |
| --- | --- | ---: | ---: |
| **Super Mario 64** | Average speed | 99.9% | 99.7% |
| | Slowest second | 99.9% | 96.6% |
| | Seconds at full speed | 100% | 98% |
| | Pictures per second | 30.0 | 29.9 |
| | Broken sound | 12.8% | **0.0%** |
| **Mario Kart 64** | Average speed | 89.8% | **93.3%** |
| | Slowest second | **68.3%** | 63.3% |
| | Seconds at full speed | **24%** | 21% |
| | Pictures per second | 26.9 | **28.0** |
| | Broken sound | 37.2% | **0.2%** |
| **Majora's Mask** | Average speed | 93.0% | **94.7%** |
| | Slowest second | 20.0% | **48.3%** |
| | Seconds at full speed | **66%** | 56% |
| | Pictures per second | 18.5 | 18.7 |
| | Broken sound | 14.2% | **0.4%** |

- 2026-12-29, 333 MHz, one run per game, each version's own default settings, with sound through the Media Engine. Differences of a few
  percent can be chance.
- 100% is a real N64, and with sound on neither version can go much above it. "Full speed" is 97% or more. "Broken sound" counts blocks
  that contain sound and end in silence; a quiet moment in the music can count too.
- The two versions load at slightly different speeds, so the scenes are a few seconds apart. In Super Mario 64 Mario takes another way.
- [Raw results](results/psp/compare-002/results.txt)

</details>

### Without sound

Sound off lifts the 100% limit and shows how much room there is. PSP64 only, code of 1.0.0 RC4, 2026-12-28:

| Super Mario 64 | Mario Kart 64 | Majora's Mask |
| :---: | :---: | :---: |
| **166%** | **101%** | **118%** |

## Why PSP64

- **More games run.** 291 games were run with automatic button presses in PPSSPP, and the ones that stopped were fixed (Killer Instinct
  Gold still freezes now and then). That is not the same as playing them: about 30 have picture faults, and most were only seen for a
  few minutes. See the [survey](COMPATIBILITY-SURVEY.md).
- **Clean sound.** It hardly breaks off any more, and it can follow the game's speed when a scene is slow.
- **A leaner recompiler.** It makes shorter code, compiles more instructions, and keeps code it would have thrown away.
- **Better picture.** Fog, clip areas and full texture memory are handled, and there are new microcodes for games that drew nothing.
- **Safer.** A crash that switched the PSP off has not come back since its fix, and save files are written so that a failure cannot destroy the old one.
- **Simpler menus.** Plain names, a short explanation for each setting, and changes are kept when you go back. English and 11 translations, some of
  them incomplete.

## Menus

<div align="center">
<img src="docs/images/menu-games.png" alt="List of games" width="32%"> <img src="docs/images/menu-game-settings.png" alt="Game Settings" width="32%"> <img src="docs/images/menu-pause.png" alt="Pause menu" width="32%">
</div>

## Install

> [!NOTE]
> You need a PSP with custom firmware, and your own games. PSP64 comes without any.

1. Unzip the download and copy the `PSP64` folder to `PSP/GAME/` on the memory card (or the PSP Go's storage).
2. Put your own games (`.z64`, `.n64` or `.v64`) in `PSP/GAME/PSP64/Roms`. Unpack ZIP files first.
3. With ARK, switch on high memory for homebrew. It gives PSP64 all the memory of a PSP-2000, 3000 or Go.

Already have N64 saves on your PSP from DaedalusX64? Copy `Roms`, `SaveGames`, `SaveStates` and `ControllerConfigs` from your old folder into the PSP64 folder.
Keep a backup of your saves. Better start with fresh settings: apart from sound, the new defaults are the fastest ones.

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

Apart from sound, the defaults are the fastest settings, so there is nothing to tune first. Two things you may want to change:

- **Sound is on** and uses the PSP's second processor. If a game is too slow, switch it off in Game Settings: games run faster without it.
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
sh Tools/package_psp64.sh          # makes packages/PSP64-v1.0.1.zip
```

- [Tools/autotest](Tools/autotest/README.md): the speed test on a PSP. [Tools/compare](Tools/compare/README.md): the comparison above.
- [CONTRIBUTING.md](CONTRIBUTING.md): checks in PPSSPP. Its results are never PSP results.

## Credits and license

PSP64 is Copyright (C) 2026 jorgechavezxyz, and stands on the work of others:

- PSP64 is based on [DaedalusX64](https://github.com/DaedalusX64/daedalus) by StrmnNrmn and the DaedalusX64 Team. Sound emulation by Azimer.
- StrmnNrmn, DaedalusX64 Team, 71M, Azimer, Exophase, hlide, laxer3A, Lemmy, Lkb, Raphael, Schibo, Zilmar, Kreationz, Howard0Su, Salvy,
  Corn, Chilly Willy, Maxi_Jack, Wally, z2442, MasterFeizz, Xerpi, Rinnegatamante, TheOfficialFloW, TheMrIron2, mrneo240, re4thewin,
  motolegacy and fjtrujy.
- The mupen64plus developers, for the fixes used here, and GLideN64 for the ZSort microcodes.
- GBAdhoc, as an example for the menus. No code was copied.

Released under GPL-2.0-or-later: see [copying.txt](Data/copying.txt). PSP64 is not affiliated with Nintendo or Sony.

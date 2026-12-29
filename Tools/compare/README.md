# PSP64 against DaedalusX64 1.1.8, on a real PSP, with sound

1. Copy the folder `PSP64-Compare` from the zip to `PSP/GAME/`, next to your normal PSP64 folder. It uses the ROMs that are already
   in `PSP64/Roms` (or any other `PSP/GAME/*/Roms`). It does not touch your saves or settings.
2. Connect the charger and start "PSP64 Compare". It plays Super Mario 64, Mario Kart 64 and Majora's Mask, each first in DaedalusX64
   1.1.8 (the last official version, 2019) and then in PSP64: six runs, all by themselves and with sound. Expect about 30 minutes.
3. If it stops at the XMB or asks for it, start it again: it goes on with the next run. If a game freezes, turn the PSP off (hold the
   power switch up for 10 seconds) and start it again: the frozen run is noted as crashed. HOME also stops it.
4. When it says "Finished", copy `PSP/GAME/PSP64-Compare/results/` to the computer.

To begin again from the first game, delete `compare.state`.

Then: `python3 Tools/compare/stats.py results/compare-001/results.txt` prints the table for the README.

## Why this is a fair comparison
- Both programs are the released ones, byte for byte. The comparison starts them, answers their button reads and counts from outside.
- Both use their own default settings, with one change: sound is on, through the Media Engine. Saves start blank.
- The buttons and the measured stretch are tied to emulated time, so both play the same part of the game.
  Loading takes a little less N64 time in 1.1.8, so it is a few seconds further in the same scene.
  In Super Mario 64 the two runs drift apart: at the end Mario swims in one and runs on the grass in the other.
- The PSP restarts between runs, and both get the same memory.
- Overclocking plugins must be off (or the same for the whole run): `cpu_mhz` in the results shows the clock.

## What the numbers mean
- `speed`: 100 is a real N64. With sound on, both emulators wait for the sound, so neither goes much above 100.
- `slowest_second` and `full_speed_seconds`: how bad it gets, and how many of the measured seconds ran at 97% or more.
- `fps`: pictures shown per real second. Many N64 games only draw 20 or 30.
- `gaps`: blocks of sound that end in silence. Quiet passages count too, so only compare it between the two emulators.
- `status=no-sound`: sound was asked for but never played. Do not use that run.

It needs USA ROMs of the three games. All six runs were checked in PPSSPP (2026-12-29), none on a PSP yet. PPSSPP can only check that the test works: its speeds say nothing about a PSP, it has no
Media Engine, and DaedalusX64 1.1.8 only runs there with the interpreter (`CPUCore = 0`).

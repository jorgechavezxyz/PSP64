# Automatic test on a real PSP

1. Copy `PSP64-Test` from `packages/PSP64-Test-<label>.zip` to `PSP/GAME/`, next to your normal PSP64 folder. It uses the ROMs
   that are already in `PSP64/Roms` (or any other `PSP/GAME/*/Roms`), and does not touch your saves or settings.
2. Start "PSP64 Test". It plays Super Mario 64, Mario Kart 64 and Majora's Mask by itself, then exits to the XMB. Expect about
   10 to 15 minutes. Keep it charged; the screen stays on. Buttons do nothing, except L + R + SELECT held for 3 seconds (stop)
   and HOME.
3. Copy `PSP/GAME/PSP64-Test/results/test-NNN/` to the computer: `results.txt` and two pictures per game.

If a game crashes or hangs, it is logged and the app exits. Start it again and it goes on with the next game.
A new version's zip can go over the old folder: results stay, each run gets a new number and names its build.

Compare versions: `python3 Tools/autotest/compare.py old/results.txt new/results.txt`

## Why runs are comparable
- Buttons and the measured stretch are tied to emulated time (VIs), not real time: a faster version plays the same frames, sooner.
- Always default settings, blank saves, a fixed clock and random seeds, no speed limit, and no card writes while measuring.
- `flips` and `ram` (a hash of the N64's memory at the end) show whether the game really played out the same.
- A change to emulation timing (e.g. CountPerOp, interrupts) can make a game play out differently. compare.py warns then.
- With audio=async or sync the sound output holds games at 100%, so use audio=off to compare speed above that.
- It needs USA ROMs of these three games: the buttons are timed for them.

## Making a zip and changing the games
- `Tools/autotest/package.sh <label>` builds the current source; it always uses the same options.
- `autotest.txt` is the list, `make_scripts.py` writes the button scripts. Add new entries rather than changing old ones.
- `../psp64-test-tools/autotest.sh` runs it in PPSSPP. Add `SHOT` lines to a script to see where the game is.
- Code: `Source/SysPSP/Utility/AutoTest.cpp`, only compiled with `-DDAEDALUS_AUTOTEST=ON`.
- Only builds with this code can be tested: zips from before 2026-12-24 can't.

# Mario Golf: fix the course picture (handoff, 2026-12-24)

**Done in test11 and test12 (2026-12-24), checked in PPSSPP only.** What was wrong and what is left: last two sections of
`HANDOFF-GRAPHICS-PROFILE.md` and the Mario Golf entry in `KNOWN_ISSUES.md`. The text below is the state before the fix.
The off-screen theory explained the black tee view and the corner square. The garbled strips were full texture memory, and
the blank ground was a combiner. The blue blocks at VI 1503 are the menu's normal wipe effect.

PSP64 is an N64 emulator for the PSP (DaedalusX64 fork) in `psp64/`, branch `fix/real-psp-crash`.
Goal: the first hole of Mario Golf (U) draws its ground and a clean display, without changing other games.

## State
- Nothing is committed. All work since `ae451a23` is uncommitted (some of it staged).
- test10 (`packages/PSP64-Test-test10.zip`) fixed the hang and crash in the intro: `OS_HLE___osProbeTLB` in
  `Source/OSHLE/OS.cpp`. `build-psp64-autotest/` holds the same build. The source has no debug code in it.
- test8, test9 and test10 have not run on the real PSP. The last PSP result is test7 (`results/psp/test-002`).

## What is wrong
Pictures: `../psp64-test-tools/golf/pictures/test10-course-large.png` and `test10-whole-run.png`.
- Logos, intro, main menu, character select and play modes look right, apart from the square described next.
- A small blue, black or noisy square sits in the top left corner from the character select or play modes screen on.
  Main menu (VI 1503) has a row of blue blocks at the top instead.
- Hole intro (VI 2702, 3102): the sky and the border of trees are there, the ground is flat blue-grey.
- At the tee (VI 3903, 5103, 7503): black behind the golfer, sometimes with purple stripes. Garbled strips on the left
  side; the grey box at the lower right looks wrong too.
- Overhead view (VI 4303): green with a Mario pattern. The garbled strips are there too. Whether the green is right is unknown.
- The pause menu (VI 3503) has a black background. Whether that is right is unknown.
- With the interpreter the course is wrong in the same way (`test10-recompiler-then-interpreter.png`; small details
  differ), so look in the graphics code, not the recompiler. OS patches are off in the interpreter, so it isn't those either.

## Measured: the game draws into images that are not the screen
`debug/cimg.py` logged every new colour image (SetCImg) and the first 4 texture loads that read from each one:

| VI | Image drawn to | Size | Then |
|---|---|---|---|
| 242 on | 0038f800, 003b5000, 003da800 | 320 wide, 16-bit | the three screen buffers; Z buffer is at 00000400 |
| 2058 | 00105320 | 32 wide, 16-bit | the current screen buffer (003b5000, 003da800) is read as a texture while drawing here; read back as a texture from VI 2680 |
| 2058 | 001b8bc0, 001b60e0 | 32 wide, 16-bit | no read seen |
| 3260 | 002ea000 | 320 wide, 16-bit | read as a texture in strips (002ea000, 002eaf00, 002ebe00...) while drawing to 00000400, the Z buffer |

`DLParser_SetCImg` (`Source/HLEGraphics/DLParser.cpp`) only stores the address. Drawing always goes to the PSP's screen,
and N64 RAM at the image's address is never written. `DLParser_TexRect` and `DLParser_FillRect` skip or clear Z when the
colour image is the Z buffer.

## Likely cause (not proven)
- The corner square is the 32-wide images being drawn on the screen.
- The course view is drawn once into 002ea000 and copied to the screen each frame. PSP64 never fills that memory,
  so the copy shows black or old data. The copy into 00000400 would be its stored depth.
- The flat ground in the hole intro and the garbled strips may be separate faults. Check them on their own.

First checks:
1. List what is drawn while the colour image is 002ea000, and every load from it (remove the limit of 4). Does anything
   copy it to a screen buffer? Dump that RAM as a picture: is it the black or purple that is shown?
2. Skip all drawing while the colour image is one of the 32-wide ones. Does the square go away?
3. Find what draws the garbled strips: microcode (F3DEX2 or S2DEX), texture address, format and TMEM line.
4. At VI 2702, find the draws for the ground: missing, or drawn with a wrong texture?

If the cause holds, a general fix is needed for drawing to another colour image: draw it to a separate PSP target (or save
and restore the screen), then use it as the texture or copy it back to N64 RAM. PSP video memory is tight and copying back
is slow, so do it only when the image is read later, and measure. Try a cheap step first: not showing such drawing at all.

## Tools (in `../psp64-test-tools/golf/`, run from `psp64/`)
Build: `export PSPDEV=~/pspdev PATH=~/pspdev/bin:$PATH; cmake --build build-psp64-autotest --target psp64 -j8`
- `../psp64-test-tools/golf/play.sh build-psp64-autotest/Source <new-name> [core]`: plays to the first hole (under a minute)
  and writes `golf/pictures/<new-name>.png`. Core 1 is fast, core 2 is the strict check. Single pictures are in
  `../psp64-test-tools/work/runs/<new-name>/run/PSP64-Test/results/test-001/`. Run names can't be reused.
- `../psp64-test-tools/golf/wide.sh build-psp64-autotest/Source <new-name> ["0 1 2"]`: 48 games against test10
  (runs `ya-0..5`), about 4 minutes for all. Tried with set 4: 8 of 8 the same. Changing compiled code can shift timing
  and so the memory hash; then compare frame counts and pictures.
- `python3 ../psp64-test-tools/golf/cmp.py <dirA> <dirB>`: compares two folders of pictures pixel by pixel.
- `../psp64-test-tools/golf/debug/apply.sh <new-dir>`: copies the source, adds logging there and builds it
  (`<new-dir>/build/Source`). The real source stays clean. It logs display-list commands around bad pointers (`ev.txt`),
  DMA (`pi.txt`) and RAM at graphics tasks 165-176 (`rNNN.bin`). Files appear in the run's `PSP64-Test/` folder.
- `python3 <golf>/debug/cimg.py` inside such a copy, then rebuild it: writes the `cimg.txt` behind the table above.
- `TOG=2 play.sh <debug build> <name>` uses the interpreter. It stops at the 150 s limit before the end of the script;
  the pictures up to then are kept.
- `walk.py <ram.bin> <display list address in hex>`: walks a display list offline.
- Mario Golf inputs are in `golf/play/scripts/s.txt` (`<from VI> <to VI> <button>`, or `<vi> <vi> SHOT`).

## Before calling it done
1. Mario Golf on cores 1 and 2, with pictures looked at.
2. `wide.sh` for all six sets. Look at pictures of any game that differs. Games that draw off-screen are most at risk
   (Conker, Banjo-Tooie, Mario Kart's and Majora's screen effects).
3. The three test games (Mario 64, Mario Kart, Majora) from the zip, on core 1 and core 2:
   `PSP64_SRC="$PWD" ../psp64-test-tools/autotest.sh <unzipped PSP64-Test> <same folder> <new-name> <core> 300`.
   test10 gives 1650, 1500 and 1976 frames.
4. The normal PSP64 (without the test options) still compiles.
5. `Tools/autotest/package.sh test11`, then `python3 ../psp64-test-tools/ndc.py packages/PSP64-Test-test11.zip` must say aligned.
6. Update `KNOWN_ISSUES.md` (Mario Golf entry), `CHANGELOG.md`, `TODO.md` and the end of `HANDOFF-GRAPHICS-PROFILE.md`.

## Rules and traps
- Don't discard the uncommitted changes. Don't commit or push unless asked. No Claude attribution in commits.
- Don't overwrite old zips. Never put ROMs in a zip. `~/Documents/daedalus-port` is read-only for us.
- PPSSPP timings don't show real PSP speed. Frame counts, pictures and correctness do count.
- Many source files use CRLF line endings: keep them.
- `autotest.sh` copies the script folder over the build. If that folder has its own `EBOOT.PBP`, that one is tested.
- PPSSPP itself crashed once in the Mac's Metal code (run ended after 1 s). Repeat such a run before blaming PSP64.
- Killer Instinct Gold freezes at random now and then, also in test7. It is not a regression.

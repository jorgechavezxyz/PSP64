# PSP64 checklist

Overview and order of work: [ROADMAP.md](ROADMAP.md). Written 2026-12-23. Details of each bug are in [KNOWN_ISSUES.md](KNOWN_ISSUES.md).

## 1. Test on a real PSP

Speed (step 10) is now automatic, and test6 finished on the PSP on 2026-12-24 (results in `results/psp/test-001`). To repeat: copy `PSP64-Test` from `packages/PSP64-Test-test6.zip` to PSP/GAME, start it, wait 10-15
minutes, send back `PSP64-Test/results/`. See [Tools/autotest/README.md](Tools/autotest/README.md).

Use 1.0.0 RC5. Leave Audio off and headphones unplugged until step 4.
test2 ran well on the PSP on 2026-12-23 and sound played in both modes, with some faults; no exception.txt.

- [ ] 1. The menu opens and the game list looks right.
- [ ] 2. Super Mario 64: play for 5 minutes.
- [ ] 3. Mario Kart 64: play one full race.
- [ ] 4. Super Mario 64 again with headphones plugged in before starting PSP64.
- [ ] 5. Make a savestate, leave the game, load the state.
- [ ] 6. Save inside a game, leave with HOME, start again: the save is there.
- [ ] 7. GoldenEye: reaches the menu, then play a level.
- [ ] 8. Audio = Synchronous (Triangle on the game list), 5 minutes.
- [ ] 9. Audio = Asynchronous (Media Engine), 5 minutes. Then pause (SELECT), Edit Preferences, Audio: it must say
      "Media Engine on". If it says "failed", note the reason shown below the list.
- [ ] 9b. Advanced Options, Audio Rate Match: play a slow scene (Majora's Mask) with Yes, then with No. Games that already
      have saved options keep No until you change it.
- [ ] 10. Speed: put an empty `benchmark.txt` next to EBOOT.PBP, let Super Mario 64, Mario Kart 64 and Majora's Mask
      run 2 minutes each from power-on without touching anything, and keep `bench.log`. Delete `benchmark.txt` after.

If it crashes: note the step, take a photo of the screen, and keep `exception.txt` if there is one.

## 2. Bugs to fix first

- [ ] PSP-1000: `ulv.q`/`usv.q` corrupt FPU registers.
- [ ] Range check the light, segment and DKR counts in display lists (a bad value can overwrite memory).
- [ ] HOME can lose the last ~64 VIs (about a second) of save data.
- [ ] A failed save shows no message.
- [ ] The PSP can't sleep while PSP64 runs.
- [ ] ROMs with the same file name share saves.
- [ ] ZIP files are listed but can't be opened: support them or hide them.

## 3. Optimizations

Measure each one with `benchmark.txt` on a real PSP before and after. Known so far, on a PSP Go (before PSP64):
Star Fox 64 97%, Mario Kart 64 93%, Majora's Mask 82% of full speed. In Majora, about 28% of the time was graphics and
64% CPU; waiting for the GPU was under 1%, so the main CPU is the limit.

- [ ] Media Engine audio: takes sound off the main CPU. Sound plays on the PSP; not confirmed that the
      Media Engine does the work (the Audio setting now shows it). Sound on the main CPU cost
      roughly 8% in Super Mario 64 and 5% in Mario Kart 64 in PPSSPP, so expect no more than that back.
- [ ] Scene-change stutter in Majora's Mask (drops to ~30% speed for 1-2 s): tried another way in test8 (see Majora's
      dips below), waiting for the PSP run. Older idea: drop only the overwritten code instead of
      all of it. Exists as `selective=1` in `benchmark.txt`, but gameplay was ~7% slower and later versions crashed.
      The recompiler now runs in PPSSPP, which it didn't then, so it can be debugged there.
- [x] Compile TLB-mapped code in Gauntlet Legends, Indiana Jones and Battle for Naboo (test16, PPSSPP).
- [x] Small lookup cache for TLB addresses (test16).
- [ ] Keep doubles compiled for games that switch Status.FR (Perfect Dark, Conker, Donkey Kong 64). Two prebuilt
      register tables would make the switch cheaper: Donkey Kong 64 switched ~86,000 times in one run.
- [x] Profile the graphics code (28% in Majora): done with test6 on the PSP; see HANDOFF-GRAPHICS-PROFILE.md.
- [x] Recompiled code made shorter (test13): 3-8% fewer instructions in PPSSPP. Measure on the PSP.
- [x] Multiplication stores its results only when needed (test14). It made no measurable difference by itself.
- [x] Shorter memory accesses, block exits and branches (test14): another 5-6% fewer instructions in PPSSPP. Measure on the PSP.
- [ ] Next in the recompiler: writing registers back at block exits is ~14% of the generated instructions in Super Mario 64,
      Mario Kart and Majora, half of it upper halves (2 instructions each); loading them again comes on top (not counted).
      Keeping registers across linked blocks would avoid it: a big change. (All exit code together is at most 40%; that
      count includes a few instructions per exit that rarely run.)
- [x] Fog colour pass made cheaper: Majora takes 4.1% less time on the PSP (test7, `results/psp/test-002`).
- [ ] Majora's dips (48-75% of full speed): compiled code is now kept across cache flushes (test8). On the PSP with test17, 7 of 100
      seconds are under 95% (29 with test7). Left: one second at 40%, 45% of it compiling (results/psp/test-004, second 48).
      test18 removes only the oldest compiled code: 25-27% in PPSSPP. Measure on the PSP.

Already done: link-time optimization, 333 MHz clock, CountPerOp 2 by default, idle-loop skipping.

## 4. Broken games

Survey of all 291 games (test14, PPSSPP, paused): see COMPATIBILITY-SURVEY.md.

- [x] 30 games that got further with the interpreter than with the recompiler: 26 now run on (test15, PPSSPP only, not played).
- [x] 25 of the 26 other failing games run on (test16, PPSSPP only, not played). Banjo-Tooie's compiling fixed.
- [x] Indiana Jones crashed at about VI 6150: fixed in test18 (PPSSPP).
- [ ] Dr. Mario 64: garbage background during play (needs drawn pictures written back to N64 memory).
- [ ] World Driver Championship, WLS 2000, Forsaken, Rogue Squadron, Naboo, WCW/nWo Revenge, Second Attack: look at real play.
- [ ] Rerun the games with scrambled text (survey, section 7) with test16's palette fix.

- [x] Turok 2 reaches its intro, Turok 3 its main menu (test13, PPSSPP). Gameplay not tried.
- [x] Pokemon Stadium: reaches the title (test13, PPSSPP). Gameplay not tried.
- [x] Shadows of the Empire, Star Wars Racer: they do start, the old test ended too early.
- [x] Castlevania: Legacy of Darkness drew nothing; it does now (test15, PPSSPP).
- [x] Mario Golf: course picture, display and pause background (test11, PPSSPP). See the end of HANDOFF-GRAPHICS-PROFILE.md.
- [x] Mario Golf: course depth and ball box (test12). Tetrisphere: title and menu (test12). F-Zero X: split screen (test12).
- [ ] Mario Golf: the page-turn between shots is black or noisy; try a metal character (reflections). See KNOWN_ISSUES.md.
- [ ] Menu: UITheme.cpp and RomSelectorComponent.cpp pass a bottom edge to `sceGuScissor` where it wants a height. Nothing
      visible, because the rows fit.
- [x] 1080 Snowboarding: logo and legal text were vertical stripes (test13, PPSSPP).
- [ ] GoldenEye: black patches in the gun barrel scene.
- [ ] Resident Evil 2: the intro movie is decoded but never shown.
- [x] Battle for Naboo: gold blocks on black after the story text: missing textures, fixed in test20.
- [ ] Gauntlet Legends: confirm that buttons work with the recompiler.

## 5. Later

- [ ] Savestates don't store pending PI/SI/SP/DP events.
- [ ] SRAM over 32KB (Dezaemon 3D).
- [ ] n64-systemtest: 871 of 3718 fail in the interpreter; the recompiler aborts at "Unaligned jump exception".
- [ ] TV output with a cable: untested.

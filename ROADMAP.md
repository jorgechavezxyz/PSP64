# PSP64 roadmap

Written 2026-12-27, updated 2026-12-29 for 1.0.0. Overview only; details are in [TODO.md](TODO.md), [KNOWN_ISSUES.md](KNOWN_ISSUES.md),
[COMPATIBILITY-SURVEY.md](COMPATIBILITY-SURVEY.md) and [HANDOFF-GRAPHICS-PROFILE.md](HANDOFF-GRAPHICS-PROFILE.md).

**[PSP]** = seen on the real PSP. **[PPSSPP]** = only seen in the emulator. PPSSPP says nothing reliable about PSP speed.

## 1. Where it stands

- Runs on the real PSP without powering off; sound plays in both modes, with some faults. **[PSP, test2]**
- Speed on the real PSP, sound off, last measured with test17, test7 in brackets. The time measurements themselves cost 2-4%. **[PSP]**

  | Game | Speed |
  |---|---|
  | Super Mario 64 | 166% (154%) |
  | Majora's Mask | 118% on average (100%); seconds under 95%: 7 of 100 (29); slowest second 40% (48%) |
  | Mario Kart 64 | 101% (88%) |

- 291 games run with button scripts, not played. 54 stopped, failed or showed no picture in test14; 26 of those were
  left after test15 and 1 after test16. Some of the others have picture faults. **[PPSSPP]**
- test8 to test15 have never run on the PSP. test16 (results/psp/test-003) stopped in Majora's Mask, probably an empty battery, see
  KNOWN_ISSUES.md. test17 (test-004) finished all three games. **[PSP]**
- Compared with DaedalusX64 1.1.8, both with sound: far fewer breaks in the sound; average speed about the same in Super Mario 64, 3.5
  points higher in Mario Kart 64, 1.7 in Majora's Mask. 1.1.8 has more seconds at full speed. One run each. **[PSP, compare-002]**

## 2. Latest improvements

- test16: 25 of the 26 games that still failed run on, 18 of them into play. Banjo-Tooie takes 78% less CPU time than in test15.
  Three new graphics microcodes. **[PPSSPP]**
- test15: 26 games that stopped with the recompiler run on (Resident Evil 2, Toy Story 2, Hydro Thunder, Mario Tennis,
  Rush 2049 and others). Costs about 5.5% CPU time on average. **[PPSSPP]**
- test13 and test14: shorter compiled code, 4-8% and then 5-6% fewer instructions. Turok 2, Turok 3 and Pokemon Stadium
  start. **[PPSSPP]**
- test11 and test12: full texture memory, upside-down clip areas, Mario Golf's course, Tetrisphere's menu. **[PPSSPP]**
- test9 and test10: rounding (Bomberman 64, Bomberman Hero) and TLB lookup (Mario Golf). **[PPSSPP]**
- test8: compiled code is kept when a game clears the cache, aimed at Majora's slow moments. **[PPSSPP]**
- test7: cheaper fog, Majora takes 4.1% less time. **[PSP]**
- Before that: the power-off crash, sound with fewer gaps and clicks, safer saves, menu fixes.

## 3. Outstanding issues

### Can lose data or crash
- [ ] HOME can lose about the last second of save data; a failed save shows no message.
- [ ] ROMs with the same file name share their saves.
- [ ] Light, segment and DKR counts in display lists aren't range checked: a bad value can overwrite memory.
- [x] PSP-1000 only: `ulv.q` corrupts FPU registers: not used there since 1.0.1.
- [ ] Savestates leave out pending PI/SI/SP/DP events, so a load can hang a game.

### Games that fail
- [x] Indiana Jones crashed at about VI 6150: fixed in test18 (PPSSPP).
- [ ] Killer Instinct Gold sometimes freezes in its demo.
- [ ] Seven games were only seen in intros or menus: Forsaken, Rogue Squadron, Battle for Naboo, World Driver Championship,
      Michael Owen's WLS 2000, WCW/nWo Revenge, Bomberman 64 Second Attack.

### Picture and sound
- [ ] About 30 running games have picture faults: scrambled menus or text, dark or missing parts (survey, section 7).
- [ ] Resident Evil 2's intro movie doesn't show. GoldenEye's gun barrel scene has black patches.
- [ ] Mario Golf's page-turn between shots is black or noisy, and Dr. Mario 64's background is garbage: both need drawn
      pictures written back to N64 memory.
- [ ] Sound stops during level loads longer than 70 ms.

### Not known
- [ ] Does the Media Engine really make the sound in Asynchronous mode?
- [ ] TV output. Real gameplay in nearly all games. The PSP can't sleep while PSP64 runs; ZIPs are listed but don't open.

## 4. Roadmap

Size: S = small, M = medium, L = large and risky.

### Step 1: real numbers first
- [x] S: run test16 and test17 on the PSP and compare them with test7.
- [ ] S: run it twice. Mario Kart's 0.9% difference in test7 may just be variation between runs.
- [x] S: commit the work, so it isn't only on one disk.
- [x] S: run Tools/compare on the PSP and put the table in the README.
- [ ] M: find out why PSP64 has fewer seconds at full speed than 1.1.8 with sound on.

### Step 2: safe saves
- [ ] S: a message when a save fails; range checks in display lists.
- [ ] M: write saves on HOME; separate saves for ROMs with the same name; pending events in savestates.

### Step 3: speed (mostly CPU: graphics is only 13-24% of the time)
- [x] Banjo-Tooie's compiling (test16).
- [ ] M: the cost of test15's checks. Leave out checks that can be proven unnecessary.
- [ ] L: keep registers across linked blocks. Writing them back is about 14% of the generated instructions in Super Mario 64,
      Mario Kart and Majora. Largest known target, and what Mario Kart needs most.
- [x] Compile TLB-mapped code in Gauntlet Legends, Indiana Jones and Naboo (test16). They are still slow: profile them.
- [ ] M: keep doubles compiled when a game switches FPU mode (Perfect Dark, Conker, Donkey Kong 64).
- [x] Remove only the oldest compiled code when the buffer is full (test18). Measure Majora on the PSP.
- [x] Compile LDC1/SDC1 and pairs of SWC1 (test18).
- [ ] M: fog with the graphics chip instead of a second pass (estimate: 3-4% in Majora). The amounts are right since test20.
- [ ] L, very risky: build display lists on the Media Engine.
- [ ] M: cheaper render state: 4-5% of all time in all three test games, so that is the most it can save.
- [ ] S: count TLB lookup misses in GoldenEye and Perfect Dark; add a small cache only if it pays.
- [ ] S: confirm the Media Engine. Sound on the main CPU costs roughly 5-8% in PPSSPP.

### Step 4: accuracy
- [x] Count the graphics chip's clock counters: fixed 7 games (test16).
- [ ] M: group the picture faults by cause. One cause often covers many games, as texture memory did. First rerun the games
      with scrambled text: test16's palette fix may help them.
- [ ] M: write drawn pictures back to N64 memory where a game needs it.
- [ ] M: 64-bit compares and shifts, and missing TLB exceptions, in the recompiler. No tested game needs the compares so far.
- [x] ZSort and World Driver Championship microcode (test16).
- [ ] M: n64-systemtest: 871 of 3718 tests fail in the interpreter; use it to choose CPU fixes.

### Step 5: later
- [ ] ZIP support, sleep, SRAM over 32 KB, TV output.

### Suggested order
PSP run, saves, picture faults, then registers across blocks.
The PSP run can change this order.

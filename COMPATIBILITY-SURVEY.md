# Compatibility survey, test14 (2026-12-24), updated for test16 (2026-12-28)

> **test16: of the 26 games left after test15, 25 run to VI 6600** (PPSSPP, button scripts, not played). Only Indiana Jones still stops, at
> about VI 6150. Sections 1 to 6 below are the older findings; causes and what was seen per game:
> [HANDOFF-REMAINING-GAMES.md](HANDOFF-REMAINING-GAMES.md). Section 7 is still open. test16 remembers every palette of a load, which
> may help the scrambled text there: not tried.

**Paused, not finished.** All 291 games were run in PPSSPP with test14 (about 6600 video frames
each, scripted buttons). Only section 1 has been worked on since. Nothing here ran on a real PSP.

55 games were flagged. One (Supercross 2000) was a test error and is fine, so 54 remain. The rest kept drawing, but
some of those have picture faults (section 7). "Runs" means it kept drawing under a button script, not that it was played.

## 1. Failed with the recompiler, got further with the interpreter: 30 games (worked on in test15, 2026-12-27)

Checked in PPSSPP only, with button scripts, not played. test15 has not run on a real PSP. "Past" means past the point
where the survey stopped with test14. Causes: test15 section at the end of HANDOFF-GRAPHICS-PROFILE.md.

- **Past their old stop and still running at the end of the run (26):** Castlevania Legacy of Darkness, Deadly Arts,
  FIFA 99, Hydro Thunder, Griffey Slugfest, MLB Griffey, Mario Tennis, NBA Live 2000, NBA Live 99, NHL 99, Polaris SnoCross,
  Razor Freestyle Scooter, Resident Evil 2, Rush 2049, WCW vs nWo World Tour, Triple Play 2000, Worms Armageddon, Ms. Pac-Man,
  Toy Story 2, A Bug's Life, Goemon's Great Adventure, NHL Breakaway 99, Rocket, Ridge Racer 64, World Cup 98, WCW Mayhem.
- **Past its old stop, but stops later (1):** Bomberman 64 Second Attack, exception at VI 1983 (NaN in a sine). The recompiler
  computes doubles with single precision. With "Dynarec Doubles Optimisation" off (Advanced Options) it ran on to VI 2900.
- **No longer a recompiler problem (2):** All-Star Baseball 2000 and 2001 keep raising the same exceptions (TLB, then a NaN
  double). For 2001 the interpreter gives exactly the same ones. They belong in section 2.
- **Still fails (1):** Forsaken, no new tasks after about VI 3200. It gets past with the OS patches off, or with only one of
  __osDisableInt and __osRestoreInt patched; the interpreter with both patches stops too. Likely, not proven: a race in the
  game. Its controller thread uses one queue (8008e600) for commands and for "SI done"; a command that arrives while it
  waits for the SI is taken for that message and lost, and the main thread waits for the answer for ever (queue 8008e670).
- Toy Story 2 and A Bug's Life crashed PPSSPP itself. The patch time (change 7 of test15) got them past it; why PPSSPP died
  was not found. The "bad syscall instruction" line is no clue: good runs have it too, at another address.
- Tool limit: with every instruction group sent to the interpreter's handlers (dynmask 3fff) no game boots, so that test
  says nothing about the 5 games listed here earlier.

**Run again with test15 (2026-12-27): Excitebike 64 and Transformers now run to the end. 26 games are left; the newest findings
and how to go on are in [HANDOFF-REMAINING-GAMES.md](HANDOFF-REMAINING-GAMES.md), which replaces the guesses in sections 2 to 6.**

## 2. Fails in both modes: 12 games

- Double-precision values (3): NBA Jam 99 and All-Star Baseball 99 stop on a NaN double, Knockout Kings on TRUNC.W.D of
  2^31 (looks like 2147483647 rounded up, because doubles are kept as floats). Guess until tried with real doubles:
  `debug-builds/dbl` is an interpreter build with them, list `dbl.txt`; only Dark Rift ran so far (no change).
- Bad address: Dr. Mario 64 (7c172760 at 80047c98), Rat Attack (null pointer at 8009b8a4).
- Stops, cause unknown: Dark Rift, ECW Hardcore Revolution, WWF Attitude, Namco Museum, Rogue Squadron,
  Starshot, Top Gear Hyper-Bike.

## 3. Unsupported graphics microcode: 3 games

Mia Hamm Soccer, Michael Owen's WLS 2000 (ZSort), World Driver Championship (its own, hash 08c8627f).

## 4. Not separated yet: 3 games (test15: only WWF War Zone still fails)

Excitebike 64, Transformers, WWF War Zone (interpreter result invalid, rerun; War Zone stops like ECW and Attitude).

## 5. Too slow, hit the time limit: 3 games

Gauntlet Legends, Indiana Jones, Battle for Naboo (code in mapped memory is interpreted). PPSSPP time, not PSP speed.

## 6. Runs, but the screen stays black or one colour: 3 games

Bomberman 64 (blue), Chameleon Twist 2, WCW/nWo Revenge.

## 7. Picture faults in games that run (seen in the contact sheets, causes not looked at)

- Scrambled menus or text: ISS 98, ISS 2000, ISS 64, Mystical Ninja (HUD), Virtual Pool, Mission Impossible, Mickey's
  Speedway, Ready 2 Rumble 1 and 2, Snowboard Kids (logos).
- Missing or dark parts: Brunswick, Buck Bumble, Power Rangers, Dual Heroes, Yoshi's Story, GT64, Nightmare Creatures,
  Extreme-G 2, Top Gear Rally, Top Gear Overdrive, Ogre Battle, NBA Showtime, Madden (NFLE, N2ME), Taz Express,
  Rainbow Six, Backstage Assault, NMBE, NDYE, Pilotwings (photos), Mario Golf (page-turn), Pokemon Snap (text).
- Half-height picture: NLRE, NBA In the Zone 2000. Stuck on a Rumble Pak message: Chameleon Twist.
- Stops in the sheets but not flagged, check: NBQE, NS2J, NEAE, N3HE, NSTE, NSVE.

## How to continue

Tools, lists, results and sheets are in `psp64-test-tools/survey/` (`all.sh` skips finished games). Set `PSP64_SRC` first.
Unfinished runs, all with builds from `debug-builds/`:

    all.sh debug-builds/diagint int   1 120 sus.txt     # 11 left
    all.sh debug-builds/dbl     dbl   1 90  dbl.txt
    all.sh debug-builds/diag3   bad   0 400 bad.txt     # shows where the wild access is
    SCR=Lall all.sh debug-builds/diag3 mall 1 90 rec.txt
    all.sh debug-builds/test7   old7  1 60  stall.txt   # was it already broken in test7?

If autotest says "sv-<run>-<game> exists", an old folder in `work/runs/` blocks it: look, remove it, run again.
`cutoff/` holds results that were cut off or partial.

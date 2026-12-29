# Handoff: Banjo-Tooie's CPU time and the games that still fail

> **Done in test16 (1.0.0 RC3, 2026-12-28). This block is the outcome; the text below it describes the state after test15.**
>
> **State of the 26 games** (run to VI 6600 with the code before the last changes below; all 26 sent tasks to the end except Indiana Jones):
> - In a match, race, fight or level under the button script: All-Star Baseball 99, 2000 and 2001, NBA Jam 99, ECW, WWF Attitude, WWF War
>   Zone, Knockout Kings, Starshot, Top Gear Hyper-Bike, Dr. Mario 64, Rat Attack, Dark Rift, Namco Museum, Bomberman 64, Chameleon Twist 2,
>   Gauntlet Legends, Mia Hamm Soccer.
> - Menus or intro only: Bomberman 64 Second Attack, Forsaken (title), Rogue Squadron (chapter 1 text), WCW/nWo Revenge,
>   Battle for Naboo, Michael Owen's WLS 2000, World Driver Championship.
> - **Indiana Jones (fixed in test18, see CHANGELOG.md)** stopped at about VI 6150, after the newspapers: jump to 023ec05c, then no tasks. The address differs from run to run. Gauntlet Legends (8.9 ms per VI) and Naboo (5.4 ms) are still slow.
> - Picture faults left: Dr. Mario 64's background is garbage (drawn once into 214e00, 328 wide, at VI 2627; PSP64 never writes drawn
>   pictures back to N64 memory), some text as blocks in the All-Star Baseball games, black ground in Hyper-Bike, stripes in NBA Jam.
> - Banjo-Tooie: 21399 -> 4787 us per VI in the 48-game run (test14 was 17311).
>
> New files ported from GLideN64 (GPLv2+): `Ucode_ZSort.h`, `Ucode_ZSortBOSS.h`, `Ucode_F5Rogue.h`; say so in the changelog.

Written 2026-12-27, after test15. Two jobs, both in PPSSPP: (A) Banjo-Tooie's extra CPU time, (B) the games that still fail.
"Known" is measured; "guess" is not.

The survey counted 28 games. **26 are left:** run again with test15, Excitebike 64 (racing) and Transformers (fighting) run to the
end, VI 6600.

## Rules
- Everything is uncommitted: don't discard it, and don't commit or push unless asked. No Claude attribution in commits.
- Never overwrite old zips; never put ROMs in a zip.
- Don't change the existing autotest scripts or game lists. Keep CRLF line endings where files have them (`Dynamo.cpp`, `patch.cpp`,
  `IndirectExitMap.*`). Diagnostics only in a copy of the source, never in `psp64/Source`.
- General fixes rather than special cases, cheap on a real PSP. PPSSPP times are not PSP speed.
- Leave no PPSSPP windows of your own open. Another session may have some open: check the path before closing one.

Folder `psp64/`, local branch `fix/real-psp-crash`. The source of test15 is also in `../psp64-test-tools/backup-test15/Source`.

## A. Banjo-Tooie: +24% CPU time since test14

**Known** (48-game runs z14w = test14, z15a = first test15 build, z15f = test15; VI 4600-4700):

| | test14 | z15a | test15 |
|---|---|---|---|
| Time per VI | 17311 us | 20580 us | 21399 us |
| of that, compiling | 6509 us | 9714 us | 10507 us |
| everything else | 10802 us | 10866 us | 10892 us |

- All of the increase is compile time. test14 and z15a end with the same memory hash, so the game did the same work.
- In about 2 seconds all compiled code is thrown away 45 times because `gHotTraceCountMap` is full (`gMaxHotTraceMapSize`, 3072), and
  set aside 8 times because the game asked for it. No other game of the 48 fills that map. test14 did the same 45 times: the
  waste is old, test15 only made each compile dearer.
- Code: end of `CPU_HandleDynaRecOnBranch` in `Source/Core/Dynamo.cpp`. On overflow it calls `CPU_FlushFragments()`. The map only counts how
  often an address was reached before it is compiled, so a full map says nothing about the compiled code.

**Try first (guess):** when the map is full, empty only the map, or drop its low counts, and keep the compiled code. If tracing starts
at exactly the threshold, an address that was emptied simply counts again. Watch `gFragmentCache.GetTotalSize()` and the code buffer:
their own limits still flush. A comment in the file says Perfect Dark is sensitive to the map size and War Gods to the threshold:
check both. This could make Banjo-Tooie much faster than in test14, on a real PSP too.

**Then:** why compiling costs ~50% more per flush. Guess: longer code from the address and FPU checks, and hashes per source run
(`SSourceRun` in `Fragment.*`). Compare z14w and z15f for Castlevania LoD (56% compiling) and Rayman 2 (27%) as well.

Look at it with: `awk '/^=== /{p=/NB7E/} p' work/runs/z15f-1/run/PSP64-Test/results/test-001/results.txt | grep "^#"` in
`psp64-test-tools`. Banjo-Tooie is in set 1: `./golf/wide.sh <folder> <name> "1"`.

## B. The 26 games

All 28 on test15's source, core 1, are in `../psp64-test-tools/recfail/results-t15/<ID>/`: `diag.txt`, pictures, `rdram.bin` for those that stop.

### B1. Start here: graphics clock counters are always 0 (up to 7 games)
All-Star Baseball 99 (NBSE), 2000 (NBEE), 2001 (NASE), NBA Jam 99 (NB9E), ECW (NWIE), WWF Attitude (NTIE), WWF War Zone (NWWE).

**Known:** all seven stop at a NaN double, `fs0=00001234/7fc00000`. In NB9E and NWIE the code read shows a division of two counters,
both 0 in the memory dump, with the "invalid operation" trap on. NB9E fills them with `osDpGetCounters` (8000d6f0), which reads
DPC_CLOCK, DPC_BUFBUSY, DPC_PIPEBUSY and DPC_TMEM (A4100010-1C). The same routine is in NWIE (80111700), NTIE (801167f0) and
NWWE (800ff280). PSP64 clears these registers and never counts them (`Memory.cpp`, `MemoryUpdateDP`), so they read 0.
**Not known:** whether NBSE, NASE and NBEE have the same cause. NBSE's code looks the same, but a search didn't find the routine in
these three (NASE and NBEE run from mapped memory).

**Fix to try:** give the four registers believable values that aren't 0, for example clock from the time a graphics task takes and the
others a share of it, and keep the clear bits working. They may have to be non-zero already at the first graphics task.
This is not a double-precision problem, as COMPATIBILITY-SURVEY.md guessed before.

### B2. Other floating-point stops (4 games)
| Game | Where | Known |
|---|---|---|
| Knockout Kings 2000 NKKE | VI 897, 80082cdc TRUNC.W.D | value is exactly 2^31 (4f000000): 2147483647 rounded up, since doubles are kept as floats |
| Bomberman 64 Second Attack NBVE | VI 1983, 8007a7d8 C.EQ.S | NaN from single-precision doubles. Runs on with "Dynarec Doubles Optimisation" off; roms.ini can only switch it on |
| Top Gear Hyper-Bike NGBE | VI 1612, 80068d20 TRUNC.W.D | low word is 1230, not the 1234 that marks a simulated double: guess, something changed or mixed the halves |
| Starshot NSCE | VI 350, 80071c68 MUL.S | $f0 is 7f810000, a signalling NaN: look at where it was loaded |

For the first two: real doubles only in games that need them. Letting roms.ini switch the option off may be enough for NBVE.
NGBE and NSCE stopped at about the same place with the interpreter in the survey, so look at the values, not at compiled code.

### B3. Bad address (2 games)
- Dr. Mario 64 NN6E: VI 2141, 80047c98 loads from 7c172760, after 702 tasks. Screen white.
- Rat Attack NRTE: VI 324, 8009b8a4 writes to address 0 (ra 80014b44), before its first picture.

### B4. Stops without an exception (4 games)
- Forsaken NFOE: no tasks after about VI 3200. See COMPATIBILITY-SURVEY.md, section 1. Much time has gone into it: leave it for last.
- Dark Rift NDKE: 2 tasks, then all threads wait. Main thread on queue 8005ae40, another on the DP queue 8005ae28.
  Guess: a missing DP interrupt. An interpreter with real doubles made no difference.
- Namco Museum NNME: no task at all. The main thread runs in a loop near 800953b8; five others wait.
- Rogue Squadron NRSE: stops after 283 tasks, VI 602. Factor 5, like Naboo.

### B5. Runs, but one colour (3 games)
Bomberman 64 NBME (blue), Chameleon Twist 2 N2VE and WCW/nWo Revenge NW2E (black). All send tasks to the end, so the CPU side is fine.
Look at what is drawn: which image it goes to, clipping, or another picture put over it.

### B6. Too slow (3 games)
Gauntlet Legends NGXE (VI 2400 in 85 s), Indiana Jones NIJE (1800), Battle for Naboo NNAE (900). Their code in mapped memory is interpreted.
test15 added what was missing for compiling it safely: mapped code is tracked by page and set aside when the mapping changes
(`mMappedPages`, `ParkStaleMappedCode`). NASE and NBEE already run compiled mapped code; find what still excludes these three.

### B7. Unsupported microcode (3 games)
Mia Hamm NHME and Michael Owen's WLS 2000 NWKX (ZSort, hash b30886d0 is their graphics task), World Driver Championship NWOE (its own).
A lot of work for three games: do these last.

### Suggested order
B1, A, B2, B3, B5, B6, Dark Rift, Namco and Rogue Squadron, then Forsaken and B7.

## Tools
Read `../psp64-test-tools/README.md` first. `W` is the working folder that holds `psp64/`; its path has spaces: quote it.

    SP=<scratch folder without spaces>
    "$W/psp64-test-tools/recfail/setup.sh" $SP        # copies the tools there and sets their paths
    cd $SP
    ./mk2.sh tlbdiag stale                            # fresh copy of psp64/ in dbg/, with diagnostics
    ./bp.sh dbg <name>                                # builds b/<name>/ (~30 s the first time)
    TO=2500 SEC=60 P=6 ./sv/all.sh <name> <run> 1 NWIE NB9E     # games by ID; no IDs = all 28; results in out/<run>/<ID>/
    python3 sv/cmp.py <run> [<run>...]                # last picture per game
    ./sv/tk.sh NWIE <run>                             # tasks per 100 VIs: still rising means it still runs
    python3 threads.py <run> NWIE                     # threads and queues, from rdram.bin
    ./dis.sh NWIE 800faee0 90 out/<run>/NWIE/rdram.bin          # N64 code (address and length in hex)

- `b/k33` is test15's source with diagnostics, ready to use. In `diag.txt`, `EXC-TLB`/`EXC-FPE` lines show the fault; `ST` lines the state.
- "status=ok" only means the test reached its last VI. A game that hangs gets it too: look at tasks and pictures.
- `KN='nopatch osRecvMesg'` (also `nopatch *`, `onlypatch X`, `nolink`, `noloop`, `interp <lo> <hi>`) changes one thing for a run.
- `sv/games-30.txt` is the list of the 30 games of test15. Copy it over `sv/games.txt` to rerun those.
- A build needs `PSPDEV=~/pspdev` and `~/pspdev/bin` in PATH (bp.sh sets them). At most 6 emulators at a time, all sessions together.

## Checks after a change
1. The game itself, further than before, and look at its pictures.
2. 48 games: `cd "$W/psp64-test-tools"; ./golf/wide.sh <folder with only EBOOT.PBP> <new-name>`, then
   `python3 golf/same.py work/runs z15f <new-name>` for status and frames, and
   `python3 $SP/tcmp.py "$W/psp64-test-tools" z15f <new-name>` for times. **Always read the times:** a change that makes a game
   three times slower doesn't show in frames. Use a build without diagnostics: a plain copy of `psp64/`, built with `bp.sh`.
3. Three test games on cores 1 and 2: 1650, 1500 and 1976 frames; no "Invalid access" in `ppsspp.log` on core 2.
   Core 2 also for GoldenEye (set 0) and Goemon (mapped memory).
4. For recompiler changes: some of the 26 games fixed in test15, for example Resident Evil 2, Hydro Thunder, Toy Story 2 and Rocket.
5. At the end: normal build, `Tools/autotest/package.sh test16`, no ROMs in the zip, and update COMPATIBILITY-SURVEY.md, ROADMAP.md,
   TODO.md, KNOWN_ISSUES.md, CHANGELOG.md.

test8 to test16 have never run on the real PSP. If there are results from one, look at those first.

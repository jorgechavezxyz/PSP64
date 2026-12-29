# Handoff: profile PSP64's graphics code

Written 2026-12-24. Goal: find out where the graphics time goes (about 28% of the time in Majora's Mask), then recommend
what to optimize. Measure first; change nothing for speed until there are numbers.

## Results from the real PSP (2026-12-24, test6, all three games finished)
Log and pictures: `results/psp/test-001/` (PSP model 8 as reported, 333/166 MHz, audio off). It played the same scenes as PPSSPP.
Speed with the timers' cost (2-4%) taken out: Super Mario 64 ~160%, Majora's Mask ~99%, Mario Kart 64 ~90%.

Percent of all time, using the timer cost from timed minus plain lists (0.82-0.96us):

| Phase | Majora | Mario Kart | Mario 64 |
|---|---|---|---|
| recolour (fog and blend vertex passes) | 6.6 | 0.3 | 0.9 |
| state | 4.4 | 3.7 | 4.5 |
| vertex | 3.5 | 1.6 | 6.3 |
| parse | 2.7 | 2.7 | 3.9 |
| tri + clip + convert | 3.8 | 2.6 | 6.4 |
| textures | 1.3 | 1.9 | 1.6 |
| all graphics | 22.6 | 13.1 | 23.9 |

1. Majora: recolour, ~32us per fog draw (110 per frame). Fog draws every triangle batch twice and copies and repaints the vertices
   on the CPU (`RenderFog`, `RenderUsingRenderSettings` in RendererPSP.cpp). Guess: vertices from sceGuGetMemory may be uncached,
   which would make this read-modify-write slow; check first.
2. State, 9-14us per draw, in every game.
3. Mario Kart is CPU bound (~85% outside graphics): graphics work alone can hardly bring it to 100%.

## Status (2026-12-24): profiler built, PSP run done
- `packages/PSP64-gfx-profile-test5.zip` = test4 plus a graphics split in `bench.log`. `benchmark.txt` (120 s) is in the zip.
  To run: Majora's Mask, Mario Kart 64, Super Mario 64, from power-on, no input, Audio off, over 2 minutes each.
- **Use the automatic test instead**: `packages/PSP64-Test-test6.zip` (same code and split, plays the games itself, writes
  `results/test-NNN/results.txt`). Not yet run on a real PSP. How it works: `Tools/autotest/README.md`. New zips:
  `Tools/autotest/package.sh <label>`; compare with `Tools/autotest/compare.py`. In PPSSPP: `../psp64-test-tools/autotest.sh`.
  PPSSPP: same final memory hash in all three games at two PSP clocks and two CPU cores; no alignment faults.
  Untested there: the crash and hang handling (PPSSPP has no exception handler).
- Code: `Source/Utility/GfxProfile.h` (phases, counts), `GfxProfile*` in `GraphicsPluginPSP.cpp`, `GFX_SCOPE`/`GFX_COUNT` in the
  graphics code. Only compiled with `-DDAEDALUS_GFX_PROFILE=ON`; normal builds are unaffected. Builds:
  `build-psp64-gfxprofile-release` (zip) and `build-psp64-gfxprofile-test` (autoload). `BENCH=<secs>` with strict.sh.
- Half of the display lists are timed, in random order; the others are measured whole. The summary compares both, so the cost
  of the timers is known. "Sum of phases after correction" should be close to "without timers"; if it isn't on the PSP,
  recompute from the `G` lines with the second timer cost printed there.
- PPSSPP: the sum was within 3% in Majora, Mario Kart and Super Mario 64; no alignment faults. Its times are not evidence.
- "Display list parsing" is everything without its own timer: tile setup, lights, combiner and other state commands too.
- When the log is back: rank the phases by share of all time, and give the most each could save.

## State
- Folder `psp64/`, branch `fix/real-psp-crash`. Everything is uncommitted: don't discard it, and don't commit or push unless
  the user asks. No Claude attribution in commits.
- Newest build: `packages/PSP64-vfpu-matrix-test4.zip` (audio rewrite + VFPU matrix code). Not yet tested on the real PSP.
  Never overwrite old zips.
- Read first: `TODO.md`, `KNOWN_ISSUES.md`, top of `CHANGELOG.md`, `../psp64-test-tools/README.md`.

## Known
- PSP Go, before PSP64: Majora's Mask 82% of full speed, Mario Kart 64 93%, Star Fox 64 97%. Majora: ~28% graphics, ~64% CPU,
  under 1% waiting for the GPU. So the main CPU is the limit, not the GE.
- Already on the VFPU: vertex transform and lighting (`Source/SysPSP/HLEGraphics/*.S`), clipping, back-face test, vertex
  conversion, large copies, matrix multiply and load (`vfpu_MtxMul`, `vfpu_MtxFromN64` in `Source/SysPSP/Math/Math.h`).
- Counted in PPSSPP, median per frame (busiest in brackets), from boot and intro scenes without input:

  | Game | Matrix multiplies | Matrix loads | Vertices | FPS |
  |---|---|---|---|---|
  | Super Mario 64 | 78 (80) | 89 (92) | 3135 (3149) | 20 |
  | Mario Kart 64 | 40 (255) | 53 (268) | 2038 (2210) | 30 |
  | Star Fox 64 | 21 (32) | 23 (34) | 871 (943) | 30 |
  | Majora's Mask | 75 (275) | 104 (364) | 2671 (9042) | 20 |

- Guess, not measured: vertex maths is a small part of the 28%; the rest is display list parsing, render state and draw
  setup, and textures (lookup, hashing, conversion).

## What exists for measuring
- `benchmark.txt` next to EBOOT.PBP (optional line `seconds=N`) writes `bench.log` with a split into graphics, audio, present,
  limiter, CPU, ROM reads, compile and DMA. It works in release builds. Code: `BenchmarkFlip` and the `BENCH_*` phases in
  `Source/SysPSP/HLEGraphics/GraphicsPluginPSP.cpp`.
- Old PSP Go logs: `~/Documents/daedalus-port/results/psp/archive/DaedalusX64/bench-*.log` (that folder is read-only for us).
- `DAEDALUS_PROFILE("name")` scopes need `DAEDALUS_ENABLE_PROFILING`; not checked whether that still builds on PSP. The
  `DAEDALUS_PROFILE_*` options in `Options.cmake` turn on gprof (`-pg`) per library; also not tried.

## Suggested approach
1. Split the graphics phase inside the benchmark: display list parsing (total minus the rest), vertices
   (`SetNewVertexInfo*`), triangles and clipping (`AddTri`, `PrepareTris*`), texture lookup and hashing (`TextureCache`,
   `CachedTexture`), texture conversion (`ConvertImage`, `ConvertTile`), render state and draw submission (`RendererPSP.cpp`).
   Also count calls per frame.
2. Keep timers off anything called per triangle, or sample every Nth frame: they would cost more than they measure.
   Compare the total with the timers on and off.
3. Check in PPSSPP that the numbers add up, then make a new zip for the user to run on the PSP: Majora's Mask, Mario Kart 64
   and Super Mario 64, 2 minutes each from power-on.
4. **PPSSPP timings aren't evidence.** It doesn't model the cache or VFPU timing. Counts from it are fine; times must come from
   the PSP.
5. Rank targets by measured share of the frame, and give the most each could save.

## Building and testing
    export PSPDEV=~/pspdev PATH=~/pspdev/bin:$PATH
    cmake --build build-test --target psp64 -j8       # test build: autoload.txt, autoload.log
    cmake --build build-release --target psp64 -j8    # for zips
    cmake --install build-release --prefix <empty folder>, then zip its PSP64 folder

    export PSP64_SRC="$PWD" NOME=1
    ../psp64-test-tools/strict.sh "$PWD/build-test/Source" Majora dynarec noaudio 45 <new-run-name> 2

- Core 2 checks alignment; core 1 is faster. `INPUT=<file>` with lines like `1200 1204 SHOT` takes screenshots.
- Any "Alignment" or "MEMMAP" line is a real fault on a PSP. `lv.q`/`sv.q` need 16-byte alignment. Avoid `ulv.q`: it corrupts
  FPU registers on a PSP-1000. Many source files have CRLF line endings; keep them.
- Before shipping a zip: `python3 ../psp64-test-tools/ndc.py <zip>` must say "aligned".
- VFPU timings: https://pspdev.github.io/vfpu-docs

## Waiting on the user
The real-PSP test: whether Audio shows "Media Engine on" in Asynchronous, how Audio Rate Match sounds, and that the picture
is right with test4.

## Fog colour pass (2026-12-24, test7, measured on the PSP)

Zip: `packages/PSP64-Test-test7.zip` (same games and buttons as test6). Uncommitted.

- `sceGuGetMemory` returns uncached memory (`sceGuStart` ORs the list address with 0x40000000). The fog path copied vertices
  from uncached to uncached, then read and rewrote every colour there.
- Now, only when fog is on, triangles are converted into the cached `clip_vtx` buffer (`TempVerts::Use`, BaseRenderer.cpp).
  `PrepareFogVertices` writes the fog copy once (16 bytes per vertex, no texture coordinates), colours are changed in cached
  memory, and `CopyForGE` writes the main copy once (RendererPSP.cpp). Any new draw of these vertices must use `CopyForGE`.
- Blends with several states used to restore i > 0 from vertices already painted with the fog colour. They now restore the
  real colours. Majora's stretch has no such blend, so this case is untested.
- PPSSPP, old against new: 103 of 103 Majora pictures and 160 of 160 from Ocarina, Star Fox, GoldenEye, 1080 and Yoshi are
  identical; RAM hashes and flips match; no alignment faults in Majora with strict checks. Diddy Kong Racing wasn't reached.
- Real PSP baseline: `results/psp/test-001` (test6). Recolour was 6.6% of Majora's time, which is the most this can save.
  Part of the conversion cost moves from "convert" to "recolour", so compare the total (us_per_vi) as well.
- Compare: `python3 Tools/autotest/compare.py results/psp/test-001/results.txt <new results.txt>`

### Result on the real PSP (`results/psp/test-002`, one run each)
| Game | test6 us/VI | test7 us/VI | Time |
|---|---|---|---|
| Majora's Mask | 17399.9 | 16679.0 | -4.1% |
| Super Mario 64 | 10846.8 | 10822.3 | -0.2% |
| Mario Kart 64 | 18824.6 | 18989.6 | +0.9% |

- Majora: recolour time fell 52% (timers included), which accounts for nearly all of the saving. Speed with the timers' cost
  taken out: ~99% to ~103.5%. Seconds below 95%: 35 to 29 of 100. The slowest second is still 48%.
- Mario Kart draws no fog and its graphics share didn't change (15.4%), so the +0.9% is outside graphics. Cause unknown: it could be
  variation between runs or code placement. Running the same zip twice would tell.
- All 6 pictures are identical to test6 on the PSP. Frame counts match. The RAM hash differs in all three games; Majora's matched
  PPSSPP in test6 and doesn't now. Cause unknown; the other two already differed between PSP and PPSSPP.

## Majora's dips: recompiling (2026-12-24, test8, NOT yet run on the PSP)
Zip: `packages/PSP64-Test-test8.zip` (same games and buttons as test7). Uncommitted. Backup of the state before it:
`../psp64-test-tools/backup-before-dips/`.

Cause: in the test stretch Majora tells the CPU 7 times to forget its cached code. PSP64 then threw away all compiled
code (about 3,700 blocks each time) although at most 167 blocks had really changed, and recompiled it.

Change (`Source/Core/Dynamo.cpp`, `Source/DynaRec/Fragment*.cpp`, `FragmentCache.*`):
- Compiled blocks are set aside. Each is put back when the game reaches it, if its N64 code is still the same
  (two hashes); otherwise it is dropped and recompiled. Majora: 17,444 put back, 10 dropped.
- A recording that was aborted is tried again; before, that code stayed interpreted until the next flush.
- Targets of forward branches are counted too (threshold 64), so code reached only that way gets compiled.
- Full flushes stay for savestate load, FPU mode change, OS patching and mostly TLB-mapped code (GoldenEye).
- The log has a new line, "compiled code: set aside ..., blocks put back ..., changed and dropped ...".

Checked in PPSSPP (its timings are not PSP speed):
- Work per VI, new/old: median 0.85 over 46 games, worst 1.07 (Cruis'n USA).
- Frame counts in the three test games are the same as test7. The same run twice gives the same RAM; the strict
  alignment run gives that RAM too.
- `ram=` differs from test7 on purpose: compiling different code moves interrupts slightly. Pictures differ by a frame
  of timing, a snowflake or a random item for the same reason. Compare frame counts and pictures, not RAM.
- Cost: 0.4-0.5 MB less free memory in the test games (3.0-3.7 MB left).
- Killer Instinct Gold can freeze in its demo in both builds: 3 of 36 timings in test7, 1 of 36 in test8.

Next: run test8 on the PSP, then
`python3 Tools/autotest/compare.py results/psp/test-002/results.txt <new results.txt>`. In test7 the dips were at seconds
21-22, 51-52, 76-77 and 91-92.

## CVT.W rounding fix (2026-12-24, test9, NOT yet run on the PSP)
Zip: `packages/PSP64-Test-test9.zip` = test8 plus this fix (`ConvertFloatToWord` in
`Source/DynaRec/mips/CodeGeneratorPSP.cpp`; earlier files in `../psp64-test-tools/backup-before-cvtw/`).
Compiled CVT.W ignored FCR31.RM. Games truncate by setting RM and using CVT.W, so Bomberman 64 got an index one too high.
- PPSSPP: same frame counts as test8 in the three test games; Super Mario 64 and Majora look the same. The Mario Kart
  race plays out differently (positions, items), so small Mario Kart speed differences against test7 mean little.
- 44 other games: same frame counts as before, except Killer Instinct Gold, whose demo is random.
- Superseded by test10 (below).

## TLB lookup fix (2026-12-24, test10, NOT yet run on the PSP)
Zip: `packages/PSP64-Test-test10.zip` = test9 plus this fix (`OS_HLE___osProbeTLB` in `Source/OSHLE/OS.cpp`; earlier file
in `../psp64-test-tools/backup-before-probetlb/`). The patch used `tlb.mask`, which has the low 13 bits set, where the
game's routine uses the bare PageMask. Mario Golf got its first display-list buffer 0x1000 too high and drew image data.
- The three test games and 47 other games end with the same RAM as test9.
- Run test10 on the PSP in place of test8 and test9.
- Superseded by test11 (below).

## Mario Golf picture and full texture memory (2026-12-24, test11, NOT yet run on the PSP)
- Superseded by test12 (below).

Zip: `packages/PSP64-Test-test11.zip` = test10 plus the changes below. Earlier files: `../psp64-test-tools/backup-before-golf-picture/`.
There were four separate faults:
1. Texture memory filled up. Unused textures stay for 20 display lists, so after a change of view 36-56 new ones got no
   memory, and were never tried again. `CTextureCache::MakeRoomFor` now frees the oldest ones that no PSP list in progress
   can use (two presents old) and retries, at most once per display list for each texture.
2. The course is drawn once into 0038f800 and copied to the screen every frame. `DLParser_CopyFromScreenImage` saves the
   back buffer with `sceGuCopyImage` when it is first read, and draws the copies from there. The pause menu copies the
   last finished picture, tinted; that comes from the front buffer. Only for unscaled 16-bit copies of a screen-wide image.
3. Images less than half as wide as the screen buffers were drawn in the corner. That drawing is now skipped.
4. The ground's combiner (0x00115407f1ffca7e) has its picture in the second texture. `IsTexture1Blend` uses that one; the
   faint detail pattern of the first is lost.
Checks, all in PPSSPP and with the program from the zip: see KNOWN_ISSUES.md for what is left.
- Mario Golf, cores 1 and 2: same pictures and memory on both. Only the first hole was played.
- 48 games: same status, frame counts and memory as test10. Pictures differ in 9 games. Those looked at side by side are
  better or closer to a run with 3.9 MB of texture memory.
- Three test games, cores 1 and 2: 1650, 1500 and 1976 frames and the same memory as test10. Pictures identical to test10
  on core 1; on core 2 single pixels differ by 1.
On the PSP: compare with `results/psp/test-002`. The copy costs one screen transfer when a picture is first read, then
38 rectangles per frame in Mario Golf; not measured on hardware.

## Clip areas, Tetrisphere, course depth (2026-12-24, test12, NOT yet run on the PSP)
Superseded by test13 (below).
Zip: `packages/PSP64-Test-test12.zip` = test11 plus the changes below. Earlier files: `../psp64-test-tools/backup-before-golf-rest/`.
1. `BaseRenderer::SetScissor` turned the clip area upside down, as OpenGL needs. The PSP counts from the top. In the 48
   games, pictures change in 23: F-Zero X's split screen and the top of Kirby 64 are plainly fixed. In 1080, Banjo-Tooie,
   Conker and Pilotwings only edges differ, because PPSSPP sizes its buffer by the clip area; with its software renderer
   1080 is identical.
2. `RDPStateManager::GetUpdatedTextureDescriptor` limits a clamped tile to what texture memory can hold. Tetrisphere
   declared 345x345 for 44x44 textures and wanted 6-16 MB.
3. `DLParser_TexRect`, when colour and depth image are the same, calls `CopyDepthImage`: `SaveDepth` and `RestoreDepth`
   copy the depth buffer with `sceGuCopyImage` (all 512 columns, unchanged). PPSSPP's hardware renderer ignores such
   copies; use `SOFT=True` with autotest.sh. There 6 of 18 pictures change by a few pixels, at the club head behind the
   tee. No hill in front of the golfer was seen, so the effect on hills is unproven.
Left: see Mario Golf in KNOWN_ISSUES.md.
Checks, all in PPSSPP and with the program from the zip:
- Mario Golf, cores 1 and 2: 16 of 16 pictures identical, same memory. Holes 1 and 2 were played with the same source.
- 48 games: same status, frame counts and memory as test10.
- Three test games, cores 1 and 2: 1650, 1500 and 1976 frames, same memory on both and as test11. Majora's end
  picture now shows the A button ("Put Away"), which test11 clipped away; the other pictures match test11.
- The normal build compiles. The zip is aligned and holds no ROMs.

## Shorter compiled code, games that didn't start (2026-12-24, test13, NOT yet run on the PSP)
Superseded by test14 (below).
Zip: `packages/PSP64-Test-test13.zip` = test12 plus the changes below. Earlier files: `../psp64-test-tools/backup-before-dynarec-speed/`.
1. Recompiler (`CodeGeneratorPSP.cpp`, `N64RegisterCache.h`, `DynaRecStubs.S`, `IndirectExitMap.*`):
   - The upper half of a register is marked pending when it is only the sign of the lower half, and stored when needed.
     Not assumed for $sp and $gp: Killer Instinct Gold keeps 64-bit values there and hung.
   - Direct exits update Count and the next event in place. Indirect exits look in `gIndirectTargets` (512 entries) first;
     `IndirectExitMap_ForgetTargets` must be called whenever fragments are dropped.
2. `R4300.cpp`: loads leave the register alone when `R4300_LOAD_FAULTED()`. This was Turok 2's and Turok 3's hang.
3. `CPU_DataPageFault` (`Dynamo.cpp`): after the first page fault on data, code is compiled with address checks and the
   older code is dropped at the next safe point. Games that page data (both Turoks, Conker) lose the unchecked loads.
4. `ROM_BootChecksumMatches` (`ROM.cpp`): the boot code's check is skipped only if the sum is wrong. Of 308 ROMs that is
   Pokemon Stadium, Milo's Astro Lanes and n64-systemtest. It reads 1 MB at each start; not timed on a PSP.
5. `RDPStateManager.cpp`: a repeating tile cut out of a wider image is halved while its real size still fits. Not after
   LoadBlock, and not if the tile really is larger (Mario Tennis' court).
Instructions per VI in PPSSPP, test12 -> test13: Super Mario 64 3507 -> 3240, Mario Kart 5793 -> 5315, Majora 4780 -> 4466,
Mario Golf 2109 -> 2023. These are instruction counts, not PSP speed.
Checks, all in PPSSPP and with the program from the zip:
- Three test games, cores 1 and 2: 1650, 1500 and 1976 frames, same memory as test12. Mario Golf, cores 1 and 2: same memory.
- 48 games: 41 the same as test12 in status, frames and memory. Pokemon Stadium and Turok 2 now draw. Conker is a few frames
  apart, same scenes. Castlevania LoD: other memory, still draws nothing. Smash Bros, Kirby 64 and Wave Race follow Turok 2
  in the same run: other memory, same pictures; run alone they matched test12 in the build before change 3.
- Pictures: the same except in 1080 (fixed), Conker, and 0.01% of one in Resident Evil 2.
- The normal build compiles. The zip is aligned and holds no ROMs.

## Shorter compiled code, part 2 (2026-12-24, test14, NOT yet run on the PSP)
Zip: `packages/PSP64-Test-test14.zip` = test13 plus the changes below. Earlier files: `../psp64-test-tools/backup-before-mult/`.
All in `Source/DynaRec` (`mips/CodeGeneratorPSP.*`, `mips/AssemblyWriterPSP.*`, `mips/DynaRecStubs.S`, `N64RegisterCache.h`, `AssemblyBuffer.h`, `Fragment.cpp`):
1. MULT/DIV leave the result in the PSP's HI/LO; `StorePendingMult` writes it when needed. Correct, but no measurable gain.
2. `GenerateCheckedAccess`: K0 and K1 hold host pointers for the last two base registers, 0 if one doesn't point to RAM.
   Later accesses only test for 0. Any C call from generated code must be followed by `ForgetBasePointers` or, on a slow
   path, `ReloadBasePointers`: the kernel may use K0/K1. test13 used them too, but only for $sp and unchecked accesses.
   Bytes and halfwords now check the base register, not the final address, as words always did.
3. Direct exits: the current position is stored only when leaving (`_DirectExitEvent`, `_DirectExitUnlinked` read it from the
   word after the exit). Delay is cleared only after a branch left to the interpreter (`ClearDelay`).
4. `FillDelaySlot` moves an earlier instruction into the empty slot after a branch; `FinishBranchHandler` does it for exits.
5. An exit that still has its delay slot to do is never linked to a fragment: that one would run on past the branch.
**Trap:** the JR exit must test StuffToDo. `mtc0 Status; jr ra` enables interrupts; without the test they came late.
The three test games and Mario Golf still passed: only the 48 games showed it (30 of 48 the same, two without a picture).
Instructions per VI in PPSSPP, test13 -> test14: Super Mario 64 3240 -> 3041, Mario Kart 5315 -> 5005, Majora 4466 -> 4258,
Mario Golf 2023 -> 1924; the 48 games 5% on average, at most 17%. These are instruction counts, not PSP speed.
Checks, all in PPSSPP and with the program from the zip:
- Three test games, cores 1 and 2: 1650, 1500 and 1976 frames, same memory as test13. Mario Golf (core 1), Turok 2 and 3: same memory.
- 48 games: 46 the same as test13 in status, frames and memory. Conker differs, but its memory depends on the size of the
  generated code: test13 with two NOPs added per exit changes it too. Up to VI 2800 it is the same, and it reaches its menu.
  Mortal Kombat Trilogy runs right after it; run alone it is the same as test13.
- Pictures: the same except in Conker and 0.01% of one in Resident Evil 2, which differs in every version.
- No invalid memory accesses. The normal build compiles. The zip is aligned and holds no ROMs.

## Games that failed only with the recompiler (2026-12-27, test15, NOT yet run on the PSP)
Zip: `packages/PSP64-Test-test15.zip` = test14 plus the changes below. Earlier files: `../psp64-test-tools/backup-before-recfail/`.
Which games: COMPATIBILITY-SURVEY.md, section 1. All general, nothing for a single game:
1. r0: instructions that write only r0 are nops, JALR with rd = 0 too (a common multiplication routine has `mflo zero`).
2. Only the stack pointer is trusted to point to RAM; other addresses are always checked. LDC1/SDC1 stay with the interpreter.
3. TLB-mapped code: a fragment is set aside when other code is mapped at its address (`CPU_CodeMapped`, `ParkStaleMappedCode`).
   `mMappedPages` finds the fragments by page; searching all of them made GoldenEye take 2.8 times as long.
4. FPU registers: `_DoubleToFloat` rounds to nearest even. `ExpandSimDouble` / `StoreFPR_Half`: before the upper half of a
   simulated double is written alone, its lower half becomes real again.
5. FPU on/off: `GenerateCheckCop1Usable` tests Status.CU1 once per fragment, at its first FPU instruction. Before, results
   computed before the "FPU unusable" exception were overwritten when the system loaded the thread's registers (Resident
   Evil 2). LWC1/LDC1/SWC1/SDC1 handlers look the state up when they run, not when they are compiled.
6. Interrupts: a slow load (`READ_BITS`) leaves compiled code only for an exception, not for a waiting interrupt: it used to
   skip the load. Patches that end in ERET take waiting interrupts.
7. `Patch_ApplyPatch`: __osDisableInt and __osRestoreInt cost 8 instructions, other patches 100 as before. A repeated call from
   the same place costs 100 (`ChargeWaitingLoop`): with 8 always, Quake 64 took 3.7 times as long.
8. `CPU_CheckOverwrittenCode`, at osWritebackDCacheAll: compares every 64th fragment with memory and sets all of them aside
   if one changed. Resident Evil 2 unpacks code over code and never invalidates the instruction cache.
9. OS patches that use the FPU raise the exception if it is off; patches are reinstalled if their code changed.
Checks, all in PPSSPP:
- Three test games, cores 1 and 2, program from the zip: 1650, 1500 and 1976 frames, same memory on both cores.
- 48 games (build p33, the same source except for one comment): all end normally. Memory differs from test14 in all of them,
  because of the timing. Frames: the same or more, except GoldenEye 35 -> 31, Banjo-Kazooie 32 -> 31, Perfect Dark 38 -> 37
  in the measured 100 VIs (cause not looked at). CPU time: 5.5% more on average over 45 games (left out: Castlevania LoD
  and NY2E, which now draw, and Forsaken), Banjo-Tooie 24%, Conker 16%, NW4E 43% but with more frames.
- No "Invalid access" on core 2: three test games, GoldenEye and seven others, Goemon, Forsaken.
- The normal build compiles. The zip holds no ROMs.
**Lesson:** the first 48-game run passed in status and frames while GoldenEye and Quake 64 took 3 times as long: compare the times too.
**Lesson:** a value that is right in compiled code and old after an interrupt: look at how the system saves that register.

# Known issues and findings (updated 2026-12-29)

test2, test6, test7, test16 and test17 (2026-12-23, 24 and 28) and 1.0.0 (2026-12-29, with sound) ran on a real PSP. The rest was only
checked in emulators.

- **With sound on, Mario Kart 64 (93%) and Majora's Mask (95%) are not at full speed all the time** (2026-12-29). The slowest second was 63%
  and 48%. DaedalusX64 1.1.8 has more seconds at 97% or above in both games, although its average is lower.

- **Majora's Mask stopped once on the real PSP with test16 (= RC3), 2026-12-28; test17 played it to the end the same day.** The most
  likely cause is an empty battery: 27% and not plugged in at the start of that run, 0% at the start of the next one (on the charger).
  Not proven: test16 was not run again. test17 differs in two ways: a log line per second (`NZSE-trail.txt`), and a fix for
  a hardware-only fault: `_DirectExitEvent` and `_DirectExitUnlinked` read the exit pc through the data cache, but code is written past
  it. That fix is in RC4. If it happens again, look at the last lines of the trail.

## Open bugs
- **Real PSP crash (2026-12-03, PSP-3000, ARK 5, extra RAM on): Super Mario 64 and Mario Kart 64 boot briefly, then
  the PSP powers off. Likely cause found and fixed 2026-12-23; test2, test6 and test7 ran on the PSP without it.** `NDCPlane`
  (BaseRenderer.cpp), read with `lv.q` whenever a triangle is clipped, had lost its 16-byte alignment. The PSP raises
  an address exception there; PPSSPP doesn't check by default. Whether it faults depends on where the linker puts the
  table: it is aligned in daedalus-psp-test.zip (2026-11-21) and misaligned in v11, v12, PSP64 1.0.0 rc1, rc2 and
  1.0.0. The crash handler was also handed the address of a pointer in place of a register block, so each crash
  overwrote about 300 bytes of other data.
  A second candidate, also fixed 2026-12-23: since 583ac5aa (2022-04-15) headphones counted as a TV cable, which set up
  TV-size buffers and display mode at boot. Not known whether headphones were plugged in when it powered off.
  To check alignment in PPSSPP: CPUCore = 2 (IR), FastMemoryAccess = False, IgnoreBadMemAccess = False, and look for
  "Alignment: Invalid access" in the log. Leave out mediaengine.prx (PPSSPP stops at its hardware access).
- Async audio (Media Engine): sound plays on a real PSP (2026-12-23), but it isn't known whether the Media Engine or the
  main-CPU fallback played it; the Audio setting shows it since test3. No emulator runs the Media Engine.
  Possible fault, not seen: the main CPU can write a 64-byte cache line back over sound the Media Engine wrote next to
  its data, since N64 buffers are only 16-byte aligned. It would be heard as clicks in Asynchronous only.
- Sound still stops during level loads longer than the 70 ms queue.
- n64-systemtest: the interpreter finishes since 2026-12-23 (871 of 3718 tests fail, none that v9 passed). The recompiler
  still aborts at "Unaligned jump exception".
- Recompiler BEQ/BNE/SLT/SLTU/SLTI/SLTIU compare the low words only. In six games (2026-12-23) the 64-bit result never
  differed in the tested stretch, and a full compare adds 5 instructions per branch, so it is left as it is.
  `night-cmp64.patch` is incomplete. SRA of a value that isn't sign-extended is also wrong.
- GoldenEye's stall near VI 384 was the per-line cache flush, fixed 2026-12-23 (see CHANGELOG). The gun barrel scene shows
  black patches in PPSSPP.
- The dynarec hung at boot under PPSSPP's JIT and IR cores (SM64 at pc 0x80000170 by VI 128; earlier runs saw
  0x70000574). Fixed 2026-12-03: jump patching read its own generated code back, and those emulators return a
  block marker opcode for the first word of each block they compile, so an exit jump was misread as a branch
  and corrupted. The code is now cache-invalidated before it is read, and the stuff-to-do stub tests the flag
  instead of being patched in place. SM64 now runs with the dynarec in PPSSPP (VI 2048 in 38 s, title screen;
  frames identical to PPSSPP's interpreter core). capture.sh: DYNAREC=1, PPSSPP_CPUCORE=0|1|2.
- A "corrupt spiky Mario head" seen once with the dynarec turned out to be SM64's own idle face animation
  (head turned, nose/cap stretched, sparkle stars): the interpreter shows the same poses over a longer run.
  Dynarec and interpreter reach a given animation frame at different VIs, so compare series, not one shot.
- Factor 5 graphics: Naboo reaches its title and story text (the gold blocks there were missing textures, fixed in test20). Rogue Squadron reaches chapter 1's text.
- Resident Evil 2 (2026-12-03, 3b9be6e5 + f995f13f): video ucodes are ported and routed by ucode checksum; the resize
  ucode (0x450f) produces a correct 436-wide screen in RDRAM, which the game copies with a 512-wide S2DEX BgCopy used as
  a linear memcpy. Drawing that copy at the VI width makes the legal screen readable in PPSSPP (was sheared noise).
  f18d13e7: the copy ignores the game's scissor, so the logo is no longer cut off. 416fb83a: the interpreter now skips
  RE2's counting idle loop (`b self; daddiu a0,a0,1`), so it runs at ~58 VI/s instead of 5.6. 8137029f: the DP
  interrupt of an HLE graphics task now arrives 4000 cycles after the task, after its SP interrupt (as in mupen64plus);
  RE2's scheduler lost the early DP and stopped after the legal screen. 9bcbeae3: the linear copy takes any VI width
  (320 title, 436 legal, 596 rooms), draws in 256x256 tiles and reconverts the source every time; the 596-wide rooms
  were skewed (the "whole game skewed" report) and the title/room backgrounds stayed garbled from the texture cache.
  PPSSPP interpreter, no input: legal screen, violence warning, intro FMV (decoded, see below), title menu and the
  attract demo (R.P.D. hall and statue room with 3D characters and dialogue) now render. Still open: the intro FMV is
  decoded (0x3b44/0x3d84 run ~260 frames) but never shown, since the frames go straight to RDRAM; during a room
  change a few tiles can show undecoded data for a frame; gameplay with input and audio (MusyX) untested; the
  reconversion costs ~2% in the interpreter; the dynarec skips it too since 2026-12-03 (`SHACK_COUNTLOOP`: RE2 in PPSSPP's JIT core VI 3200 -> 3648 and flips 1192 -> 1640 in 68 s, same title screen; SM64 unchanged).
- Gauntlet Legends streams its display list: a no-push `G_DL` to itself (`DE010000` at `0x00211B58`) parks the RSP until the CPU rewrites that command with a no-op. Fixed 2026-12-03 (6c8737ee): the list is suspended there and resumed on a later VI once the command changes. PPSSPP interpreter now shows the title/licence screen with the 3D cube at ~65 s (was black; v12 hung at VI 448). The interpreter slowness after VI 448 was an unskipped `j self; nop` idle loop (the interpreter's J speedhack was commented out); enabled 2026-12-03, now ~21 VI/s there (VI 1024 at 63 s, was VI 512 at 50 s). Still gameplay and audio (MusyX) untested, and no JPCSP or PSP run yet.
- A fresh PPSSPP interpreter run of the rebuilt v12 test control (with capture logging) reproduced the VI 448 stall at PC `0xE009F64C`; it captured one screenshot request at VI 300, triggered at VI 450, and did not advance afterward. The existing PSP64 test build previously reached VI 576 with the GBI1 guard but still rendered a black framebuffer. There is no passing visual result yet.
- The automated `Tools/regress.py` launch path is not usable in this Codex sandbox: direct `Popen` exits in about 0.4 seconds after PPSSPP's Vulkan probe and never writes `autoload.log`. Opening the same staged EBOOT through PPSSPP's UI starts it correctly. The sandbox also blocks `pgrep`/`ps` process inspection; Activity Monitor was used to verify idle state. No paired automated A/B result has been collected here.
- Ocarina of Time hung under the overnight test script, with and without the fixes; likely a shared save file in the
  script, not confirmed.

- First start without a `Roms` or `SaveStates` folder ended the program ~2 s after boot. Fixed 2026-12-03 (a9c29991).
- Savestate load list showed "Empty slot" / wrong previews and Triangle-delete did nothing. Fixed 2026-12-03 (a2c0d456), checked in PPSSPP with fixture slots.
- Paper Mario is not hung in the PPSSPP interpreter. With the J idle-loop skip (2026-12-03) it reaches VI 1152 in 45 s there (was 256, ~6 VI/s), Its black suite screenshots were a harness problem, not the game: see the screenshot entry below.

- In-emulator screenshots (`ScreenShots/<game>/sd*.png`, used by `Tools/regress.py`) were always black under PPSSPP: `SaveScreenshot` read VRAM directly, and PPSSPP keeps rendered frames on the host GPU until a GE block transfer. Fixed 2026-12-03: the frame is copied to RAM with `sceGuCopyImage` first. Earlier regress reports' "shot diffs 0.0%" compared black images, so those rows checked speed, audio and saves only (capture.sh UI shots were real). A same-build full-suite run now gives 15/15 PASS with 22 of 44 shots showing real frames; the rest are genuinely black moments (e.g. SM64 fades).

- Found 2026-12-23 and not fixed:
  - Turok 2 and Turok 3 (never drew), Pokemon Stadium (stopped while booting) and 1080 Snowboarding's logo and legal text
    (vertical stripes): fixed in test13, PPSSPP only, intros and titles seen but no gameplay. In Turok 3 the title has a
    black box behind it on a white background; not checked against a real N64.
  - Star Wars Racer and Shadows of the Empire do start; the earlier test stopped before their first picture.
  - Castlevania: Legacy of Darkness drew nothing by VI 4700: fixed in test15, PPSSPP only.
  - Gauntlet Legends runs at ~12 VI/s in PPSSPP; button input with the recompiler is unconfirmed.
  - PSP-1000: only tested in PPSSPP with 32MB of memory so far. `ulv.q` changes FPU registers there; PSP64 no longer uses it on that model since 1.0.1.
  - Light, segment and DKR counts in display lists are not range checked.
  - The recompiler misses some TLB exceptions. (Code compiled from mapped addresses is dropped since test15 when something
    else is mapped there.)
  - Savestates don't store pending PI/SI/SP/DP events. ROMs with the same file name share saves. A failed save shows no
    message. Leaving with HOME can lose the last ~64 VIs of save data.
  - The PSP can't go to sleep while PSP64 runs. ZIP files are listed but can't be opened.
  - SRAM is limited to 32KB (Dezaemon 3D needs more).
  - The AI-register cheat code (type 04) was removed; three entries in PSP64.cht use it.

- Found 2026-12-24 while comparing 50 games; all of them also happen in test7:
  - Mario Golf: course, display and pause background fixed in test11; course depth and the box showing how the ball lies in
    test12. PPSSPP only; holes 1 and 2 played through, one character. Left:
    - The page-turn between shots (about VI 4160-4203 after the first shot) is black or noisy for under a second. The CPU
      copies the finished screen from RDRAM into 64x32 tiles at 002ea000, and PSP64 never writes its picture back to
      RDRAM. A fix needs a write-back at the right moment; nothing in the display list announces it.
    - The 32x32 images 00105320, 001b8bc0 and 001b60e0 (the first is a small copy of the screen) are never filled. The
      game passes them to character materials (segments 12-14), probably for a metal character. Filled with pink in a
      debug build, nothing changed in 38 pictures of holes 1 and 2, so it is left. Unchecked with other characters.
  - Killer Instinct Gold sometimes freezes in its demo (no new frames, CPU waiting at 80003db0). Depends on timing:
    3 of 36 runs in test7, 1 of 36 in test8. Not cured by the CVT.W fix in test9.
  - 1080 Snowboarding: the logo and "Press START" in the demo showed as garbage blocks: texture memory was full. Fixed in test11.
  - Textures that don't fit are still drawn as garbage when one picture needs more texture memory than there is (VRAM left
    over plus 1.5 MB). No tested game does since test12: Tetrisphere declared 345x345 for its 44x44 textures.
  - Clip areas not centred on the screen were drawn upside down on the PSP from 27293170 (2025-06-21) to test11. Fixed in test12.

- Open on 2026-12-28 (PPSSPP only):
  - Turok 2's intro lost its fog in test20. Its blender mode (0c19) asks for none, but it was not compared with a real N64.
  - AI_LEN reads as the length last written, not as what is left. With the real value GoldenEye drew 31 pictures instead of 64 in the
    measured stretch and Rayman 2 3 instead of 30. Tried and withdrawn.
  - Texture memory that a game changes in place can stay old on the screen (`gCheckTextureHashFrequency` is 0 on the PSP).
  - More than 320 indices in one batch of triangles are dropped. Not seen in the 48 test games.
  - `crc=` in the results of the automatic test is the ROM's own checksum, not one of the picture. Compare the PNG files.
  - Dr. Mario 64: the background during play is garbage. The game draws it once and copies it from N64 memory; PSP64 never
    writes drawn pictures back there. Mario Golf's page-turn has the same cause.
  - All-Star Baseball games: some text shows as blocks. Top Gear Hyper-Bike: black ground and garbled textures at times.
    NBA Jam 99: stripes in an early screen.
  - Michael Owen's WLS 2000 was only seen up to the menu before a match, World Driver Championship up to the car choice.
  - Gauntlet Legends (8.9 ms of CPU time per VI) and Battle for Naboo (5.4 ms) are still slow.
  - The recompiler computes most doubles with single precision. If a game misbehaves, try Advanced Settings, "Fast Math" off.
  - Compiled code that the CPU overwrites is noticed only at osWritebackDCacheAll and only from a sample. A small change
    (under 64 fragments) can be found a few calls late.

## Not verified
- TV output with a cable.
- Savestate save/load with the FPR upper halves.
- Perfect Dark denormal fix (JPCSP has no flush-to-zero).
- Real hardware, and any speed effect there.

## Ideas for later
- Keep doubles compiled for games that switch Status.FR (today: interpreted after the first switch).
- Two prebuilt FPR pointer tables to make mode switches cheaper (Donkey Kong 64 switched ~86,000 times in one run).
- Save the VM package setup for JPCSP as a script.

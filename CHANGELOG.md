# Changelog

Copyright (C) 2026 jorgechavezxyz

This file records PSP64 work. PSP64 remains a GPL-2.0-or-later derivative; see [copying.txt](copying.txt) and keep all upstream notices.

## PSP64 1.0.1 (2026-12-29)

- Sound of slow games keeps its normal pitch. Until now a game at 75% speed played everything about five semitones lower. Now short pieces
  (9 to 32 ms) that fit are played again, so sound lasts as long as the game takes, without gaps. Setting: Match Sound Rate.
- PSP-1000: 4MB instead of 6MB for recompiled code, and up to 4MB (about 3MB) instead of 2MB of the game in memory. About 1.5MB more stays
  free, so that long sessions should not run out. Games with much code (Donkey Kong 64) are recompiled more often.
- PSP-1000: copying memory no longer uses an instruction (`ulv.q`) that changes numbers of the running game on this model only.
- Games that don't fit in memory: up to 64KB are read from the memory card at once instead of 8KB pieces, so loads need fewer reads.
- Checked in PPSSPP with 32MB and 64MB of memory, not on a PSP. PPSSPP doesn't have the `ulv.q` fault, so that fix is unproven.

## PSP64 1.0.0 (2026-12-29)

The first normal release. After the release it ran three games to the end on a real PSP, with sound (results/psp/compare-002).
Against DaedalusX64 1.1.8: sound almost never breaks off (0.0-0.4% of the blocks, 12.8-37.2% there), average speed 99.7%, 93.3% and
94.7% in Super Mario 64, Mario Kart 64 and Majora's Mask (99.9%, 89.8% and 93.0% there).

- Menus: plain names and a one-line explanation for each setting. "Game Settings" holds what players change (sound, controls, frame skip,
  zoom), "Advanced Settings" the rest. Circle goes back and keeps the changes; there is no Save or Cancel any more, and the card is only
  written if something changed. Reset All Settings asks first.
- Default change: "Load Games" is "Completely". The whole game goes into memory if it fits, so the card is not read during play. Starting
  a game takes longer. A saved choice stays as it was.
- Default change: Sound is "On" (second processor). It is slower than "Off", which is still in Game Settings. Games with saved settings
  keep their choice. This came with the last replacement of the 1.0.0 zip on 2026-12-29; the zips before it had sound off.
- In PPSSPP, which has no second processor, "On" plays sound on the main CPU. It crashed there before.
- Everything is called PSP64 now: menus, log, build scripts (`build_psp64.sh`) and the cheat file, `PSP64.cht`. A `Daedalus.cht` still
  works if there is no `PSP64.cht`. The credits and licenses of DaedalusX64 stay. The project
  itself moved to github.com/jorgechavezxyz/PSP64 the same day; the old address still leads there.
- The language chosen in the settings is loaded at the next start; it was forgotten before. It changes at once in the menu.
  Translations follow the new texts; Spanish was redone.
- Menu text sometimes had a wide black smear, wrapped lines with accents repeated letters, and long tab names ran into the clock. Fixed.
- Tools/compare: an automatic test, with sound, of DaedalusX64 1.1.8 against PSP64 on the same PSP. Its first version
  pressed no buttons on a real PSP; fixed the same day.

## PSP64 1.0.0 RC5 (pre-release, 2026-12-29)

Test builds: test18; test20 (fog, Factor 5 textures); test22 (Blast Corps, all of RC5).

Checked in PPSSPP only, not yet on a PSP.

- Indiana Jones no longer stops at about VI 6150. A TLB exception in an instruction that compiled code leaves to the interpreter
  (LDC1, SWL, ...) did not end the compiled block, so the rest of the block ran twice.
- Majora's Mask: when the buffer for compiled code is full, only the oldest part is removed, not all of it. In the slowest second
  compiling took 45% of the time, now 25-27%.
- LDC1, SDC1 and pairs of SWC1 are compiled. They went to the interpreter, in some games over 3,000 times per VI.
- Pictures made of several passes are added up. Only the last pass was visible: Mystical Ninja's logo was black, Tony Hawk 2 and Mischief Makers' title were too dark.
- Blast Corps no longer loses its trucks and pieces of the ground in every other picture (test22). Some of its lists start with a few
  leftover triangles, so the last picture looked new and was shown again, in the middle of the next one. This was in RC4 too.
- Indiana Jones and Battle for Naboo have their textures (test20): these games switch textures on with a 2, and only a 1 counted. Before,
  nearly everything was drawn in plain colours.
- Fog (test20):
  - Scenery with fog that failed the alpha test is drawn again: trees in Mario Golf and 1080 Snowboarding, stairs in GoldenEye, rooms in
    DOOM 64. For combiners the PSP can't do exactly, the fog amount was taken for the transparency.
  - Rectangles no longer switch fog off for what follows them.
  - The fog colour is drawn only if the game's blender mixes it in. Turok 2's intro has no fog now: the game asks for none there.
  - Blenders that don't read the picture are opaque.
- The fog colour's alpha is kept (Bomberman 64: beams in the intro).
- From an audit of the source, no visible effect in the 48 test games: an exception comes before an interrupt; copy and clear functions
  leave mapped addresses to the game; compiled SB/SH raise the store's TLB exception; a loaded savestate leaves compiled code; range checks for nested
  display lists, audio buffers and tiles; the right edge in the depth buffer clear.

## PSP64 1.0.0 RC4 (pre-release, 2026-12-28)

RC3 plus one fix. An automatic test build of the same code (test17) ran on a real PSP: Super Mario 64, Mario Kart 64 and Majora's
Mask, with button scripts, sound off, 333 MHz. All three ran to the end.

- Recompiler: the address where compiled code leaves for the next block is no longer read through the data cache. A PSP could read an
  old one after the code buffer was emptied and reused, and go on at the wrong place. PPSSPP has no such cache. Not known
  to have caused a crash.
- Speed on the PSP, average of the measured stretch, full speed = 100% (test7 of 2026-12-24 in brackets):
  Super Mario 64 166% (154%), Mario Kart 64 101% (88%), Majora's Mask 118% (100%).
- Majora's Mask stopped once on the PSP with RC3's code, probably because the battery was empty; see KNOWN_ISSUES.md.

## PSP64 1.0.0 RC3 (pre-release, 2026-12-28)

Everything since RC2 (ae451a23). Development versions up to test7 ran on a real PSP; later changes were only checked in PPSSPP.

More games that failed before (PPSSPP only, with button scripts; none played)
- Of the last 26 failing games 25 now run on. 18 reach a match, race, fight or level: All-Star Baseball 99, 2000 and 2001, NBA Jam 99,
  ECW Hardcore Revolution, WWF Attitude, WWF War Zone, Knockout Kings 2000, Mia Hamm Soccer 64, Dark Rift, Starshot, Top Gear Hyper-Bike,
  Dr. Mario 64, Rat Attack, Namco Museum 64, Bomberman 64, Chameleon Twist 2 and Gauntlet Legends. Seen only in intros or menus:
  Forsaken, Rogue Squadron, Battle for Naboo, World Driver Championship, Michael Owen's WLS 2000, WCW/nWo Revenge and
  Bomberman 64 Second Attack. Indiana Jones gets further but still crashes.
- New graphics microcodes, after GLideN64 (GPLv2+): ZSort (Mia Hamm, WLS 2000), its Boss Game Studios variant (World Driver
  Championship), and Factor 5's for Rogue Squadron.
- The graphics chip's clock counters count; games that divide by them stopped before.
- Code in mapped memory is compiled in Gauntlet Legends, Indiana Jones and Battle for Naboo too, so they are much faster (still slow).
- Sending to the controller port takes a shorter time than reading from it. Forsaken lost a message and hung.
- Every palette of a load is remembered, not only the first. Fixes Rat Attack's scrambled colours.
- The fog colour's alpha is used as blend strength where a game asks for it. Bomberman 64's battles were covered in solid blue.
- Loading a texture block forgets only the texture memory entries it overwrites; mirrored textures with an edge no longer repeat.
- Banjo-Tooie: when the table that counts jump targets is full, only that table is emptied; all compiled code used to go with it.
  It takes 78% less CPU time in the test stretch in PPSSPP.

Graphics
- When texture memory is full, the textures unused for longest are freed. Before, new textures were drawn as garbage for as
  long as they stayed in use. Fixes Mario Golf's text and course tiles, Ogre Battle 64's title, the 1080 Snowboarding
  demo's logo, a background in Resident Evil 2, and wrestlers in WWF No Mercy. Checked in PPSSPP only.
- Games that copy a picture they drew before (Mario Golf's course and pause background) now get that picture. The PSP's
  graphics chip makes the copy; it takes 261 KB, only in games that use it. Checked in PPSSPP only.
- Drawing to small work images no longer lands in the top left corner of the screen (Mario Golf, Mario Tennis).
- Mario Golf: the ground is drawn with its own texture; it was invisible.
- Clip areas are no longer upside down on the PSP (since 2025-06-21). Fixes F-Zero X's split screen, the cut-off top of
  Kirby 64, the missing A button in Majora's Mask, the box showing how the ball lies in Mario Golf, and small strips in other games. Checked in PPSSPP only.
- Textures are never made larger than the N64's texture memory can hold. Fixes Tetrisphere's title and menu, which used up
  all texture memory. Checked in PPSSPP only.
- Mario Golf: the depth of the course is saved and restored with its picture. It takes 278 KB more, only in games that
  copy depth this way. Checked in PPSSPP's software renderer only.
- Fog: the second pass that paints the fog colour is built in one go from cached memory. It used to copy the vertices and
  repaint them in uncached memory, which is slow to read. Same picture. On a real PSP the
  Majora's Mask test takes 4.1% less time (one run each).

- 1080 Snowboarding: logos and legal text were vertical stripes, because strips 8 texels wide claimed 128 KB each. Such
  repeating textures are now cut down to what was loaded. Checked in PPSSPP only.

Games that stopped with the recompiler (checked in PPSSPP only, with button scripts; none played)
- 26 games run on past the point where they used to stop or crash, among them Resident Evil 2, Toy Story 2, A Bug's Life,
  Hydro Thunder, Rocket, Ridge Racer 64, Mario Tennis, Worms Armageddon, San Francisco Rush 2049, FIFA 99 and several wrestling
  and sports games.
- Compiled code respects the FPU being switched off at a thread switch, keeps r0 at zero, finishes a load when an interrupt
  is waiting, rounds doubles to floats as the N64 does, and checks every address except those on the stack.
- Compiled code is dropped when the game maps or unpacks other code over it.
- Replaced system functions __osDisableInt and __osRestoreInt take about as long as the originals.
- "Dynarec Memory Optimisation" is hidden on the PSP: it no longer does anything there.
- Cost: about 5% more CPU time on average over 45 games in PPSSPP. Not measured on a PSP.

Games that didn't start (checked in PPSSPP only, up to the title or menu)
- Turok 2, Turok 3: in the interpreter, a load that caused a page fault overwrote its register before the game could map the page, so
  the retried load had lost its address.
- Turok 3: compiled code skipped address checks if it had only touched normal memory while being recorded. It then read
  invalid memory, which would crash a real PSP. After a game's first page fault on data, all code checks its addresses.
- Pokemon Stadium: a ROM whose checksum doesn't match its header stops in the N64's boot code. For such ROMs, that check
  is skipped.
- Compiled LH in a branch delay slot reported the wrong position on a page fault.

Speed
- Recompiler: shorter code. Upper halves of registers are written only when needed, jumps between blocks are handled in
  place, and jump targets come from a small table. In PPSSPP 8% fewer instructions in Super Mario 64 and Mario Kart 64, 6% in
  Majora's Mask, 4% in Mario Golf; not measured on a PSP yet.
- Recompiler: another 5-6% fewer instructions in those games in PPSSPP. An address register is checked once and then
  reused by the loads and stores that follow, jumps between blocks are shorter, empty instructions after branches are
  put to use, and results of multiplications and divisions are stored only when needed. Not measured on a PSP yet.
- Recompiler: when a game clears the instruction cache, compiled code is set aside and reused if the game's code is
  unchanged; it used to be thrown away and recompiled. Code whose first recording was aborted, or that is reached only
  by forward branches, now gets compiled. Aimed at the slow moments in Majora's Mask; not measured on a PSP yet.

Testing
- Automatic test for a real PSP: `Tools/autotest` builds a separate "PSP64 Test" app that plays Super Mario 64, Mario Kart 64
  and Majora's Mask with scripted buttons, measures the same stretch of each game in every version, saves the results and
  exits. Normal builds don't contain it.

Real PSP
- Fixed a misaligned vector load in triangle clipping, the likely cause of the power-off a few seconds into a game.
- The crash handler no longer overwrites other data; generated code can't be overwritten by stale cache lines.
- The Media Engine starts only when async audio is used, and falls back to the main CPU if it doesn't answer.
- ROMs with short lower-case names (sm64.z64) are listed: the PSP reports them in capitals.
- Fixed a buffer overrun in volatile memory, divisions by zero in audio, and a leak each time a game was closed.
- Headphones were taken for a TV cable (since 2022-04-15), which switched the display setup. TV buffers are now used
  only with TV Output on and a cable connected. TV output itself is untested.
- Triangle clipping can no longer overrun its buffers, and vertex indexes from the game are range checked.
- If audio can't start, the game runs silently; it used to hang.

Sound
- Fewer gaps: the queue holds 3072 samples (70 ms) in place of 2048, and a slow block no longer hides samples that are
  ready to play. PPSSPP with the PSP slowed to 150 MHz, same stretch of game (1984 VIs): silence went from 4.3 s to
  0.6 s in Super Mario 64 and from 9.5 s to 3.2 s in Mario Kart 64 (Audio Rate Match on). The game itself took 1-2%
  longer. What is left is mostly level loads.
- Each block of sound from the game ended with a click, because resampling restarted and dropped a sample. Fixed.
- Audio Rate Match works, and is on for games without saved options: a game below full speed plays its sound slower and
  lower instead of leaving gaps. Games with saved options keep their old value.
- A gap fades out and in, and sound restarts only once enough is queued.
- Waiting for a full queue sleeps instead of spinning. A block larger than the queue no longer hangs the game.
- The Audio setting shows whether the Media Engine is running, and why not if it failed.

Graphics
- Matrix multiply and N64 matrix loading use the VFPU. Same results as before in 4 games in PPSSPP (160,000 multiplies,
  218,000 loads). Estimated gain in Majora's Mask: 0.2% of a frame, 0.8% at its busiest; not measured on a PSP.
- Test builds can split graphics time into phases in `bench.log` (`-DDAEDALUS_GFX_PROFILE=ON`).

Menus
- Up/Down on an empty savestate list crashed, and Circle could not leave it. A game that fails to open now shows a
  message and stays in the menu; it used to start the CPU with nothing loaded.
- The answer to a dialog no longer reaches the menu underneath (confirming Delete with X started the next game).
- Games is the first tab, X plays, Triangle opens the game's options, and the footer lists only buttons that work.

Emulation
- OS patch cache is checked against the ROM; FR=0 odd-register spill and ORI/XORI upper word fixed (from night-work).
- Empty or short Controller Pak files are formatted; complete 32KB Paks in them are kept.
- GoldenEye 007: one instruction-cache clear emptied the compiled code once per cache line, 39,000 times at boot. Now
  once per clear: a stretch that took 38 s in PPSSPP takes 1.2 s.
- OS patches: looking up a TLB-mapped address (`__osProbeTLB`, `osVirtualToPhysical`) gave an address 0x1000 too high for
  most 4K pages, and nothing for larger pages. Mario Golf no longer hangs or crashes in its intro and reaches the course.
  Checked in PPSSPP only.
- Recompiler: float to integer conversion (CVT.W) follows the rounding mode the game sets; it always rounded to nearest.
  Bomberman 64 no longer crashes in its intro, Bomberman Hero shows its levels (they were empty), and Space Station
  Silicon Valley's menu shows its text. Checked in PPSSPP only.
- Recompiler: fixed upper words of MULT, DADDIU, DADDU, CFC1 and folded AND/OR/XOR/NOR/ORI/XORI, and LWL/LWR through
  the slow path. Interpreter: fixed LWR at byte 3. TLB misses on unaligned and doubleword loads report the right PC.
- Gauntlet Legends no longer crashes with the recompiler.
- Factor 5 microcode for Indiana Jones and Battle for Naboo, after GLideN64 (GPLv2+). Not checked against a reference.
- The Controller add-on setting (Rumble Pak) works.

Saves and files
- Saves, savestates and preferences are written to a temporary file and swapped in, and are recovered after a power cut.
- A damaged savestate is refused before anything is loaded. Opening the pause menu writes the save.
- ROM reads are retried; a ROM that can't be read completely is refused.
- Cheat files were never opened (the code looked for a file named "cheat_file"). They now load, so games with
  CheatsEnabled in roms.ini, such as Pokemon Snap, run their codes.
- Savestate folder names no longer contain `/ : ?`. Turok's states move to a new folder name; old ones are not moved.

## PSP64 1.0.0 RC1 and RC2

- Rebranded user-facing PSP build metadata, install folder, docs and package naming as PSP64; creator credit is `jorgechavezxyz`.
- Applied the logo supplied by the project owner to the application art and PSP icons.
- Added a GBI1 no-push self-branch guard after a Gauntlet Legends trace exposed a list that did not return. The test advanced past its prior hang point, but the framebuffer stayed black; this is a partial mitigation, not a game fix.
- Added private PPSSPP regression staging, per-shot VI logging, audio/save/watchdog evidence collection, and targeted game selection. The runner currently covers only the PPSSPP interpreter; the full Phase 0 gate is incomplete.
- GoldenEye still returns to PPSSPP's home screen around VI 192 at PC `0x70000574` in the recorded diagnostic run. Its cause is unknown.

RC2 was published as a pre-release on 2026-12-06. It powers off a real PSP a few seconds into a game; use RC4.

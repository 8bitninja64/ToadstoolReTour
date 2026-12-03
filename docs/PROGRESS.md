# Progress

## 2026-12-02 — session 1 (continued): gameplay
Stage reached: **playable** (a full hole on the first course with scripted input; not yet full-play tested).
Milestones (each verified by screenshots/logs, commits c94840c..da97d92):
1. Overlay modules recompiled (22 code modules + leaf interpreter for 657 data modules), registered at load.
2. Intro movies (THP): locked-cache DMA, global HID2, CP FIFO breakpoint stall (video manager pacing).
3. Title screen, save creation, main menu, character select: ARAM DMA direction fix, card IDs from the disc,
   host-side sync CARD wrappers, non-zero card serial (the game refused serial 0 as a failed card).
4. Gameplay module C/L/V: a full hole (tee shot to putt). Aurora patches 0002-0004, cull-all draws dropped.
5. Ball-trail wedges fixed (Aurora patch 0005: clip GX lines before expansion). Save reload verified.
6. Speed: gameplay 35 -> 53-60 fps (host libc, FIFO parse skipping, persistent vertex-array snapshots).
7. Release model: first start exports DOL + 22 overlay files, compiles (~6.5 min), stamps, boots; package
   tested from a folder with [ ] and a non-ASCII name. Audio verified by recording (69/70 s audible).
8. Linux native build reaches gameplay (lavapipe).
Open: a stretched blue triangle on Mario in some swings; full-play testing; Linux package test.

## 2026-12-02 — session 1: project created, first boot
Stage reached: **booted** (SDK init + first frames); not yet title/menu.

Done (each verified by a build or a run log):
1. Disc identified (GFTE01 rev 0), hashed, extracted with DolphinTool; no prior decomp/recomp exists.
2. Repo forked from the Blitz2003 runtime/recompiler; Blitz game hooks removed; names BLITZ_* → MGTT_*,
   exe ToadstoolReTour.exe, module mgtt_game.dll; Aurora submodule.
3. DOL layout recovered from __init_data's tables; config/code_ranges.txt splits code from data
   (illegal words in "code" 24,512 → 10).
4. SDK signatures: 1048 symbols (MusyX, OS, DVD, CARD, THP, GBA...) + manual names for functions the
   signatures missed.
5. Analyzer: GCC relative jump tables (58 tables, 0 bctr left to callIndirect; functions 3231 → 2799).
6. Runtime fixes: module ABI v2 with a symbol table (no hard-coded Blitz addresses), reserved guest memory
   above the game's stack, time-based VI beam position, HLE OSSetThreadPriority/OSYieldThread,
   update check off by default, trap memory dump.
7. Windows build passes; run reaches DSP boot, memory card probe, threads, 3 display copies.

Status counts: discovered 2799 functions (DOL only), lifted 2799, compiled 2799, linked yes, booted yes,
menu no, playable no. Overlay code: 0 lifted.

Open: overlays (blocker), unidentified GX library, Linux build not tried for this game.

## 2026-12-02 (late)
- Mario wedge fixed: GX skips vertices whose position index is all ones (0xFF/0xFFFF); the bridge now drops
  them (MGTT_GX_NOSKIP=1 for A/B). Fix off: wedges in ~10/46 shots; fix on: none in 3 runs (138 shots).
- Widescreen: gameplay renders Hor+ at the window aspect with the HUD 4:3 centered (window captures at
  960x540); menus keep the stretched 4:3 frame (stretch_menus).

## 2026-12-02 (speed)
- Read-only analysis workflow (4 hotspot areas, each proposal adversarially reviewed) -> implemented the
  sound ones, each A/B'd over 3 runs on hole 1:
  - GX FIFO: vertex layouts cached per VAT, parse mutex removed (single guest runner), /Ob2 for the runtime:
    guest 15.2 -> 14.85 ms/frame.
  - Pipelined frame handoff (one frame in flight; double-buffered arena/retired buffers, per-version texture
    snapshots): handoff wait 2-4 ms -> ~0; 59.1-59.5 fps over frames 1800-6000 (lockstep 53.5-59.4).
  - Paired singles: float GQR psq inline in generated code, quantized path in the module: main guest thread
    64.4% -> 59.4% of a core.
- Hole 1 completed and hole 2 played in a long scripted run (window captures). Linux (WSL lavapipe)
  reaches gameplay with all of the above.
- Measuring: guest ms (MGTT_PERF) includes pacing waits; compare per-thread CPU time instead once the game
  runs at the display rate.

## 2026-12-02 (full-play testing)
- Isolated parallel test instances: own working dir (build/shots) + own APPDATA (Aurora now takes the app's
  user folder, so the memory card follows). MGTT_POKE writes the Action Replay unlock flags every retrace
  (8022A3CE=FFFF/16 tours, 8022A3CC=FFFF/16 players): full roster and all tours/modes reachable.
- Star Tournament hole 1 on all six courses (Lakitu, Cheep Cheep, Sands, Blooper, Peach's, Bowser): plays;
  course modules DLU (Sands, reloaded per hole), BKJ (Peach's) load and run. Sands holes 1-2 completed.
- Fixed: Blooper Bay used GX texture preloading (TMEM); the bridge read stale RAM (noise HUD, blue block on
  the meter, striped greens). TMEM is modelled now (mips alternate banks).
- Scripted input: long putts need A every <=40 frames (with 80 the meter runs out and cancels: looked like
  a freeze). Menus ignore input during their opening animation.
- All ten 1P play modes run (Star Tournament, Character Match, Stroke Play, Doubles, Ring Attack, Club Slots,
  Coin Attack, Speed Golf, Near-Pin, Side Games), plus Options/Records and Congo Canopy (7th course).
  Ring Attack and Coin Attack crashed on two C/L/V functions reached only through inline descriptors:
  the analyzer seeds those now.
- Full 18-hole round (Lakitu, tournament, 40 min / 133,800 frames, A every 40 frames): all holes, leaderboard,
  and on into the next round; no crash. Lessons (module CQB) run with the tutorial overlay. 3-player Stroke Play
  runs (ports scripted with "@2").
- Linux packaged release: tools/verify_linux.ps1 PASS under WSLg/lavapipe (first-start Zig compile 142 s).
- Speed (2026-12-03): one-pass Bridge::draw (7.7% -> 3.4%), FIFO gather memcpy + per-block breakpoint check
  + byte queue (wgpWrite 4.4% -> 3.2%); main thread idle 56% -> ~61% of gameplay time.
- Saves across sessions: the 18-hole run autosaved at the end of the tournament (GCI rewritten); a new session
  with that card shows the new Star Tournament records category in Options > Records (the run had the unlock
  poke on, so this checks save/load of progress, not the unlock conditions themselves).
- Windows packaged release re-verified 2026-12-03 (40 MB package, empty user folder, MGTT_AUTO_BUILD): first-start
  compile 380 s, module with the descriptor-seeded C/L/V functions (2686), fresh save created, gameplay.

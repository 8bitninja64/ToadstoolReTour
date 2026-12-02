# Progress

## 2026-12-02 — session 1 (continued): gameplay
Stage reached: **playable** (a full hole on the first course with scripted input; not yet full-play tested).
Milestones (each verified by screenshots/logs, commits c94840c..da97d92):
1. Overlay modules recompiled (22 code modules + leaf interpreter for 657 data modules), registered at load.
2. Intro movies (THP): locked-cache DMA, global HID2, CP FIFO breakpoint stall (video manager pacing).
3. Title screen, save creation, main menu, character select: ARAM DMA direction fix, card IDs from the disc,
   host-side sync CARD wrappers, non-zero card serial (the game refused serial 0 as a failed card).
4. Gameplay module C/L/V: a full hole (tee shot to putt). Aurora patches 0002-0004, cull-all draws dropped.
Open: dark-blue wedge artifacts in gameplay; ~35 fps average over a 205 s run (load time included);
save reload after the serial fix not yet re-verified; first-start compile does not yet extract overlay files.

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

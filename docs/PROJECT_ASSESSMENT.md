# Project Assessment — Mario Golf: Toadstool Tour (GFTE01)

Assessed 2026-12-02. Facts marked (verified) were checked against the disc/DOL/runs in this repo.

## Identity
- Game: Mario Golf: Toadstool Tour (Camelot / Nintendo, 2003).
- Console: Nintendo GameCube (Gekko PPC 750CL, GX, DSP, ARAM).
- Region/revision: USA, game ID GFTE01, revision 0, NTSC-U (verified: DolphinTool header).
- Original input: `Mario Golf - Toadstool Tour (USA).rvz` (user-supplied, gitignored).
- SHA-256: disc RVZ 145ccebb036d4b97221373aa2e33047e896897d859193e3c9826a06a1c63e75c; main.dol
  291ebf7ec621e46e9abe210690f79e392c23732b6393f045f1ebfda9ac2dba43 (verified).
- Executable: DOL, big-endian PPC, built with GCC/ProDG-style toolchain (inferred: relative GCC switch tables,
  data packed into the text section, `lis/addi` absolute addressing), Nintendo SDK + MusyX libraries
  (CodeWarrior-built, matched by signature). See CLAUDE.md for the memory map.
- Overlays: compressed, relocatable C++ scene modules loaded at run time (verified: a crash calls into heap code
  at 0x804725A8 that is not present uncompressed on the disc). Format under investigation.
- Assets: disc filesystem A–D/A–Z single-letter files, read in place from the user's disc through nod.
- Provenance: user's own disc. The repo holds only tooling/runtime (MIT, forked from the author's Blitz2003 port).

## Existing project
- New repository (local Git, branch main, no remote). Forked from Blitz2003 runtime/recompiler at commit 834730e.
- Generated code: build/recomp_gen (2,799 functions, regenerated each build; never committed).
- Framework: in-house PPC static recompiler (Python) + C++ runtime + Aurora (encounter/aurora 8e356df) on Dawn.
- Build: tools/build.ps1 (VS 2022 Build Tools, clang-cl, Ninja) — passes (verified).
- Reference emulator: Dolphin (_Tools/Dolphin-x64) available; no reference capture yet.
- Known working: boot through SDK init, MusyX DSP handshake, memory card probe, threads, first GX frames.
- Known failure: run-time loaded overlay code is not recompiled (bad indirect call into heap).

## Method decision
| Route | Evidence | Missing | Risks | Decision |
|---|---|---|---|---|
| Static recompilation | Blitz2003 pipeline plays a GC game end to end; this DOL lifts, builds and boots | Overlay support; GCC-specific analysis | Overlays relocated at run time | **Chosen** |
| Matching decompilation | No decomp exists; GCC/ProDG build (no CodeWarrior matching toolchain) | Everything | Years of work | Rejected |
| Functional reimplementation | — | — | — | Rejected |
| Existing native port | None found (web survey 2026-12-02) | — | — | N/A |
| Emulation | Dolphin runs it well | — | Not a native port | Reference oracle only |

## Universal tooling evaluation (web survey 2026-12-02)
| Tool / repo | Fit | Adopt/reject |
|---|---|---|
| Own Blitz2003 pipeline (MIT) | Proven on a GC game; Aurora runtime | **Adopted** (forked) |
| DolRecomp (ExpansionPak, GPL-3.0) | GC CPU recompiler most 2026 recomps use; per-REL builds | Reject as dependency (GPL); ideas: per-module compilation, SMC flagging |
| GekkoAOT (GPL-3.0+) | 24/44 games reach gameplay; structural SDK resolver, idle-loop parking, AX/JAudio HLE | Ideas only |
| Producdevity/gc-recomp (GPL-3.0) | fibers per thread, jump tables from data words, DSP ucode hash ID | Ideas only |
| GXRuntime/StrikersRecomp (GPL-3.0) | lockstep check vs Dolphin interpreter | Idea: build our own lockstep oracle |
| Aurora (MIT) | GX on WebGPU/Dawn | **Adopted** (submodule) |
| Dusklight (CC0) | main upstream for Aurora fixes | Watch for Aurora fixes |
| decomp-toolkit / objdiff | CodeWarrior-centric matching tools | Rejected for now (GCC build, not matching) |
| Ghidra-GameCube-Loader + GhidraMCP | DOL/REL loading, interactive RE | Available; use for overlay RE if needed |
| Game Decomp Compendium | prior-art search | Used: no Toadstool Tour project exists |
| Dolphin GFTE01.ini | RAM map, widescreen hook addresses | Reference data (addresses only) |

## Reference traces and acceptance criteria
- To build: Dolphin reference captures (title, menu, first hole) + a deterministic MGTT_INPUT script.
- Milestones: boot → title → main menu → round on a course → save → full tournament.

## Next actionable task
- Reverse-engineer the overlay module format (loader 8000CE08, decompressor, relocations), then add
  per-module recompilation with base-relative relocations (or an interpreter fallback) so overlay code runs.

# Blockers

## B1 — run-time code overlays (RESOLVED 2026-12-02, see docs/OVERLAYS.md and recomp.py)
- Symptom: `FATAL indirect call to unknown address 804725A8 (lr=8000CF74)` — 8000CF30 calls module_base+8
  of a module loaded into heap memory.
- Evidence: MEM1 dump (MGTT_TRAP_DUMP) shows ~15 KB of code at 0x804725A0 with a small header; the bytes are
  not in any disc file uncompressed. DOL branches to 0x80400008/C/10; Dolphin widescreen codes hook
  0x804017F0/0x80401464/0x8043E2BC → gameplay code is overlay code.
- Next: RE the loader (8000CE08), decompressor and relocation format; then recompile modules
  base-relative (or add an interpreter fallback).
- Runs are nondeterministic: some runs stall on an early screen instead (3 display copies in 25 s).

## B2 — GX library unidentified (open)
- Only 2 of ~150 GX functions matched signatures (GCC game, GX linked from a different SDK build?).
  Not blocking yet (the FIFO-level bridge does not need GX names), but hooks such as widescreen will.

## B3 — Aurora texture size warning (open, low)
- Once per run, at the first gameplay frames: `new_static_texture_2d[GX Static Texture]: texture used 5592404
  bytes, but given <huge, different every run> bytes` (5592404 = 1024x1024 RGBA8 with mips). The size looks
  like a pointer, so some path passes a bad ArrayRef length; the upload itself uses the computed size.
  Not yet traced (gx/texture.cpp line ~645 path).

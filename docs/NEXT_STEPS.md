# Next steps

1. Mario wedge artifact: a stretched dark-blue triangle on Mario during some swings (deterministic geometry;
   being root-caused). Reproduce: Start/A script, frames ~3700 (see docs/PROGRESS.md).
2. Speed: gameplay 53-60 fps (guest ~15 ms + handoff ~3 ms). Game logic is per frame (8001xxx frame end),
   so <60 fps is slow motion. Remaining costs: GX FIFO writes (lock + parse per write), Bridge::draw,
   paired-single helpers. Ideas: buffer FIFO writes until a sync point; pipeline the renderer handoff.
3. Full-play testing: other courses, modes (character match, ring shot, multiplayer), save/load across
   sessions, rumble, GBA link (not supported).
4. Linux: package_linux.sh + first-start compile test (tools/verify_linux.ps1) with the overlay files;
   Steam Deck hardware test.
5. Widescreen (post-G5): Dolphin's GFTE01 widescreen code patches projection at 0x8026C7F8 and hooks in
   C/L/V (0x8043E2BC, 0x804017F0, 0x80401464) - implement as a runtime hook; hle_widescreen.cpp is a stub.
6. Controls: map the default pad layout for PC controllers / keyboard (inherited from Blitz2003).

# Next steps

1. Speed: gameplay now holds the display rate (59-60 fps, pipelined handoff). Main guest thread ~59% of a
   core on the dev laptop (i7-10750H); slower CPUs (Steam Deck) need more headroom. Remaining ideas (see the
   2026-12-02 analysis in docs/PROGRESS.md): fused Bridge::draw pass over indexed attributes, xxHash AVX2
   dispatch in Aurora, cheaper wgpWrite gather copies.
2. Full-play testing: all 1P modes and 7 courses reached their first holes (2026-12-02). Multiplayer runs
   (3-player Stroke Play; MGTT_INPUT "@2" for other ports). Lessons and a full 18-hole round pass. Left: unlock/save progression
   across sessions,
   rumble; GBA link is not supported.
3. Linux: packaged release + first-start compile verified under WSLg (lavapipe). Left: Steam Deck hardware
   test, a real-GPU Linux run, tools/verify_distros.ps1 across distributions.
4. Widescreen: gameplay is Hor+ 16:9 (bridge projection patch while the C/L/V module is loaded; HUD 4:3).
   Watch for objects culled at the screen edges (the game culls against its own view; Dolphin's code
   patches a camera aspect at 0x8026C7F8 and C/L/V sites 0x8043E2BC, 0x804017F0, 0x80401464).
5. Controls: map the default pad layout for PC controllers / keyboard (inherited from Blitz2003).

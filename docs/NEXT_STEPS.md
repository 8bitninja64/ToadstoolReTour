# Next steps

1. Speed: 59-60 fps (pipelined handoff). On the dev laptop (i7-10750H) the main guest thread idles ~61% of
   gameplay time (profile, hole 1, 2026-12-03), so roughly 2.5x headroom; Steam Deck untested. Left in the
   profile: Bridge::draw 3.8%, wgpWrite 3.2%, MusyX salBuildCommandList 1.8% (guest), XXH3 1.6% (texture
   versions / snapshot checks; Aurora's xxHash could use the AVX2 dispatcher).
2. Full-play testing: all 1P modes and 7 courses reached their first holes (2026-12-02). Multiplayer runs
   (3-player Stroke Play; MGTT_INPUT "@2" for other ports). Lessons and a full 18-hole round pass. Saves reload across sessions. Left: earning unlocks
   without the poke (long play),
   rumble; GBA link is not supported.
3. Linux: packaged release + first-start compile verified under WSLg (lavapipe). Left: Steam Deck hardware
   test, a real-GPU Linux run, tools/verify_distros.ps1 across distributions.
4. Widescreen: gameplay is Hor+ 16:9 (bridge projection patch while the C/L/V module is loaded; HUD 4:3).
   Watch for objects culled at the screen edges (the game culls against its own view; Dolphin's code
   patches a camera aspect at 0x8026C7F8 and C/L/V sites 0x8043E2BC, 0x804017F0, 0x80401464).
5. Controls: map the default pad layout for PC controllers / keyboard (inherited from Blitz2003).
6. Modern features: F1 menu Game tab (skip intro, fast-forward, unlock all) done 2026-12-03. Next from
   docs/MODERN_FEATURES.md: HUD at the screen edges in widescreen, edge-culling fix, Discord presence,
   controller glyphs; online play needs a deterministic scheduler first.

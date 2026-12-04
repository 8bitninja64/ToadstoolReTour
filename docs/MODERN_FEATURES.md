# Modern features: done, next, and later (2026-12-03)

Rules for every feature (from the recomp-master graphics module and the project's own rules):
- The original behaviour must stay selectable, and no feature may change gameplay results, physics or timing
  unless the player asks (fast-forward and unlocks are explicit player choices).
- Feature code lives in the runtime/app (bridge, overlay, `src/runtime/game_options.cpp`), never in
  generated code.
- Test each feature with the windowed harness (`tools/dev/scripted_run.ps1`, `tools/dev/window_keys.ps1`)
  over 3 runs.

## Done

| Feature | Where | Evidence |
|---|---|---|
| Hor+ widescreen at any window aspect, 4:3 or stretched HUD, menus stretched | gx_bridge / hle_widescreen | full-play runs, all courses |
| Internal resolution up to 6x, MSAA 2-8x, anisotropic filtering 16x | Aurora config, F1 > Display | runs at 960p-2160p |
| Supersampling Window x2/x3/x4 (follows the window), 3840p/4320p presets, render target clamped to the GPU's maxTextureDimension2D | main_window effectiveScale, Aurora patch 0007 | x2 = 1920x1080 for a 960x540 window; AURORA_MAX_TEXTURE_DIM=2048 with 9x gives 2048x1152 |
| Scaling filter: auto (area to downscale, bicubic to upscale, plain copy at 1:1), bilinear, area, bicubic | main_window updateResampler, Aurora patch 0008 | same held frame: 6x area vs bilinear Laplacian 18.0 -> 11.4 (no aliased speckle); 360p bicubic 5.9 -> 7.7 |
| Post-processing before ImGui: FXAA, CAS-style sharpening, brightness/contrast/gamma/saturation, colour-blind correction (protan/deutan/tritan) | Aurora patch 0008, F1 > Display > Post-processing | menu pixels identical in every A/B; CAS 14.4 -> 26.2, FXAA 15.9 -> 10.2 (msaa 1); defaults = the original copy pipeline; 60 fps with all on + x2; WGSL also runs on Dawn's Vulkan backend |
| F12 screenshot (render resolution, post applied, no menu) to <user data>/Screenshots | Aurora patch 0009, screenshot.cpp | held frame: identical to the presented image outside the menu; 960x540 .. 5120x2880 saved |
| F1 > Display sub-headers (Widescreen / Image quality / Post-processing / Frame rate / Screenshots), restart-only items marked "(next start)" | overlay.cpp | window captures with MGTT_MENU_SCROLL |
| Dolphin-format texture packs (anywhere under Textures: GFTE01, GFT or an unzipped resource pack), texture dumping | Aurora, F1 > Display | loader on by default; NickPancakes 4x UI pack tested (README) |
| F1 settings menu (also Esc, Z+Start, gamepad Back), pauses the game, gamepad-driven | overlay.cpp | window_keys run `keys2` |
| Keyboard rebinding, any SDL gamepad, GameCube adapters | Aurora PAD, F1 > Controls | |
| Rumble (game's PADControlMotor to SDL) | pad_input / main_window | wired, not yet felt on hardware |
| Skip intro: Start pressed in the opening movie (logos still play, ~6 s) | game_options.cpp | 3/3 runs reach the title at ~10 s instead of ~14 s, no stray press |
| Fast-forward: hold Tab / right stick click, 2-8x, hold or toggle, ">> 3x" indicator | hw.cpp retrace warp, main_window | 600 frames in 3.3 s at 3x |
| Unlock all tours, modes and characters (F1 > Cheats) | game_options.cpp (0x8022A3CE / 0x8022A3CC) | write seen at retrace 4; same values played through all modes |
| Cheats (F1 > Cheats tab, off by default): perfect impact on Auto shots (game debug switch 41), infinite power shots, no wind, hold Z to sink the ball, every hole in one stroke, ball always on the fairway, infinite mulligans, 999 coins | game_options.cpp cheats(); research in docs/CHEATS_RE.md | Auto: impact offset stayed 0 and the perfect-impact timer fired on 10 of 10 swings (0 of 17 without); power shot 6 -> 5 put back to 6 |
| In-app updater (GitHub releases of 8bitninja64/Toadstool_ReTour) | update_check.cpp | needs a first release |
| Bridge projection refactor: one scale rule (projScale) and emitter (putProj), XF viewport latch with an offscreen flag | gx_bridge.cpp | in-process old-vs-new check: ~18.6M XF writes per run, 0 byte mismatches (hud centered/stretched, stretch_menus off) |
| Shadows correct with the centered HUD: render-to-texture passes (viewport < 600 px) keep the game's projection | gx_bridge.cpp projScale (MGTT_WS_FIXES=0 = old) | window captures: club-shaft shadow continuous in 3 centered runs, as with hud=stretched and widescreen=off |
| Widescreen edge culling ("Widen the game's view", wide_camera, default on): the main camera's aspect (0x8026C7F8) is written wide each retrace in a match, so the game's own cull, cull data and world-to-screen use the wide view; the bridge does not narrow that projection again (p11/p00 test). For the 4:3-centered HUD a post-hook on the world-to-screen function 0x8001EBAC gives its x back in 4:3 space (hooks.txt change: the game module is recompiled once) | game_options.cpp wideCamera, gx_bridge projScale, hle_widescreen WideScreenPoint (MGTT_WIDE_CAMERA=0, MGTT_WIDE_POINT=0) | in-process check: wide p00 = old bridge p00 within 9e-8 over ~180k projections, no other in-match perspective; same tee frame ON/OFF identical except wind/animation; cull p00 1.98211 -> 1.48664 (x0.75); about 78 more draws per frame at the tee; aim-rotation captures: tee markers and flowers in the outer 1/8 strips ON, missing OFF; camera-cut retraces equal ON/OFF (1688/1690, 1777/1779, 1836, 2039/2040); front end keeps 1.218; PIN label x with the hook = OFF exactly (raw x 273.94 -> 258.59, label 277.5 px both); 60 fps, 0-1 frame over 20 ms |
| Texture filtering through a bridge TEX_MODE0 rewrite (mipmapped textures only; HUD, fonts and EFB copies have no mips and are never touched): "Anisotropic filtering on all 3D textures" (force_anisotropy, default on: max_aniso -> GX_ANISO_4, which Aurora maps to the anisotropy level) and "Texture mip bias" (lod_bias -1.5..1.0, default 0 = original, live) | gx_bridge.cpp tuneTexMode0, F1 > Display > Image quality (MGTT_TEXF_AB=<n> alternates on/off every n frames) | the game asks ANISO_4 itself on its in-match ground (1001D5/D4), ANISO_1 on 0001D0/D1/D5/D6; Aurora's sampler log confirmed those now get 16x. No measurable change from forcing aniso at the hole-1 tee or fly-by (per-frame in-process A/B, and even aniso removed from every texture left the ground pixels unchanged), so the gain is small. Mip bias -1 (per-frame A/B at the static tee): EFB Laplacian 38.2 -> 46.8 (distance band), window captures 31.5 -> 40.5 (distance) with the HUD box unchanged (42.9 / 42.5); diff map shows ground, trees, hills only (HUD and Mario untouched). 60 fps at the tee with defaults, force off and bias -1 (600 frames / 10.0 s) |
| HUD at the screen edges (hud = edges, "At the screen edges"): the left and right HUD panels move to the corners of the wide screen; centre items, labels on world points, full-screen draws and menus stay. HUD size (hud_scale 50-100 %, centered and edge HUDs) shrinks the panels toward their corners | gx_bridge.cpp commitHud (records every in-match 2D draw, groups the boxes at frame end, inserts projection blocks around moved runs), F1 > Display > Widescreen (MGTT_HUD_LOG) | thresholds tuned on MGTT_HUD_LOG dumps of hole 1 (tee, swing, flight, green, putting, messages, hole 2). 960x540 window captures: Hole/Par, club, wind/score and lie panels touch the window edges, no split text, PIN panel, power meter (with its golfer icon and cursor) and aim labels stay centred, hole intro and pause menu unchanged; EFB run through the hole-out, leaderboard and hole 2 without artefacts. hud=centered at 100 % records nothing (stream unchanged; with MGTT_HUD_LOG on, 0 inserts in every logged frame). 60 fps at the tee (600 presented frames per 10.0 s, edges as centered) |
| Hide the HUD (photo mode): F9 or F1 > Display, hide_hud | main_window (key event), gx_bridge commitHud | window captures: F9 hides every HUD element incl. aim labels, F9 again restores it, the notice shows; the pause menu stays visible with the HUD hidden; the setting is saved |
| Controller button prompts in the F1 footer and Controls tab (Xbox colours and letters, PlayStation drawn shapes, Nintendo positional letters, GameCube A/B/Z+Start, keyboard key caps); Automatic follows the device used last, button_glyphs / F1 > Controls > Button prompts overrides it. Labels come from Aurora's live mapping, so on an Xbox pad "back" is the X button (GC B = WEST) | pad_glyphs.cpp, overlay.cpp footerHints / drawControls; test hook MGTT_VPAD / MGTT_VPAD_PLAN (virtual SDL gamepad) | 960x540 window captures with virtual Xbox 360 / Xbox One / PS5 / Switch Pro pads (SDL types 2/6/7 detected): footer A select / X back / LT RT / View; Cross / Circle / L2 R2 / Share; B select / A back / ZL ZR / -; GameCube override Z + Start; keyboard Enter / Backspace / Q E / Esc. Auto switching pad -> keyboard (arrow key) -> pad (stick click) in one run; pressing the shown back button (WEST) left the active widget |
| Gamepad remapping for player 1 (A, B, X, Y, Z, Start): Change waits for a pad button, swaps it with the GC button that had it, saves Aurora's per-controller file; Reset gamepad to defaults. Back is never mapped; Esc or 5 s cancels | overlay.cpp pollPadCapture (Aurora PADGetNativeButtonPressed / PADSetButtonMapping / PADSerializeMappings) | virtual Xbox 360 pad driven through the menu: A remapped to NORTH, Y swapped to SOUTH, table and footer ("Y select") updated, the .controller file written, and the next NORTH press then acted as A |
| Discord Rich Presence (opt-in, default off, no application id shipped): "In the menus" / "On the course" with an elapsed timer, through our own local-IPC client (named pipe / AF_UNIX socket, nothing over the network) | discord_presence.cpp, F1 > Game > Discord (discord_presence, discord_client_id); MGTT_DISCORD_IPC=<path>, tools/dev/fake_discord_ipc.py | tested only against the fake server: 3/3 hole-1 runs: handshake v1 + id, "In the menus" within 0.1 s, "On the course" ~2 s after "match on", every ping answered with a matching pong, 2 activity sends per run; --drop-after 3: reconnect after 5.3 s and the current activity re-sent; --reject: status "Discord refused the application ID", no retry within 40 s; setting off: no connection at all; match pacing the same on and off (only the existing cold-cache hitches) |
| Field of view in a match (fov, 80-130 %, default 100 = original; F1 > Display > Widescreen): a `?0x800179F0` pre-hook (CameraApply, hooks.txt: players recompile) writes the main camera's fovY (0x8026C7EC) as 2*atan(f*tan(fovY/2)) just before the projection is built, so the cull data, world-to-screen points and screen-projected texgens follow it (no pop-in at the edges, labels stay on their targets). The game's own value is tracked (it writes fovY at every cut and every frame in some phases) and given back at 100 % or outside a match | hle_widescreen.cpp CameraFov | MGTT_FOV_LOG over a hole at 130 %: bases are only the game's own 35/39.9/45/50/60 degrees (no compounding), each scaled (45 -> 56.6); cull p00 (0x8026C8D4) follows (1.486 -> 1.143 = 1/tan(28.3 deg)/1.624). EFB shots at the same pin (376y): 80 % zooms in, 130 % shows more, the aim label "216y" stays on the aim marker. 60 fps holds (600 frames / 10.0 s at the tee with fov 130 + hq_effects) |
| Ultrawide menus (menu_max_aspect, default 16:9; F1 > Display > Menu stretch limit: 16:9 / 21:9 / none): stretched front-end menus stop at that aspect; the 2D is pillarboxed (margins cleared black) while 3D menu backgrounds simply show more to the sides | gx_bridge projScale/menuKx | 1260x540 window captures: title and movie pillarboxed at 16:9, main menu and character select 2D centred at 16:9 with the 3D field filling the width (before: everything stretched 1.31x and cut at the sides); in a match the 4:3 HUD stays centred, Hor+ 3D fills 21:9 and labels line up. No change at 16:9 or narrower |
| Full-resolution screen effects (hq_effects, default off = original): the game's per-frame 640x480 -> 320x240 box-filtered capture (read through projective texgens, e.g. the glass-shatter camera change) is resolved at full internal resolution | gx_bridge bp 0x52 (MGTT_HQ_EFFECTS=0/1) | MGTT_GX_COPYLOG marks 617 captures "(full res)"; EFB shots of the shatter show crisper text and grass on the shards, placement and geometry unchanged; no errors. Default off because not every reader of the capture was inspected |
| Frame interpolation, experimental (frame_interpolation off / auto / 2 / 3 / 4, default off; interp_objects, default on; F1 > Display > Frame rate): in a match each game frame is presented K times; the sub-frames before the real one move the 3D from frame N-1's pose toward N's. The bridge records every direct position-matrix load and projection block with its stream offset (shifted past commitHud's HUD inserts) and which loads perspective draws use; gx_interp::prepare pairs loads with the previous frame's by draw key, finds the camera delta the static scene agrees on (consensus), rejects cuts (projection change > 15 %, rotation > 25 deg, jump > 0.35 x median depth) and pairs moving objects with their own previous pose; apply/restore patch the stream in place, a restore tail puts back the XF state. 2D (orthographic) draws are never touched, so the HUD shows frame N in every sub-frame. Arenas/retired buffers are triple-buffered so frame N can be shown again after the guest was released. Sub-frames go out on sub-ticks (vsync off); auto = display Hz / 60 (240 Hz -> 4); a guard lowers K for 15 s when K presents do not fit in a game frame | gx_interp.{h,cpp}, gx_bridge (recordMtx/recordProj/noteDraw/finishInterp, 3 slots), main_window K loop; env MGTT_INTERP, MGTT_INTERP_OBJECTS, MGTT_INTERP_STATS(=2 per frame), MGTT_INTERP_CHECK, MGTT_INTERP_VERIFY, MGTT_INTERP_FORCE_ALPHA, MGTT_INTERP_GUARD=0, MGTT_SHOT_SUB | snapshot immutability: verified in code (a changed vertex-array/texture snapshot gets a new buffer, the old one is retired) and at run time (MGTT_INTERP_VERIFY hashed every buffer frame N references before and after its sub-frames: 0 of 516k changed). Offsets: MGTT_INTERP_CHECK 0 errors in every run, including hud=edges with 34-42 HUD inserts per frame. alpha=1 gate: sub-frames bit-identical to the real frame (K=3 at the tee: 7/7; hud=edges at the tee: 7/7). alpha=0 gate during aim rotation: sub-frame vs frame N-1 mean diff 0.9-1.7 vs 11.3-12.0 between N-1 and N (sky, hills, course match; residue = wind-animated leaves, N's HUD and labels). Swing/flight EFB sequences look coherent. 960x540 window captures at 2x and auto (240 Hz -> 4x): no artefacts; pacing 60 frames/s with 120 presents/s (longest present gap ~9 ms) and 240 presents/s (~5 ms); prepare 0.15-0.4 ms per frame. Off: no records, K=1, the old single present (60 frames/s, longest gap ~17.5 ms) |

## Integration check (2026-12-03, after all of the above)

- Review of every commit since ff38447 (bridge byte stream, threads, settings parse/write, defaults, guest writes,
  Linux portability). One real bug fixed: an F12 request whose readback never arrived blocked every later F12
  (now times out after 5 s). No offset, threading or settings round-trip errors found; every guest RAM write
  (camera aspect, fovY, world-to-screen x) is given back when its feature is off and touches rendering only.
- Defaults, 3 scripted hole-1 runs: no crash, 600 frames per 10.0 s in the match, every match second 60 frames/s
  with 0 gaps over 20 ms; EFB shots of menus, hole intro and tee look as before.
- All together (window_keys, ~170 s, 960x540): hud=edges + hud_scale 85, fov 115, lod_bias -0.5, FXAA, sharpen 50,
  saturation 110, Window x2 supersampling with area scaling, hq_effects, frame_interpolation 2: 60 frames/s with
  120 presents/s once the pipeline cache was warm, F12 saved 1920x1080, F1 menu, Tab fast-forward, no errors.
  F9 toggled reliably in a dedicated run (3 taps -> hidden / shown / hidden, notice each time); in the long run one
  of two taps during a cold-cache stall at character select did not register (cause not found; hide_hud is
  remembered, so the next F9 fixes it).
- Skip intro (Start pressed in the opening movie from 3.9 s; the title screen showed at the 16 s capture) and the F1
  menu over the title screen work.
- Linux: the runtime builds in WSL (gcc 15, no errors); not run on Linux in this pass.
- Known, pre-existing: the guest OSPanic "DEMOInit2.c:1233 queue_top: queue empty" (src/runtime/hw.h, gx_fifo.cpp)
  still hits now and then (4 times in about 45 test runs across the feature steps, mostly at boot with cold
  shader caches, once while another test was building in parallel). Not caused by these features (the default GPU path and handoff are unchanged), not fixed.

## Deferred (with reasons)

- **Strokes / hole / course in the Discord status**: the stroke byte (0x806CB34A, guard 0x806CB349 = 0xFF) needs the
  3-run check in several modes (Doubles, Ring Attack) first; then it is a one-line text change in discord::update.
- **hq_effects as the default**: only the glass-shatter reader of the 320x240 capture was checked (7 readers).
- **Copy remap/crop for wide_camera=off and caller-specific 0x8001EBAC handling** (sun/flare sampling): no visible
  defect was found that they would fix; the centered HUD gives every caller 4:3-space x, as before.
- **Visible gain from forcing anisotropy**: none measurable on hole 1 (the course ground is already ANISO_4 by the
  game itself); kept on by default because it costs nothing. The visible sharpening is the mip bias (default 0).
- **hud_edge_max_aspect** (cap the edge HUD on 21:9/32:9): not implemented; at 21:9 the panels go to the far corners.
- **Frame interpolation of world-anchored 2D, CPU-written geometry (leaves, ball trail), shadows**: they stay at frame
  N in sub-frames (see Later). Only one real camera cut was seen on hole 1.
- **Live MSAA / anisotropy level changes, quality presets, persistent pipeline cache, fullscreen modes and
  monitor choice, retro filters, movie upscaling, HDR**: not started (critic's missing-feature list).
- **Not tested anywhere yet**: other courses, replays, multiplayer split HUDs, physical pads and GameCube adapters,
  a real Discord app, real 120/144 Hz VRR viewing, a Linux run of the new features, Steam Deck.

## Next (small, high value)

1. **Discord status details** (strokes, hole, course) after the RAM check above.
2. **Quick restart hole / mulligan** as an F1 action in Practice and Stroke Play only (score rules stay intact
   in Tournaments). Needs the game's own "retry" path, found with Ghidra.
3. **Wider test pass** of the new display options on other courses, replays and 21:9 (HUD edges, wide camera,
   FOV, hq_effects readers), then decide hq_effects' default.
4. **Persistent pipeline cache / warm-up**: cold-cache stalls of 3-6 s at the first hole are the largest
   remaining hitch (seen with every option set, on and off).

## Later (large or risky)

- **Online play.** The game is turn-based golf, so it suits a turn-authority model like Dolphin's "golf mode" and
  Project Rio's Auto Golf Mode: only the player taking the shot has zero latency. It needs deterministic
  replay of inputs across two recompiled instances (the scheduler is not deterministic yet: runs vary). Start by
  making a single run deterministic (fixed retrace/thread order with MGTT_INPUT) before any networking.
- **Frame interpolation, beyond experimental** (the experimental version is done, see above). Known limits:
  2D labels placed on world points (aim markers, PIN label) stay at frame N's screen position in sub-frames, so
  they lead the 3D by part of a frame while the camera turns; geometry the CPU writes each frame (wind-animated
  leaves, the ball trail, particles) and shadows/lighting stay at frame N; camera cuts are found by heuristics
  (only the hole-intro -> tee cut was seen on hole 1). Next: shift world-anchored 2D groups by their world point's
  screen delta (commitHud already knows them), interpolate vertex arrays the CPU rewrites (same address, same size),
  test replays, other courses and a real 120/144 Hz VRR display.
- **Save states.** Snapshotting guest RAM, ARAM, scheduler and the host-side GX/audio state; possible but large.
- **Shadow/effect resolution** upgrades: look at how the game renders its shadows (EFB copies) once a texture
  pack/graphics pass is planned.
- **Extra content** (for example the community mod's Shy Guy golfer) is out of scope: it changes game data.

## Next evaluation

See docs/GRAPHICS_ENHANCEMENTS.md (2026-12-04): ranked list of remaining image-quality techniques; next is
foliage anti-aliasing (done 2026-12-04: foliage_aa, Aurora patch 0014).

## Sources

- Dolphin wiki, Mario Golf: Toadstool Tour (16:9 Gecko code and its clipping note): https://wiki.dolphin-emu.org/forum/Mario%20Golf:%20Toadstool%20Tour/embed
- dew0001/toadstool-tour-mod (widescreen with HUD at the edges, everything unlocked): https://github.com/dew0001/toadstool-tour-mod
- Dolphin netplay golf mode: https://dolphin-emu.org/blog/2019/04/06/netplay-server-browser/
- Project Rio (online Toadstool Tour, Auto Golf Mode): https://www.projectrio.online/version-history

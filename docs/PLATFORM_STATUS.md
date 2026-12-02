# Platform status (evidence-based)

| Target | Compile | Smoke | Gameplay | Last tested | Command/evidence | Blockers |
|---|---|---|---|---|---|---|
| Windows x86-64 | Pass | Pass | A full hole plays (scripted input), 53-60 fps gameplay, 60 fps menus | 2026-12-02 | tools/build.ps1; packaged release first start (tools/package.ps1, path with [ ] and non-ASCII) compiles and boots | Mario wedge artifact; full-play not tested |
| Linux x86-64 | Pass (WSL Ubuntu, clang) | Pass | Reaches gameplay (C/L/V loaded, save created) on lavapipe Vulkan; re-checked after the speed work | 2026-12-02 | tools/build_linux.sh; MGTT_BACKEND=vulkan MGTT_CPU_GPU=1 with the Start/A script (build/... logs) | Packaged release verified 2026-12-03 (tools/verify_linux.ps1 -LinuxEnv 'MGTT_BACKEND=vulkan MGTT_CPU_GPU=1'): first-start compile with the bundled Zig incl. the 22 overlay modules (142 s), save created, gameplay, PulseAudio audible 541/542 s; WSL GLES backend segfaults |
| SteamOS hardware | Not tested | Not tested | Not tested | — | — | — |

## Architecture and portability
- Shared core/codegen: Python recompiler + C++ runtime are platform-neutral (Blitz2003 ships both).
- Windows-only: WASAPI via SDL3 only; window app uses comdlg32/winhttp (Linux paths exist in Blitz2003).
- Linux: same CMake tree, module as .so, first-start compile with bundled Zig (inherited).
- Next Linux checkpoint: after the title screen on Windows.
- Proton success is not a native Linux result; WSL2 is not SteamOS hardware validation.

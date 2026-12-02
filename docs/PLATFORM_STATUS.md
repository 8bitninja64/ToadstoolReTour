# Platform status (evidence-based)

| Target | Compile | Smoke | Gameplay | Last tested | Command/evidence | Blockers |
|---|---|---|---|---|---|---|
| Windows x86-64 | Pass | Boots to first frames | No | 2026-12-02 | tools/build.ps1 -Target mgtt; run logs build/run*.err | Overlays (B1) |
| Linux x86-64 | Pass (WSL Ubuntu, clang) | Boots to the same point as Windows (Vulkan/lavapipe) | No | 2026-12-02 | `wsl -u root sh tools/build_linux.sh "" /root/mgtt-linux`; run with MGTT_BACKEND=vulkan MGTT_CPU_GPU=1: DSP boot, card A in ~/.local/share/Toadstool ReTour, 40 s without crash | Overlays (B1); WSL GLES backend segfaults after surface creation (WSL-only path, Blitz saw garbled GLES there too) |
| SteamOS hardware | Not tested | Not tested | Not tested | — | — | — |

## Architecture and portability
- Shared core/codegen: Python recompiler + C++ runtime are platform-neutral (Blitz2003 ships both).
- Windows-only: WASAPI via SDL3 only; window app uses comdlg32/winhttp (Linux paths exist in Blitz2003).
- Linux: same CMake tree, module as .so, first-start compile with bundled Zig (inherited).
- Next Linux checkpoint: after the title screen on Windows.
- Proton success is not a native Linux result; WSL2 is not SteamOS hardware validation.

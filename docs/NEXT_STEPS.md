# Next steps

1. Overlay format: loader 8000CE08 → file id mapping, decompressor, relocation table, fixed (0x80400000)
   vs heap modules; Python extractor that decompresses every module from the disc.
2. Overlay recompilation design: per-module translation units with relocated immediates resolved against a
   run-time module base (REL-style), registered in the function table when the game loads the module
   (hook the loader); interpreter fallback for anything unmatched. Ideas: DolRecomp per-REL builds,
   gc-recomp jump tables from data words.
3. Reach the title screen; take Dolphin reference captures of boot → title → main menu.
4. Identify the GX library (signature corpus from another GCC/ProDG SDK build or manual).
5. Linux: run tools/build_linux.sh under WSL once the Windows build reaches the title.
6. Later (after G5): widescreen via the projection code Dolphin's GFTE01 widescreen code patches.

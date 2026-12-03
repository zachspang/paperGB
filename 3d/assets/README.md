# 3D assets

Copied next to the executable (`$(OutDir)assets`) by a post-build step.

- `emu_screen.filamat`: the emulator screen material, compiled from `3d/materials/emu_screen.mat`
  by the build (a custom build step runs Filament's `matc`). Don't edit it directly.
- `gameboy.glb`: the Game Boy model, with node names that `Controls.cpp` and `GameboyModel.cpp` refer to.
- `studio_ibl.ktx`: environment lighting, generated from the CC0 HDRI
  [studio_small_09](https://polyhaven.com/a/studio_small_09) (2k `.hdr`) with Filament's cmgen:

  ```
  3d/filament/bin/cmgen.exe --format=ktx --size=256 --deploy=out studio_small_09_2k.hdr
  ```

  Then rename `out/out_ibl.ktx` to `studio_ibl.ktx`.

# Lesson 09 — Deferred Lighting, Hemisphere Ambient, & Procedural SkyDome

- **Branch**: `tutorial-09-lighting-skydome`
- **Previous**: [Lesson 08 — Deferred G-Buffer & Materials](08-deferred-gbuffer.md)
- **Next**: [Lesson 10 — Exponential Shadow Maps (ESM)](10-esm-shadows.md)

## Learning Objectives
1. Accumulate **ambient/IBL**, **directional sun**, and **multiple local point lights** into a linear HDR scene framebuffer (`RGBA16F`).
2. Add **hemisphere ambient** lighting (sky/ground color blend from `N.y`) with optional equirectangular HDR IBL (`ambient_ibl.frag`).
3. Render a **procedural twilight/space SkyDome** only where `gPosition.w == 0.0` (background pixels) using inverse camera matrices (`skydome.vert/.frag`).
4. Apply **single Reinhard tone-mapping + gamma correction** once during the final blit (`debug_quad.frag`).

## Lighting Pass Order
```text
1. G-Buffer Pass        -> Position, Normal+Depth, Diffuse, Specular+Roughness
2. Ambient / IBL Pass   -> Overwrites HDR scene buffer (no blending)
3. Direct Light Passes  -> Additive blending (GL_ONE, GL_ONE): Sun + N Point Lights
4. SkyDome Pass         -> Writes linear radiance where gPosition.w == 0.0
5. Final Blit Pass      -> Reinhard tone-map + gamma 2.2 to sRGB backbuffer
```

Notice why `skydome.frag` outputs **linear radiance** (not tone-mapped): applying Reinhard in both `skydome.frag` and `debug_quad.frag` would double-tonemap and wash out the sky!

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel --headless-smoke
```

## Exercises
1. Spawn 12 orbiting `PointLightComponent`s in `src/main.cpp` and compare FPS against G-Buffer view (`F6`).
2. Try replacing Reinhard tone-mapping in `debug_quad.frag` with ACES filmic tone-mapping.

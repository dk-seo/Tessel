# Lesson 11 — SSAO, Bilateral Blur, 2D Sprites, & Additive Particles

- **Branch**: `tutorial-11-ssao-particles`
- **Previous**: [Lesson 10 — Exponential Shadow Maps (ESM)](10-esm-shadows.md)
- **Next**: [Lesson 12 — Dear ImGui Editor Overlay](12-imgui-editor.md)

## Learning Objectives
1. Compute **Screen-Space Ambient Occlusion (SSAO)** directly from the G-Buffer (`Position` + `NormalDepth`) using 20 hash-rotated spiral taps (`ssao.frag`).
2. Denoise SSAO without bleeding across silhouettes using a **2-pass edge-preserving bilateral blur** (`bilateral_blur.frag`).
3. Render alpha-blended **2D sprite sheets** (`sprite2d.vert/.frag`) and camera-billboarded **additive radial-glow particles** (`particle.vert/.frag`).
4. Ensure clean OpenGL teardown by destroying all 11 shader programs in `DeferredRenderer::shutdown()` before destroying the GL context.

## Bilateral vs. Gaussian Blur
- **Gaussian blur** weights neighbors only by spatial distance → blurs shadows softly across smooth regions, but bleeds AO across depth edges.
- **Bilateral blur** multiplies three weights:
  `w = spatialWeight(distance) * depthWeight(Δdepth) * normalWeight(dot(N_center, N_sample))`
  so contact occlusion stays razor-sharp along walls and corners while flat surfaces become smooth!

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel --headless-smoke
```

## Exercises
1. Switch `DebugView` to `DebugView::SSAO` (mode 4) to inspect the blurred occlusion buffer directly.
2. Adjust `ao_range`, `ao_scale`, and `ao_contrast` and observe how contact shadows tighten beneath the sphere and cube.

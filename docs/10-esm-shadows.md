# Lesson 10 — Exponential Shadow Maps (ESM) & Separable Gaussian Blur

- **Branch**: `tutorial-10-esm-shadows`
- **Previous**: [Lesson 09 — Deferred Lighting & SkyDome](09-lighting-skydome.md)
- **Next**: [Lesson 11 — SSAO, Bilateral Blur, & Particles](11-ssao-particles.md)

## Learning Objectives
1. Render linear light-space depth into a **`GL_R32F` Exponential Shadow Map** (`esm_depth.vert/.frag`).
2. Soften shadow edges with a **2-pass separable Gaussian fragment blur** (`gaussian_blur.frag`), replacing compute shaders so macOS OpenGL 4.1 Core runs natively.
3. Prevent IEEE-754 float32 overflow by clamping `esm_exponent` to **`[5.0, 80.0]`** (`exp(88.7)` overflows `float`).
4. Inspect raw and blurred shadow maps using **`F7`** and **`F8`**.

## The ESM Math
Traditional shadow maps cannot be linearly blurred without artifacts. ESM stores `exp(c * d_occluder)` in the shadow map, and tests visibility via:

```text
shadow = clamp(exp(c * d_occluder) * exp(-c * d_receiver), 0.0, 1.0)
       = clamp(exp(c * (d_occluder - d_receiver)), 0.0, 1.0)
```

Because the occluder exponential factor separates linearly from the receiver, we can apply a standard **separable Gaussian blur** (`O(2 * radius)` taps per pixel instead of `O(radius²)`) for soft, artifact-free shadows!

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel --headless-smoke
```

## Exercises
1. Try raising `esm_exponent` to `120.0f` without the clamp and inspect what happens to the `F8` view.
2. Add a second directional light shadow cascade (CSM) for distant geometry.

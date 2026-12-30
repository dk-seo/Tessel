# Lesson 08 — Deferred Rendering: MRT G-Buffer & Materials

- **Branch**: `tutorial-08-deferred-gbuffer`
- **Previous**: [Lesson 07 — Window, OpenGL 4.1 Core, & Procedural Meshes](07-window-opengl-meshes.md)
- **Next**: [Lesson 09 — Deferred Lighting & Procedural SkyDome](09-lighting-skydome.md)

## Learning Objectives
1. Separate **geometry rasterization** from **lighting evaluation** using a **Multiple Render Target (MRT) G-Buffer**.
2. Create procedural textures (`checker`, `white`, `radial_glow`), meshes, and materials in `AssetManager::init_procedural()`.
3. Add generic reflected engine components (`TransformComponent`, `MeshRendererComponent`, `BoxColliderComponent`, `PointLightComponent`).
4. Inspect all 4 G-Buffer channels at once with the **`F6` 2×2 split debug view**.

## G-Buffer Layout

| Attachment | Format | Contents |
| :-: | :--- | :--- |
| `0` (`gPosition`) | `RGBA16F` | `worldPos.xyz`, `1.0` (coverage flag) |
| `1` (`gNormalDepth`) | `RGBA16F` | `normalize(worldNormal.xyz)`, `viewDepth` |
| `2` (`gDiffuse`) | `RGBA8` | `texture(uDiffuseMap, uv).rgb * uAlbedo`, `1.0` |
| `3` (`gSpecular`) | `RGBA16F` | `uSpecular.rgb`, `uRoughness` |

## Why Deferred Rendering?
In forward rendering, every fragment shades against every light (`O(geometry × lights)`). Deferred rendering writes surface attributes once (`O(geometry)`), then evaluates lights only for visible screen pixels (`O(lights × pixels)`).

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel --headless-smoke
```

## Exercises
1. Press `F6` to toggle between the 2×2 G-Buffer view and Diffuse preview.
2. Add a normal-map texture input to `shaders/geometry.frag`.

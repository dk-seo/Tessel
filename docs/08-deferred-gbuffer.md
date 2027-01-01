# Lesson 08 — Deferred Rendering: MRT G-Buffer, Materials, & Engine Components

- **Branch**: `tutorial-08-deferred-gbuffer`
- **Previous**: [Lesson 07 — Window, OpenGL 4.1 Core, & Procedural Meshes](07-window-opengl-meshes.md)
- **Next**: [Lesson 09 — Deferred Lighting & Procedural SkyDome](09-lighting-skydome.md)
- **Prerequisites**: Lesson 07, OpenGL framebuffers, view/projection matrices, normal matrix transform.

## Learning Objectives
1. Explain **forward vs. deferred rendering** complexity and trade-offs.
2. Build a **4-attachment Multiple Render Target (MRT) G-Buffer** storing world position, normal + linear view depth, diffuse albedo, and specular + roughness.
3. Render fullscreen post-process passes with the **vertex-bufferless fullscreen triangle** trick (`fullscreen.vert`).
4. Organize assets and materials with **`MaterialLibrary`** and **`AssetManager::init_procedural()`**.
5. Connect `tessel_core` ECS and reflection to `tessel_render` via generic **engine components** (`TransformComponent`, `MeshRendererComponent`, `BoxColliderComponent`, `PointLightComponent`).
6. Inspect every G-Buffer channel live with the **`F6` 2×2 split debug view**.

---

## 1. Forward vs. Deferred Rendering

In classic **forward rendering**, every mesh runs a fragment shader that loops over every light in the scene:

```text
Forward complexity:   O(number_of_triangles × number_of_lights)
```

If 200 meshes overlap behind walls (overdraw) and 16 point lights illuminate the arena, the GPU shades **every hidden pixel 16 times** — wasting huge bandwidth on surfaces that fail the depth test later.

**Deferred rendering** splits rendering into two decoupled stages:

```text
Stage 1: Geometry Pass  (O(geometry))
  [3D Meshes] ---> rasterize + depth-test ---> G-Buffer (4 screen-sized textures)
                                                ├── [0] gPosition    (RGBA16F)
                                                ├── [1] gNormalDepth (RGBA16F)
                                                ├── [2] gDiffuse     (RGBA8)
                                                └── [3] gSpecular    (RGBA16F)

Stage 2: Lighting Passes  (O(lights × screen_pixels))  <-- Lesson 09!
  [Fullscreen Triangle] ---> read only visible pixels from G-Buffer ---> HDR Scene Buffer
```

### Honest Trade-Offs
- **Wins:** Decouples scene complexity from light count; makes screen-space effects (SSAO in Lesson 11, fog, edge outlines) trivial because normals and depths are already in textures.
- **Costs:** Higher VRAM bandwidth (4 render targets per pixel), **cannot natively handle transparency** (we overlay sprites & particles *after* lighting in Lesson 11), and traditional MSAA is expensive.

Lesson 08 builds **Stage 1 (G-Buffer)**, asset management, engine components, and a 2×2 debug visualizer.

---

## 2. Theory: Designing the G-Buffer Layout

Every attachment in `DeferredRenderer::init()` is chosen for the minimum precision needed without losing visual fidelity:

| Attachment | GL Format | Channels (`rgb` / `a`) | Why This Format? |
| :-: | :--- | :--- | :--- |
| `0` (`gPosition`) | `GL_RGBA16F` | `worldPos.xyz` / `1.0` | World coordinates exceed `[0, 1]`; `a = 1.0` acts as a **geometry coverage mask** (background pixels stay `0.0` from `glClearColor(0,0,0,0)`!). |
| `1` (`gNormalDepth`) | `GL_RGBA16F` | `normalize(worldNormal)` / `viewDepth` | Signed normals need `[-1, 1]`; `a = -viewPos.z` stores positive **linear view-space depth** (used by SSAO, bilateral blur, and particle occlusion). |
| `2` (`gDiffuse`) | `GL_RGBA8` | `tex.rgb * uAlbedo` / `1.0` | Standard 8-bit albedo is compact and sufficient before linearizing (`pow(..., 2.2)`) during lighting. |
| `3` (`gSpecular`) | `GL_RGBA16F` | `uSpecular.rgb` / `uRoughness` | Shininess/roughness values range up to `256.0+` (exceeds `RGBA8`'s `[0, 1]` range!). |

### Why Transform Normals With `transpose(inverse(Mat3(uModel)))`?
If a pillar or wall uses **non-uniform scaling** (e.g. `scale = {16, 1, 16}` for a floor), multiplying surface normals directly by `uModel` tilts them away from perpendicular! Using the **inverse transpose** of the upper-left 3×3 matrix preserves orthogonality.

And in `pass_geometry()`, we guard against singular (zero-scale) transforms:

```cpp
const Mat3 upper(cmd.transform);
const f32 det = glm::determinant(upper);
const Mat3 normal_mat = (std::abs(det) > 1e-8f)
    ? glm::transpose(glm::inverse(upper))
    : Mat3(1.0f);
```

---

## 3. Step-by-Step Implementation

### Step 3.1: Geometry Shaders (`shaders/geometry.vert` & `shaders/geometry.frag`)

Vertex shader writes world position, transformed normal, UVs, and positive linear view depth (`-viewPos.z` because OpenGL cameras look down `-Z`):

```glsl
#version 410 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
uniform mat3 uNormalMatrix;

out vec2 vTexCoord;
out vec3 vNormal;
out vec3 vWorldPos;
out float vViewDepth;

void main() {
    vec4 worldPos = uModel * vec4(aPosition, 1.0);
    vec4 viewPos = uView * worldPos;
    vWorldPos = worldPos.xyz;
    vNormal = normalize(uNormalMatrix * aNormal);
    vTexCoord = aTexCoord;
    vViewDepth = -viewPos.z;
    gl_Position = uProjection * viewPos;
}
```

Fragment shader populates all 4 MRT targets simultaneously (`layout(location = 0..3)` matches `glDrawBuffers` indices from Lesson 07's `Framebuffer`):

```glsl
layout(location = 0) out vec4 gPosition;
layout(location = 1) out vec4 gNormalDepth;
layout(location = 2) out vec4 gDiffuse;
layout(location = 3) out vec4 gSpecular;

void main() {
    vec4 albedo = texture(uDiffuseMap, vTexCoord);
    gPosition = vec4(vWorldPos, 1.0);
    gNormalDepth = vec4(normalize(vNormal), vViewDepth);
    gDiffuse = vec4(albedo.rgb * uAlbedo, 1.0);
    gSpecular = vec4(uSpecular, uRoughness);
}
```

Notice we re-`normalize(vNormal)` in the fragment shader because linear interpolation across a triangle slightly shortens unit vectors.

### Step 3.2: The Vertex-Bufferless Fullscreen Triangle (`shaders/fullscreen.vert`)

Every deferred lighting, blur, SSAO, and blit pass needs to run across the entire viewport. Instead of allocating a 6-vertex quad VBO, OpenGL Core lets us bind an **empty VAO** and emit one oversized triangle straight from `gl_VertexID`:

```text
  gl_VertexID = 2: (-1, +3)  UV = (0, 2)
        |\
        | \
  +-----+--+      Screen [-1, +1]^2 fits completely inside!
  |     |   \     No diagonal seam between two triangles
  |     |    \    -> better GPU 2×2 pixel-quad helper utilization!
  +-----+-----+
 (0,0)        (2,0)
  (-1,-1)      (+3,-1)
```

```glsl
#version 410 core
out vec2 vTexCoord;

void main() {
    // Fullscreen triangle covering NDC [-1, 1]^2 without a vertex buffer
    vec2 pos = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vTexCoord = pos;
    gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
}
```

Trace the 3 vertices:
- `gl_VertexID = 0`: `pos = (0, 0)` → `NDC = (-1, -1)`
- `gl_VertexID = 1`: `pos = (2, 0)` → `NDC = (+3, -1)`
- `gl_VertexID = 2`: `pos = (0, 2)` → `NDC = (-1, +3)`

The GPU automatically clips the triangle to the viewport, giving exact `[0, 1]` UVs at every screen pixel with **zero** diagonal seam and **zero** vertex buffer!

### Step 3.3: `MaterialLibrary` & `AssetManager`

- **`material.hpp/.cpp`**: Defines `Material { name, albedo, specular, roughness, texture_name }`. `MaterialLibrary` normalizes keys with `to_lower()` (Lesson 00) so `"TestGold"` and `"testgold"` resolve identically, returning `default_material_` when a material name is missing.
- **`asset_manager.hpp/.cpp`**: Calls `init_procedural()` to generate built-in textures (`"checker"`, `"radial_glow"`, `"white"`), meshes (`"quad"`, `"cube"`, `"sphere"`, `"cylinder"`, `"torus"`), and a **21-material palette** (`FloorGrid`, `WallSlate`, `StonePillar`, `PlayerCyan`, `BrickCoral`, `AccretionOrange`, etc.) — zero external files required! Optional `init(dir)` indexes real `.fbx`/`.png`/`.hdr` files and `Material.xml` when present.

### Step 3.4: Generic Engine Components (`tessel_engine`)

Lesson 08 adds the `tessel_engine` static library bridging `tessel_core` (ECS + Reflection + Collision) and `tessel_render`:

| Component | Purpose | Reflected Fields |
| :--- | :--- | :--- |
| `TransformComponent` | `position`, `scale`, `rotation` (Euler degrees, `YXZ` order) → `world_matrix()` | `Position`, `Scale`, `Rotation` |
| `MeshRendererComponent` | Submits `world_matrix()`, `Mesh`, and `Material` inside `on_draw()` | `Mesh`, `Material` |
| `BoxColliderComponent` | Rebuilds `world_obb` via `OBB::from_aabb()` inside `on_update()` | `Tag` |
| `PointLightComponent` | Submits world-space `PointLight` inside `on_draw()` (active in Lesson 09!) | `Color`, `Radius`, `Offset` |

Calling `register_engine_components()` registers all four types with `TypeRegistry` (Lesson 05) idempotently (`if (t.fields.empty())`).

### Step 3.5: 2×2 G-Buffer Debug View (`shaders/debug_quad.frag`)

Pressing **`F6`** switches `DebugView::GBuffers` (`uMode == 1`), which tiles the viewport into four quadrants using `vec2 uv = fract(vTexCoord * 2.0)`:

```text
+-----------------------+-----------------------+
| Top-Left: Position    | Top-Right: Normal     |
| abs(p) * 0.05         | n * 0.5 + 0.5         |
+-----------------------+-----------------------+
| Bottom-Left: Diffuse  | Bottom-Right: Spec    |
| gDiffuse.rgb          | gSpecular.rgb         |
+-----------------------+-----------------------+
```

Note how world normals in `[-1, 1]` are remapped via `n * 0.5 + 0.5` into visible RGB colors (`+Y` up = mint green, `+X` right = red, `+Z` forward = blue).

---

## 4. Pitfalls & Edge Cases Avoided

- **Zero-scale entities producing `NaN` normals:** Guarded with `std::abs(det) > 1e-8f` before `glm::inverse(upper)`.
- **Stale `glClearColor` alpha marking sky as geometry:** `pass_geometry()` explicitly clears with `glClearColor(0, 0, 0, 0)` so background pixels have `gPosition.w == 0.0`.
- **Roughness clamped by `RGBA8`:** Using `GL_RGBA16F` for `gSpecular` preserves specular exponents like `128.0` and `256.0`.
- **Case-sensitive material lookup mismatches:** `MaterialLibrary` lowercases keys consistently on both `add()` and `get()`.

---

## 5. Putting It Together (`src/main.cpp` & Verification)

Lesson 08's `src/main.cpp` registers engine components, initializes procedural assets and `DeferredRenderer`, spawns a `Floor`, `Cube`, `Sphere`, and `Torus` with `TransformComponent` + `MeshRendererComponent`, and opens the window showing the G-Buffer (`F6` toggles between `GBuffers` 2×2 split and `Final` diffuse preview).

### Build & Run
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel --headless-smoke
./build/Tessel
```

### Automated Tests (`tests/test_main.cpp`)
- Registers all 4 engine components and asserts `TypeRegistry::instance().find_type(...) != nullptr` for `TransformComponent`, `MeshRendererComponent`, `BoxColliderComponent`, and `PointLightComponent`.
- Verifies case-insensitive `MaterialLibrary` lookup (`"TestGold"` retrieved as `"testgold"`).
- `--headless-smoke` verifies MRT G-Buffer creation, shader compilation, and 3 rendered frames with zero OpenGL errors.

---

## 6. Hands-On Exercises

1. **Visualize linear depth:** Modify `debug_quad.frag` (`uMode == 1`) temporarily to display `vec3(texture(uNormalDepthMap, uv).w / 40.0)` in the top-right quadrant and verify depth increases smoothly with camera distance.
2. **Normal-map support:** Add an optional `uNormalMap` sampler and vertex tangent attribute (`location = 3`) to perturb surface normals in `geometry.frag`.
3. **Reload shaders on `F9`:** Confirm pressing `F9` calls `renderer.reload_shaders()` (already implemented on `DeferredRenderer`) and test editing a tint in `geometry.frag` live.

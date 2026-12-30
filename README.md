# Tessel

> A toy C++ game engine I built in school back in 2015.

Tessel started as a 2015 school game engine project (originally built with Visual Studio 2013, Win32, DirectX 11, C++/CLI, .NET 4.5, CEGUI, FMOD Ex, and the Autodesk FBX SDK). It has since been rebuilt as a clean, standalone **C++20 / CMake / OpenGL 4.1 Core** engine — free of IDE and OS lock-in, and bundled with **3 procedural 3D sample games** that require zero external assets to build or run.

## Engine Highlights

- **Deferred Rendering Pipeline (GLSL 410 Core)**
  - 4-attachment MRT G-Buffer (`Position`, `Normal + Depth`, `Diffuse`, `Specular + Roughness`).
  - Screen-Space Ambient Occlusion (SSAO) with separable edge-preserving bilateral blur (implemented in fragment shaders for native macOS OpenGL 4.1 support).
  - Exponential Shadow Maps (ESM) with separable Gaussian blur.
  - Hemisphere ambient lighting (with optional equirectangular HDR IBL), procedural twilight/space SkyDome, additive radial-glow particles, and dynamic point & directional lights.
  - Live shader hot-reload (`F9`) and debug buffer visualizations (`F6`–`F8`).
- **Core Systems (`tessel_core`)**
  - 60 Hz fixed-timestep `Clock`, `TESSEL_ASSERT`/`TESSEL_VERIFY`, custom memory allocators (`LinearAllocator` frame arena + paged intrusive free-list `PoolAllocator`/`ObjectPool<T>`), compile-time FNV-1a `StringId` (`_sid`) & thread-safe `StringInterner`, generational `HandlePool<T>`, type-safe `EventBus` with RAII subscriptions, worker-thread `JobSystem`, RAII `Profiler`, topological `SystemManager` with cycle detection, ECS `World` with `World::each<...>()` & `PrefabRegistry`, `TypeRegistry` reflection, deferred-transition `StateStack`, `AABB` / `Sphere` / 15-axis SAT `OBB` / `Ray` collision & picking, XML scene loader (`tinyxml2`), and audio engine (`miniaudio` + `stb_vorbis`).
- **In-Engine Editor (`tessel_editor`)**
  - Dear ImGui overlay toggled with `F1`: sample switcher, filterable scene hierarchy, reflection-driven component inspector, deferred renderer/lighting controls, and live per-pass profiler timings.
- **Procedural Assets & Optional Loaders (`tessel_platform`, `tessel_render`)**
  - Built-in procedural geometry (`Quad`, `Cube`, `Sphere`, `Cylinder`, `Torus`), procedural textures (`checker`, `white`, `radial_glow`), and material palette.
  - Optional `ufbx` (`.fbx`) and `stb_image` (`.png` / `.jpg` / `.hdr`) loaders ready for custom assets.

## Sample Games

Press **`1`**, **`2`**, or **`3`** anytime (or use the **Samples** menu bar) to switch games:

| Key | Sample (`--sample`) | Controls | What It Demonstrates |
| :-: | :--- | :--- | :--- |
| `1` | **Gravity Arena** (`arena`) | `WASD` / Arrows: Move<br>`Space`: Dash | Central spinning gravity vortex with subtle radial pull, 8 shadow-casting stone pillars, orbiting & chasing hazard cubes, collectible orbs, deferred multi-light shading, ESM shadows, SSAO, `EventBus`, and additive particles. |
| `2` | **3D Deferred Breakout** (`breakout`) | `A`/`D` or `←`/`→`: Paddle<br>`Space`: Launch Ball | Specular 3D walls, 4×8 brick grid (top row takes 2 hits), dynamic ECS entity destruction/respawning, AABB bounce physics, and a moving energy ball carrying a live deferred `PointLightComponent`. |
| `3` | **3D Raycast Gallery** (`gallery`) | `Left Click`: Shoot Target | 45-second timed shooting gallery with bobbing, rotating target cubes and golden spheres picked via screen-to-world raycasting (`Ray::from_screen` + rotated `Ray::intersect_obb`), transient impact flash lights, and accuracy tracking. |

## Project Structure

```text
Tessel/
├── CMakeLists.txt
├── docs/             # 14-lesson progressive tutorial curriculum (00-cmake-setup through 13-sample-games)
├── shaders/          # GLSL 410 Core shaders (G-Buffer, SSAO, ESM, blur, lighting, SkyDome, particles)
├── include/tessel/
│   ├── core/         # Clock, Memory, StringId, HandlePool, EventBus, JobSystem, Profiler, SystemManager, ECS, TypeRegistry, StateStack, Collision, XML, Audio
│   ├── platform/     # GLFW window, Input, GLSL Shader, Texture2D, Framebuffer, Mesh (procedural + ufbx)
│   ├── render/       # Camera, DebugCamera, Material, AssetManager, DeferredRenderer
│   ├── engine/       # Reflected components (Transform, MeshRenderer, BoxCollider, PointLight)
│   ├── editor/       # Dear ImGui editor overlay
│   └── samples/      # ISampleGame, SampleHost, and sample game headers
├── src/              # Engine & main.cpp implementations
├── samples/          # Gravity Arena, 3D Breakout, Raycast Gallery, SampleHost
└── tests/            # Asset-free CTest unit & headless sample tests
```

## Building & Running

### Prerequisites
- CMake ≥ 3.20
- C++20 compiler (Apple Clang, GCC, or MSVC)
- OpenGL 4.1+ capable GPU
- Internet connection on the first configure to fetch dependencies via `FetchContent` (`glfw` 3.4, `glm` 1.0.1, `tinyxml2` 10.0.0, `imgui` v1.91.5, `ufbx` v0.16.0, `stb`, `miniaudio` 0.11.21)

### Build, Test, and Launch
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel
```

For offline reconfigures after the first fetch, add `-DFETCHCONTENT_UPDATES_DISCONNECTED=ON`.

### CLI Options
```text
--sample <id>      Start sample: arena (1), breakout (2), gallery (3)
--no-editor        Start with Dear ImGui editor hidden (toggle with F1)
--headless-smoke   Render 3 offscreen deferred frames for every sample and exit
```

## Global Controls

| Input | Action |
| :--- | :--- |
| `1` / `2` / `3` | Switch sample game |
| `R` | Restart current sample |
| `F1` | Toggle Dear ImGui editor overlay |
| `F6` | Toggle G-Buffer 2×2 debug view |
| `F7` | Toggle raw Exponential Shadow Map debug view |
| `F8` | Toggle blurred Exponential Shadow Map debug view |
| `F9` | Hot-reload all GLSL shaders |
| `RMB` drag / `MMB` drag / `Scroll` | Unity-style camera orbit / pan / zoom (`WASD`/`QE` while holding `RMB`) |
| `Esc` | Quit |

## Tutorial Curriculum (`docs/`)

Tessel is organized as a **14-branch LearnOpenGL / CS425-style curriculum** starting from an empty CMake project (`tutorial-00-cmake-setup`), covering core systems (`00`–`06`) and deferred OpenGL 4.1 rendering/editor/sample games (`07`–`13`), ending here on `main` (`tutorial-13-sample-games`). See the full index in [docs/README.md](docs/README.md).

## License

MIT License — see [LICENSE](LICENSE).

# Tessel

> A toy C++ game engine I built in school back in 2015.

Tessel started as a 2015 school game engine project (originally built with Visual Studio 2013, Win32, DirectX 11, C++/CLI, .NET 4.5, CEGUI, FMOD Ex, and the Autodesk FBX SDK). It has since been rebuilt as a clean, standalone **C++20 / CMake / OpenGL 4.1 Core** engine — free of IDE and OS lock-in, featuring **reflection v2**, **embedded Lua 5.4 & Python 3 scripting**, and **5 procedural 3D sample games** (3 C++, 1 Lua, 1 Python) that require zero external assets to build or run.

## Engine Highlights

- **Deferred Rendering Pipeline (GLSL 410 Core)**
  - 4-attachment MRT G-Buffer (`Position`, `Normal + Depth`, `Diffuse`, `Specular + Roughness`).
  - Screen-Space Ambient Occlusion (SSAO) with separable edge-preserving bilateral blur (implemented in fragment shaders for native macOS OpenGL 4.1 support).
  - Exponential Shadow Maps (ESM) with separable Gaussian blur.
  - Hemisphere ambient lighting (with optional equirectangular HDR IBL), procedural twilight/space SkyDome, additive radial-glow particles, and dynamic point & directional lights.
  - Live shader hot-reload (`F9`) and debug buffer visualizations (`F6`–`F8`).
- **Core Systems & Reflection v2 (`tessel_core`)**
  - 60 Hz fixed-timestep `Clock`, `TESSEL_ASSERT`/`TESSEL_VERIFY`, custom memory allocators (`LinearAllocator` frame arena + paged intrusive free-list `PoolAllocator`/`ObjectPool<T>`), compile-time FNV-1a `StringId` (`_sid`) & thread-safe `StringInterner`, generational `HandlePool<T>`, type-safe `EventBus` with RAII subscriptions, worker-thread `JobSystem`, RAII `Profiler`, topological `SystemManager` with cycle detection, ECS `World` with `World::each<...>()` & `PrefabRegistry`, `TypeRegistry` v2 (fields, properties, attributes, enums, type-erased methods, component factories), reflection-driven XML world serialization (`tinyxml2`), deferred-transition `StateStack`, `AABB` / `Sphere` / 15-axis SAT `OBB` / `Ray` collision & picking, and audio engine (`miniaudio` + `stb_vorbis`).
- **Dual-Language Scripting (`tessel_script`)**
  - Language-agnostic `IScriptBackend`, `ScriptManager` (with hot-reload via `F10`), and reflected `ScriptComponent`.
  - **Lua 5.4.7** backend (direct C API, sandboxed `_ENV`, instruction-limit hook, automatic `TypeRegistry` metatable).
  - **Python 3** backend (`pybind11` v2.13.6, automatic `__getattr__`/`__setattr__`/`__dir__` proxy, isolated namespaces, full cross-language interop with Lua over `EventBus`).
- **In-Engine Editor (`tessel_editor`)**
  - Dear ImGui overlay toggled with `F1`: sample switcher, filterable scene hierarchy, attribute-driven reflection inspector (with **+ Add / Remove Component**), deferred renderer/lighting controls, live per-pass profiler timings, and a **Script Console** (Lua / Python REPL).
- **Procedural Assets & Optional Loaders (`tessel_platform`, `tessel_render`)**
  - Built-in procedural geometry (`Quad`, `Cube`, `Sphere`, `Cylinder`, `Torus`), procedural textures (`checker`, `white`, `radial_glow`), and material palette.
  - Optional `ufbx` (`.fbx`) and `stb_image` (`.png` / `.jpg` / `.hdr`) loaders ready for custom assets.

## Sample Games

Press **`1`–`5`** anytime (or use the **Samples** menu bar) to switch games:

| Key | Sample (`--sample`) | Controls | What It Demonstrates |
| :-: | :--- | :--- | :--- |
| `1` | **Gravity Arena** (`arena`) | `WASD` / Arrows: Move<br>`Space`: Dash | Central spinning gravity vortex with subtle radial pull, 8 shadow-casting stone pillars, orbiting & chasing hazard cubes, collectible orbs, deferred multi-light shading, ESM shadows, SSAO, `EventBus`, and additive particles. |
| `2` | **3D Deferred Breakout** (`breakout`) | `A`/`D` or `←`/`→`: Paddle<br>`Space`: Launch Ball | Specular 3D walls, 4×8 brick grid (top row takes 2 hits), dynamic ECS entity destruction/respawning, AABB bounce physics, and a moving energy ball carrying a live deferred `PointLightComponent`. |
| `3` | **3D Raycast Gallery** (`gallery`) | `Left Click`: Shoot Target | 45-second timed shooting gallery with bobbing, rotating target cubes and golden spheres picked via screen-to-world raycasting (`Ray::from_screen` + rotated `Ray::intersect_obb`), transient impact flash lights, and accuracy tracking. |
| `4` | **Lua Orbital Collector** (`lua`) | `WASD` / Arrows: Move<br>`Space`: Dash | Playable 3D arcade game written in **Lua 5.4** (`scripts/lua/`) via `TypeRegistry` v2 automatic reflection, `ScriptComponent`, and live `F10` hot-reload. |
| `5` | **Python Cyber Grid** (`python`) | `WASD` / Arrows: Move<br>`Space`: Phase Dash | Playable 3D lane-dodging crystal collector written in **Python 3** (`scripts/python/`) via `pybind11` + `PyComponentProxy`, with live `F10` hot-reload. |

## Project Structure

```text
Tessel/
├── CMakeLists.txt
├── docs/             # 17-lesson progressive tutorial curriculum (00-cmake-setup through 16-python-scripting)
├── scripts/
│   ├── lua/          # Orbital Collector Lua 5.4 sample game + README
│   └── python/       # Cyber Grid Python 3 sample game + README
├── shaders/          # GLSL 410 Core shaders (G-Buffer, SSAO, ESM, blur, lighting, SkyDome, particles)
├── include/tessel/
│   ├── core/         # Clock, Memory, StringId, HandlePool, EventBus, JobSystem, Profiler, SystemManager, ECS, TypeRegistry v2, StateStack, Collision, XML, Audio
│   ├── platform/     # GLFW window, Input, GLSL Shader, Texture2D, Framebuffer, Mesh (procedural + ufbx)
│   ├── render/       # Camera, DebugCamera, Material, AssetManager, DeferredRenderer
│   ├── engine/       # Reflected components (Transform, MeshRenderer, BoxCollider, PointLight)
│   ├── script/       # IScriptBackend, ScriptManager, ScriptComponent, LuaBackend, PythonBackend
│   ├── editor/       # Dear ImGui editor overlay + Script Console
│   └── samples/      # ISampleGame, SampleHost, and 5 sample game headers
├── src/              # Engine & main.cpp implementations
├── samples/          # Gravity Arena, 3D Breakout, Raycast Gallery, Lua/Python hosts, SampleHost
└── tests/            # Modular zero-dependency C++20 TDD suites mirroring src/ (core, platform, render, engine, script, samples)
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
ctest --test-dir build --output-on-failure -j
# Run a single suite (e.g. Python scripting):
ctest --test-dir build -R script.python --output-on-failure
./build/Tessel
```

For offline reconfigures after the first fetch, add `-DFETCHCONTENT_UPDATES_DISCONNECTED=ON`.

### CLI Options
```text
--sample <id>      Start sample: arena (1), breakout (2), gallery (3), lua (4), python (5)
--no-editor        Start with Dear ImGui editor hidden (toggle with F1)
--headless-smoke   Render 3 offscreen deferred frames for every sample and exit
```

## Global Controls

| Input | Action |
| :--- | :--- |
| `1`–`5` | Switch sample game (C++, Lua, Python) |
| `R` | Restart current sample |
| `F1` | Toggle Dear ImGui editor overlay & Script Console |
| `F6` | Toggle G-Buffer 2×2 debug view |
| `F7` | Toggle raw Exponential Shadow Map debug view |
| `F8` | Toggle blurred Exponential Shadow Map debug view |
| `F9` | Hot-reload all GLSL shaders |
| `F10` | Hot-reload all watched Lua & Python scripts |
| `RMB` drag / `MMB` drag / `Scroll` | Unity-style camera orbit / pan / zoom (`WASD`/`QE` while holding `RMB`) |
| `Esc` | Quit |

## Tutorial Curriculum (`docs/`)

Tessel is organized as a **17-branch LearnOpenGL / CS425-style curriculum** starting from an empty CMake project (`tutorial-00-cmake-setup`), covering core systems (`00`–`06`), deferred OpenGL 4.1 rendering/editor/sample games (`07`–`13`), and advanced reflection + dual-language Lua 5.4 / Python 3 scripting (`14`–`16`), ending here on `main` (`tutorial-16-python-scripting`). See the full index in [docs/README.md](docs/README.md).

## License

MIT License — see [LICENSE](LICENSE).

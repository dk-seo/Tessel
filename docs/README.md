# Tessel Engine Tutorial Curriculum

A progressive, LearnOpenGL / CS425-style guide to building **Tessel** — a modern C++20 / OpenGL 4.1 Core deferred 3D game engine — from an empty CMake project to three playable procedural sample games.

Each lesson corresponds to a **standalone Git branch** that compiles cleanly with zero warnings, passes its own `ctest` validation suite, and includes a matching markdown guide in `docs/`.

> **Note:** Each earlier lesson branch contains guides `00` through that lesson. The final branch (`main` / `tutorial-13-sample-games`) contains all 14 guides.

## Part I — Engine Core (Lessons 00–06)

| Lesson | Branch | Guide | What You Build |
| :-: | :--- | :--- | :--- |
| 00 | `tutorial-00-cmake-setup` | [00-cmake-setup.md](00-cmake-setup.md) | CMake + C++20 layout, `FetchContent` (`glm`), warning flags, types, `TESSEL_ASSERT`/`TESSEL_VERIFY`, fixed-timestep `Clock` |
| 01 | `tutorial-01-memory-manager` | [01-memory-manager.md](01-memory-manager.md) | Alignment math, `LinearAllocator` (frame arena + `mark`/`rewind`), paged intrusive free-list `PoolAllocator`, `ObjectPool<T>` |
| 02 | `tutorial-02-string-id-and-handles` | [02-string-id-and-handles.md](02-string-id-and-handles.md) | Compile-time 64-bit FNV-1a `StringId` (`_sid`), thread-safe `StringInterner`, generational `HandlePool<T>` |
| 03 | `tutorial-03-events-jobs-systems` | [03-events-jobs-systems.md](03-events-jobs-systems.md) | Lifetime-safe RAII `EventBus` (`weak_ptr`), worker-thread `JobSystem`, RAII `Profiler`, topological `SystemManager` |
| 04 | `tutorial-04-components-and-ecs` | [04-components-and-ecs.md](04-components-and-ecs.md) | `Entity` / `Component` / `World` lifecycle, `has_component`/`remove_component`, index-safe updates, `World::each<...>()`, `PrefabRegistry` |
| 05 | `tutorial-05-reflection-serialization-state` | [05-reflection-serialization-state.md](05-reflection-serialization-state.md) | `TypeRegistry` reflection (`std::variant`), `tinyxml2` XML scene serialization, deferred-transition `StateStack` & overlays |
| 06 | `tutorial-06-collision-and-audio` | [06-collision-and-audio.md](06-collision-and-audio.md) | `AABB`, `Sphere`, 15-axis SAT `OBB`, slab/quadratic `Ray` picking (`from_screen`), `miniaudio` + `stb_vorbis` `AudioSystem` |

## Part II — Graphics, Editor & Sample Games (Lessons 07–13)

| Lesson | Branch | Guide | What You Build |
| :-: | :--- | :--- | :--- |
| 07 | `tutorial-07-window-opengl-meshes` | [07-window-opengl-meshes.md](07-window-opengl-meshes.md) | GLFW OpenGL 4.1 Core window, fixed-step `Input`, GLSL `Shader`, `Texture2D`, `Framebuffer`, procedural & `ufbx` `Mesh`, `Camera` |
| 08 | `tutorial-08-deferred-gbuffer` | [08-deferred-gbuffer.md](08-deferred-gbuffer.md) | 4-attachment MRT G-Buffer, `Material`, `AssetManager`, reflected engine components, `F6` debug view |
| 09 | `tutorial-09-lighting-skydome` | [09-lighting-skydome.md](09-lighting-skydome.md) | Deferred directional & point lights, hemisphere ambient / HDR IBL, procedural gradient SkyDome |
| 10 | `tutorial-10-esm-shadows` | [10-esm-shadows.md](10-esm-shadows.md) | Exponential Shadow Maps (ESM), separable Gaussian fragment blur, `F7`/`F8` shadow debug views |
| 11 | `tutorial-11-ssao-particles` | [11-ssao-particles.md](11-ssao-particles.md) | Screen-Space Ambient Occlusion (SSAO), bilateral blur, 2D sprites, additive radial-glow particles |
| 12 | `tutorial-12-imgui-editor` | [12-imgui-editor.md](12-imgui-editor.md) | Dear ImGui `F1` editor overlay: Hierarchy, Reflection Inspector, Renderer & Profiler panels |
| 13 | `tutorial-13-sample-games` (`main`) | [13-sample-games.md](13-sample-games.md) | `ISampleGame`, `SampleHost`, Gravity Arena, 3D Deferred Breakout, 3D Raycast Gallery, full 29-test suite |

## How to Follow Along

```bash
git checkout tutorial-00-cmake-setup
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

To inspect what each lesson adds:

```bash
git diff tutorial-00-cmake-setup..tutorial-01-memory-manager --stat
```

For offline reconfigures after the first `FetchContent` download, add `-DFETCHCONTENT_UPDATES_DISCONNECTED=ON`.

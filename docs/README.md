# Tessel Engine Tutorial Curriculum

A progressive, **LearnOpenGL / CS425-style** guide to building **Tessel** — a modern **C++20 / OpenGL 4.1 Core** deferred 3D game engine — from an empty CMake project to three playable, asset-free procedural sample games.

Each lesson is written as a self-contained chapter: it starts with **why** a subsystem exists, derives the underlying **theory, memory layout, or math**, walks step by step through the **real headers, `.cpp` files, and GLSL shaders**, calls out **subtle bugs and edge cases**, verifies the behavior with **automated CTest cases and runtime demos**, and finishes with **hands-on exercises**.

Every lesson maps 1-to-1 to a **permanent Git checkpoint branch** (`tutorial-00-*` through `tutorial-13-*`) that compiles cleanly with zero warnings and passes its own test suite.

> **Branch note:** Each earlier lesson branch contains `docs/README.md` and guides `00` through that lesson only. The final branch (`main` / `tutorial-16-python-scripting`) contains all 17 guides.

## Engine Architecture Overview

By the end of Lesson 16, you will have built a clean 7-layer engine with strict downward dependencies (no circular links):

```text
+-------------------------------------------------------------------+
|  tessel_samples  (ISampleGame, SampleHost, 5 sample games)        |
+---------------+-------------------------+-------------------------+
| tessel_editor |      tessel_script      |      tessel_engine      |
| (ImGui F1 UI, | (IScriptBackend,        | (Transform, MeshRend,   |
|  Inspector,   |  ScriptManager,         |  BoxCollider, PointLt,  |
|  REPL Console)|  Lua 5.4 & Python 3)    |  TypeRegistry v2)       |
+---------------+-------------------------+-------------------------+
|  tessel_render  (Camera, Material, AssetManager, DeferredRenderer |
|                  G-Buffer, SSAO, ESM Shadows, SkyDome, Particles) |
+-------------------------------------------------------------------+
|  tessel_platform (Window/GLFW, Input, Shader, Texture2D,          |
|                   Framebuffer, Mesh + ufbx, OpenGL 4.1 Core)      |
+-------------------------------------------------------------------+
|  tessel_core  (Clock, Memory, StringId/HandlePool, EventBus,      |
|                JobSystem, Profiler, SystemManager, ECS,           |
|                Reflection v2, XML, StateStack, Collision, Audio)  |
+-------------------------------------------------------------------+
```

## Part I — Engine Core (Lessons 00–06)

Every system in Part I runs with **zero GPU or window dependencies**, so you can build, unit-test, and reason about core architecture fast on any platform.

| Lesson | Branch | Guide | What You Build |
| :-: | :--- | :--- | :--- |
| 00 | `tutorial-00-cmake-setup` | [00-cmake-setup.md](00-cmake-setup.md) | CMake 3.20 + C++20 layout, `FetchContent` (`glm`), warning flags, core types, `TESSEL_ASSERT`/`TESSEL_VERIFY`, fixed-timestep `Clock` |
| 01 | `tutorial-01-memory-manager` | [01-memory-manager.md](01-memory-manager.md) | Alignment bit-math, `LinearAllocator` frame arena (`mark`/`rewind`), paged intrusive free-list `PoolAllocator`, `ObjectPool<T>` |
| 02 | `tutorial-02-string-id-and-handles` | [02-string-id-and-handles.md](02-string-id-and-handles.md) | Compile-time 64-bit FNV-1a `StringId` (`_sid`), thread-safe `StringInterner`, generational `HandlePool<T>` |
| 03 | `tutorial-03-events-jobs-systems` | [03-events-jobs-systems.md](03-events-jobs-systems.md) | Lifetime-safe RAII `EventBus`, worker-thread `JobSystem`, RAII `Profiler`, Kahn topological `SystemManager` |
| 04 | `tutorial-04-components-and-ecs` | [04-components-and-ecs.md](04-components-and-ecs.md) | Composition-based `Component`/`Entity`/`World`, reentrant mutation safety, `World::each<...>()`, `PrefabRegistry` |
| 05 | `tutorial-05-reflection-serialization-state` | [05-reflection-serialization-state.md](05-reflection-serialization-state.md) | `TypeRegistry` reflection (`std::variant`), `tinyxml2` XML scene serialization, deferred-transition `StateStack` |
| 06 | `tutorial-06-collision-and-audio` | [06-collision-and-audio.md](06-collision-and-audio.md) | `AABB`, `Sphere`, 15-axis SAT `OBB`, `Ray` unprojection & intersections, Pimpl `miniaudio` + `stb_vorbis` `AudioSystem` |

## Part II — Graphics, Editor & Sample Games (Lessons 07–13)

Part II layers an **OpenGL 4.1 Core** deferred renderer (explicitly compatible with macOS, Linux, and Windows — no compute shaders or `layout(binding)` qualifiers), a reflection-driven **Dear ImGui** editor, and three complete procedural 3D games.

| Lesson | Branch | Guide | What You Build |
| :-: | :--- | :--- | :--- |
| 07 | `tutorial-07-window-opengl-meshes` | [07-window-opengl-meshes.md](07-window-opengl-meshes.md) | HiDPI GLFW window, fixed-step `Input`, `Shader`, `Texture2D`, `Framebuffer`, procedural & `ufbx` `Mesh`, `NaN`-safe `Camera` |
| 08 | `tutorial-08-deferred-gbuffer` | [08-deferred-gbuffer.md](08-deferred-gbuffer.md) | 4-attachment MRT G-Buffer, fullscreen triangle trick, `MaterialLibrary`, `AssetManager`, engine components, `F6` debug view |
| 09 | `tutorial-09-lighting-skydome` | [09-lighting-skydome.md](09-lighting-skydome.md) | Linear HDR lighting, hemisphere ambient / HDR IBL, additive sun & point lights, procedural `SkyDome`, Reinhard tone mapping |
| 10 | `tutorial-10-esm-shadows` | [10-esm-shadows.md](10-esm-shadows.md) | Exponential Shadow Maps (`GL_R32F`), float32 overflow bounds, 2-pass separable Gaussian fragment blur, `F7`/`F8` debug views |
| 11 | `tutorial-11-ssao-particles` | [11-ssao-particles.md](11-ssao-particles.md) | Alchemy-style SSAO, edge-preserving bilateral blur, 2D sprite sheets, depth-occluded billboard additive particles |
| 12 | `tutorial-12-imgui-editor` | [12-imgui-editor.md](12-imgui-editor.md) | Dear ImGui v1.91.5 `F1` editor overlay, filterable hierarchy, reflection inspector, renderer controls, input capture gating |
| 13 | `tutorial-13-sample-games` | [13-sample-games.md](13-sample-games.md) | `ISampleGame`, `SampleHost`, Gravity Arena, 3D Deferred Breakout, 3D Raycast Gallery, 29-test suite, CI workflow |

## Part III — Advanced Reflection & Scripting (Lessons 14–16)

Part III upgrades runtime reflection into a full metadata, method, enum, and factory system, then layers **two embedded scripting backends** (Lua 5.4 and Python 3) plus playable scripted sample games on top of the exact same `TypeRegistry` contract.

| Lesson | Branch | Guide | What You Build |
| :-: | :--- | :--- | :--- |
| 14 | `tutorial-14-advanced-reflection` | [14-advanced-reflection.md](14-advanced-reflection.md) | `TypeRegistry` v2 (methods, enums, properties, attributes, factories), reflection-driven XML world serialization, Inspector Add/Remove Component |
| 15 | `tutorial-15-lua-scripting` | [15-lua-scripting.md](15-lua-scripting.md) | `tessel_script` runtime (`IScriptBackend`, `ScriptManager`, `ScriptComponent`), embedded Lua 5.4.7 via C API, automatic reflection metatable, `scripts/lua/` Orbital Collector sample game |
| 16 | `tutorial-16-python-scripting` (`main`) | [16-python-scripting.md](16-python-scripting.md) | Embedded Python 3 (`pybind11` v2.13.6), `PyComponentProxy` (`__getattr__`/`__setattr__`/`__dir__`), `scripts/python/` Cyber Grid sample game, Editor Script Console, Lua↔Python interop tests, CI |

## How to Follow Along

Start from Lesson 00 and build each checkpoint yourself, or read straight through on `main`:

```bash
git checkout tutorial-00-cmake-setup
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel
```

To see the exact code changes introduced by any lesson:

```bash
git diff tutorial-00-cmake-setup..tutorial-01-memory-manager --stat
git diff tutorial-00-cmake-setup..tutorial-01-memory-manager -- include/ src/
```

For fast offline reconfigures after the first `FetchContent` download, pass `-DFETCHCONTENT_UPDATES_DISCONNECTED=ON`.

## Prerequisites

- **C++20 compiler**: Clang (macOS Xcode Command Line Tools), GCC 11+, or MSVC 2022.
- **CMake 3.20+** and **Git** (for `FetchContent` dependencies).
- **Part II only (Lessons 07–13)**: OpenGL 4.1 Core capable GPU/driver. On Ubuntu/Debian install `libgl1-mesa-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev`.
- **Comfort with** modern C++ (RAII, smart pointers, templates, lambdas) and basic 3D vectors/matrices.

# Lesson 07 — Window, OpenGL 4.1 Core, Input, & Procedural Meshes

- **Branch**: `tutorial-07-window-opengl-meshes`
- **Previous**: [Lesson 06 — 3D Collision, Ray Picking, & Audio](06-collision-and-audio.md)
- **Next**: [Lesson 08 — Deferred G-Buffer & Materials](08-deferred-gbuffer.md)

## Learning Objectives
1. Open a HiDPI-aware **OpenGL 4.1 Core** window with GLFW (`window.hpp/.cpp`).
2. Handle **fixed-timestep input edges** cleanly without dropping or double-firing clicks (`input.hpp/.cpp`).
3. Compile and hot-reload **GLSL 410 Core** shaders (`shader.hpp/.cpp`), avoiding macOS-unsupported features (no compute shaders or `layout(binding)`).
4. Generate procedural meshes (`Quad`, `Cube`, `Sphere`, `Cylinder`, `Torus`) with **verified outward CCW winding** and optional `ufbx` FBX loading (`mesh.hpp/.cpp`).
5. Build a `NaN`-safe `Camera` and Unity-style `DebugCamera` (`camera.hpp/.cpp`).

## Key Concepts

### Why Separate `begin_frame()` and `clear_triggers()` in `Input`?
At >60 FPS, a render frame may execute **0 fixed physics steps**. Clearing `triggered` inside `begin_frame()` silently drops clicks and dashes! Instead:
- `begin_frame()` resets only per-frame deltas (`mouse_delta_`, `scroll_delta_`).
- `clear_triggers()` runs at the end of each fixed-step tick so triggers fire **exactly once** across any frame rate.

### Outward CCW Winding Check
Every triangle `(v0, v1, v2)` must satisfy:
```text
dot(cross(v1 - v0, v2 - v0), v0.normal + v1.normal + v2.normal) > 0
```
`test_mesh_winding_and_bounds` validates all 5 procedural shapes — including zero-segment safety guards (`stacks >= 2`, `slices/segs/sides >= 3`).

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel --headless-smoke
```

## Exercises
1. Enable `glEnable(GL_CULL_FACE)` in `src/main.cpp` and verify all 3 spinning shapes remain solid.
2. Add a procedural `Cone` mesh builder and verify its winding with `test_mesh_winding_and_bounds`.

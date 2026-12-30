# Lesson 06 — 3D Collision, Ray Picking, & Audio

- **Branch**: `tutorial-06-collision-and-audio`
- **Previous**: [Lesson 05 — Reflection, XML Serialization, & Game State Machine](05-reflection-serialization-state.md)
- **Next**: [Lesson 07 — Window, OpenGL 4.1 Core, & Procedural Meshes](07-window-opengl-meshes.md)

## Learning Objectives
1. Implement 3D bounding primitives: **`AABB`**, **`Sphere`**, and **`OBB`**.
2. Test rotated boxes accurately with the **15-axis Separating Axis Theorem (SAT)**.
3. Unproject screen coordinates into world **`Ray`**s and intersect `AABB`, `OBB`, and `Sphere`.
4. Integrate cross-platform audio with **`miniaudio` + `stb_vorbis`** (`AudioSystem`) that degrades cleanly in headless environments.

## 15-Axis SAT for Oriented Bounding Boxes (`collision.cpp`)
Two 3D OBBs are disjoint if and only if they separate along at least one of 15 candidate axes:
- 3 face normals of box A (`A0, A1, A2`)
- 3 face normals of box B (`B0, B1, B2`)
- 9 edge cross-products (`Ai × Bj`)

Without the 9 edge cross-products, two diagonally tilted cubes can report false-positive overlaps when their edges pass near each other.

## Ray Intersection Math
- **AABB & OBB (Slab Method)**: Track running `[tmin, tmax]` overlap along all 3 local axes. Clamp `tmin = 0.0f` so rays starting inside return `t = 0`, and return `std::nullopt` for rays pointing away.
- **Sphere (Quadratic)**: Solve `a*t² + 2b*t + c = 0` where `a = dot(dir, dir)` (safe for unnormalized rays). If `c <= 0`, the origin starts inside/on the sphere and returns `0.0f`.

## Key Files
- `include/tessel/core/collision.hpp` & `src/core/collision.cpp` — `AABB`, `Sphere`, `OBB`, and `Ray`.
- `include/tessel/core/audio.hpp`, `src/core/audio.cpp`, & `src/core/audio_impl.cpp` — 3-channel (`BGM`, `Song`, `Effect`) `AudioSystem`.
- `tests/test_main.cpp` — Expands `collision` to verify `AABB`, `Sphere`, rotated SAT `OBB` separation (where world AABBs overlap), and `Ray` hits/misses/inside cases, plus `audio` headless safety.

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel
```

## Exercises
1. Add a `Capsule` primitive or `Sphere::intersects(OBB)` by clamping the sphere center in the OBB's local space.
2. Add a 3D spatialized sound helper that attenuates `AudioChannel::Effect` volume by distance to the camera.

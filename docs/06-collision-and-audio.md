# Lesson 06 — 3D Collision, Ray Picking, & Audio

- **Branch**: `tutorial-06-collision-and-audio`
- **Previous**: [Lesson 05 — Reflection, XML Serialization, & Game State Machine](05-reflection-serialization-state.md)
- **Next**: [Lesson 07 — Window, OpenGL 4.1 Core, & Procedural Meshes](07-window-opengl-meshes.md)
- **Prerequisites**: Lesson 05, dot/cross products, 4×4 transformation matrices, quadratic formula.

## Learning Objectives
1. Implement core 3D bounding primitives: **`AABB`**, **`Sphere`**, and **`OBB`**.
2. Derive and code the **15-axis Separating Axis Theorem (SAT)** for rotated 3D boxes.
3. Unproject 2D screen clicks into world-space **`Ray`**s and implement slab (`AABB`/`OBB`) and quadratic (`Sphere`) intersections.
4. Integrate cross-platform audio via **`miniaudio` + `stb_vorbis`** behind a clean **Pimpl** interface that degrades gracefully in headless environments.

---

## 1. Why Multiple Bounding Primitives?

No single shape wins everywhere:

| Primitive | Representation | Speed | Tightness on Rotated Meshes | Best Use |
| :--- | :--- | :--- | :--- | :--- |
| **`Sphere`** | `center`, `radius` | Fastest | Rotation-invariant | Broad-phase checks, orbs, energy balls |
| **`AABB`** | `min`, `max` | Very fast | Loosens when rotated 45° | Floors, axis-aligned walls, Breakout bricks |
| **`OBB`** | `center`, `axes[3]`, `half_extents` | Medium | Exact fit under any rotation | Spinning targets (Lesson 13 Raycast Gallery) |
| **`Ray`** | `origin`, `direction` | Fast | Exact hit distance `t` | Mouse picking, shooting, line-of-sight |

In `CMakeLists.txt`, Lesson 06 switches `project(... LANGUAGES C CXX)` and pulls `stb` (for `stb_vorbis`) and `miniaudio` (`0.11.21`) via `FetchContent`. On macOS it links `CoreAudio`, `AudioToolbox`, and `CoreFoundation`; on Linux it links `dl` and `m`.

---

## 2. Theory & Math Deep Dive

### 2.1 Axis-Aligned Bounding Boxes (`AABB`)

Two AABBs overlap if and only if their projections overlap on **all three** world axes (`X`, `Y`, `Z`):

```cpp
bool AABB::intersects(const AABB& other) const {
    return (min.x <= other.max.x && max.x >= other.min.x) &&
           (min.y <= other.max.y && max.y >= other.min.y) &&
           (min.z <= other.max.z && max.z >= other.min.z);
}
```

To transform a local AABB into a world AABB (`AABB::transformed(Mat4)`), transforming only `min` and `max` breaks under rotation! Instead, we transform **all 8 corners** and take the component-wise `glm::min` / `glm::max`.

### 2.2 Spheres (`Sphere`)

- **Sphere vs. Sphere:** Avoid `std::sqrt` by comparing squared distances (clamping negative radii to `0.0f` first):
  ```cpp
  const f32 r = std::max(0.0f, radius) + std::max(0.0f, other.radius);
  const Vec3 d = other.center - center;
  return glm::dot(d, d) <= r * r;
  ```
- **Sphere vs. AABB:** Find the **closest point** on the box to the sphere center simply by clamping each coordinate to `[box.min, box.max]`, then check if squared distance to that closest point is `<= r²`:
  ```cpp
  const Vec3 closest = glm::clamp(center, box.min, box.max);
  const Vec3 d = center - closest;
  const f32 r = std::max(0.0f, radius);
  return glm::dot(d, d) <= r * r;
  ```

### 2.3 Oriented Bounding Boxes (`OBB`) & 15-Axis SAT

First, `OBB::from_aabb(local_aabb, world_transform)` builds the oriented box directly from a model matrix by extracting its 3 basis columns:

```cpp
obb.center = Vec3(world_transform * Vec4(local_aabb.center(), 1.0f));
for (int i = 0; i < 3; ++i) {
    Vec3 col = Vec3(world_transform[i]);
    const f32 scale = glm::length(col);
    obb.axes[i] = (scale > 1e-6f) ? (col / scale) : Vec3(i == 0, i == 1, i == 2);
    obb.half_extents[i] = local_extents[i] * scale;
}
```

Notice how dividing out `scale` normalizes the orthonormal basis while multiplying `local_extents[i] * scale` preserves non-uniform scaling!

#### The Separating Axis Theorem (SAT)

```text
Two convex shapes are DISJOINT  <==>  there exists at least one axis L
where their 1D interval projections do NOT overlap:

     |<- rA ->|           |<- rB ->|
   --+--------+-----------+--------+---> L
     ^                    ^
     center A             center B
     |<-------- |t · L| ---------->|

   Separated iff:  |dot(t, L)| > rA + rB
```

For two 3D boxes, **15 candidate axes** are mathematically sufficient:
- **3 face normals of box A**: `A0, A1, A2`
- **3 face normals of box B**: `B0, B1, B2`
- **9 edge-to-edge cross products**: `Ai × Bj` for `i, j ∈ {0, 1, 2}`

Why are the 9 cross-product axes mandatory? Imagine two diagonally tilted cubes passing near each other edge-to-edge: their 6 face normals can all show overlap while a narrow separating gap exists perpendicular to their crossed edges!

To keep the inner loop fast, `OBB::intersects()` expresses box B inside box A's local frame using the rotation matrix `R[i][j] = dot(A_i, B_j)` and adds `EPS = 1e-5f` to `absR[i][j]` (`|R[i][j]| + EPS`). Adding `EPS` prevents numerical instability when two edges are nearly parallel (`Ai × Bj ≈ 0`).

### 2.4 Screen-to-World Ray Unprojection (`Ray::from_screen`)

Clicking a pixel on a 2D monitor must map backwards through the entire vertex transform pipeline:

```text
Screen pixels (sx, sy)     [0..W, 0..H, Y down]
        │  x =  2*sx/W - 1
        │  y =  1 - 2*sy/H   (flip Y!)
        v
Normalized Device Coords   [-1..+1]^2, z = -1 (near), z = +1 (far)
        │  multiply by inverse(projection * view)
        │  divide by w  (perspective divide!)
        v
World-space near_pt, far_pt
        │  origin    = near_pt
        │  direction = normalize(far_pt - near_pt)
        v
World-space Ray!
```

```cpp
Ray Ray::from_screen(const Vec2& screen_pos, const Vec2& viewport_size,
                     const Mat4& view, const Mat4& projection) {
    const f32 x = (2.0f * screen_pos.x) / std::max(viewport_size.x, 1.0f) - 1.0f;
    const f32 y = 1.0f - (2.0f * screen_pos.y) / std::max(viewport_size.y, 1.0f);

    const Mat4 inv_vp = glm::inverse(projection * view);
    Vec4 near_pt = inv_vp * Vec4(x, y, -1.0f, 1.0f);
    Vec4 far_pt = inv_vp * Vec4(x, y, 1.0f, 1.0f);
    near_pt /= near_pt.w;
    far_pt /= far_pt.w;

    Ray ray;
    ray.origin = Vec3(near_pt);
    ray.direction = glm::normalize(Vec3(far_pt - near_pt));
    return ray;
}
```

### 2.5 Ray Intersections: Slab Method & Quadratic Formula

#### Ray vs. AABB & Ray vs. OBB (Kay–Kajiya Slab Method)
A box is the intersection of 3 pairs of parallel planes ("slabs"). For each axis, we compute entry time `t1` and exit time `t2` where the ray crosses the two planes, swap so `t1 <= t2`, and narrow the running interval `[tmin, tmax]`.

```text
X slab:     [---------]
Y slab:        [---------]
Z slab:          [-----]
Overlap:         [---]      --> tmin <= tmax  ==>  HIT at tmin!
```

- Starting `tmin = 0.0f` guarantees hits **behind** the ray origin are ignored, while a ray starting *inside* the box cleanly returns `0.0f`.
- If `|direction[i]| < 1e-6f` (parallel to a slab), we test whether the origin already lies between the slab bounds; if not, return `std::nullopt`.
- `intersect_obb()` runs the **exact same algorithm**, just projecting `delta = box.center - origin` and `direction` onto each orthonormal axis `box.axes[i]`.

#### Ray vs. Sphere (Quadratic Formula)
Substitute `P(t) = O + t·D` into `|P(t) - C|² = r²`. Let `oc = O - C`:

```text
a·t² + 2b·t + c = 0
  where  a = dot(D, D)        (safe even if D is NOT unit length!)
         b = dot(oc, D)
         c = dot(oc, oc) - r²
```

Because the `2` cancels out of the quadratic formula:
- If `a < 1e-8f` (zero-length ray direction), return `std::nullopt`.
- If `c <= 0.0f` (origin is inside or on the sphere), return `0.0f`.
- If discriminant `disc = b*b - a*c < 0.0f`, the ray misses (`std::nullopt`).
- Otherwise the nearest hit is `t = (-b - sqrt(disc)) / a`; reject if `t < 0.0f` (sphere is behind the ray).

---

## 3. Cross-Platform Audio (`AudioSystem` & Pimpl)

Including `miniaudio.h` and `stb_vorbis.c` directly in a public header would drag tens of thousands of C lines into every translation unit that touches audio. Tessel hides all `miniaudio` types behind the **Pimpl (Pointer to Implementation)** idiom:

- `include/tessel/core/audio.hpp` — Only forward-declares `struct Impl;` and holds `std::unique_ptr<Impl> impl_;`.
- `src/core/audio_impl.cpp` — Defines `MINIAUDIO_IMPLEMENTATION` and compiles `miniaudio` + `stb_vorbis` **once**.
- `src/core/audio.cpp` — Manages 3 channels (`BGM` = streaming, `Song` = streaming, `Effect` = decoded into RAM for low latency).

Key engineering safeguards in `src/core/audio.cpp`:
1. **Graceful headless fallback:** If `ma_engine_init()` fails (such as on Linux CI runners with no sound card), `available_` stays `false`, a warning is logged, and every `play`/`pause`/`stop`/`is_playing` call becomes a safe no-op.
2. **Bounds checking `AudioChannel::Count`:** Every method casts `channel` to `std::size_t` and rejects `idx >= static_cast<std::size_t>(AudioChannel::Count)` so callers cannot index out of `impl_->sounds` or `volumes_`.
3. **Relative path resolution:** If `filepath` is not found directly, `play()` checks `base_dir_ / filepath`.
4. **System integration:** `AudioSystem` inherits from `ISystem` (Lesson 03), so `SystemManager` can initialize and shut it down automatically.

---

## 4. Pitfalls & Edge Cases Avoided

- **Transforming only `min`/`max` of an AABB:** Rotated boxes would shrink or invert; `transformed()` transforms all 8 corners.
- **Missing the 9 SAT edge cross products:** Causes false positives on diagonally intersecting/near-miss boxes.
- **Assuming `Ray::direction` is unit length:** `intersect_sphere()` computes `a = dot(dir, dir)` and guards `a < 1e-8f`.
- **Forgetting to flip Y in `Ray::from_screen()`:** Window coordinates have Y=0 at the **top**, while OpenGL NDC has Y=+1 at the **top**.
- **Out-of-bounds `AudioChannel` cast:** Every audio method bounds-checks against `AudioChannel::Count`.

---

## 5. Putting It Together (`src/main.cpp` & Verification)

Lesson 06's `src/main.cpp` casts a ray from `(0, 0, 5)` down `-Z` at a unit sphere centered at `(0, 0, 0)` (printing `hit=1 t=4`), then configures `AudioChannel::Effect` volume to `0.5` without needing an active audio device.

### Build & Run
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel
```

### Automated Tests (`tests/test_main.cpp`)
- `collision` — Verifies `AABB`, `Sphere` (including sphere-vs-AABB closest point), rotated 15-axis SAT `OBB` separation (where world AABBs *do* overlap!), and `Ray` hits/misses/inside/unnormalized-direction cases.
- `audio_headless_safety` — Verifies `AudioSystem` volume getters/setters, channel bounds safety, and silent fallback when no hardware device exists.

---

## 6. Hands-On Exercises

1. **Plane & Triangle intersection:** Add `Ray::intersect_plane(const Vec3& point, const Vec3& normal)` and Möller–Trumbore `Ray::intersect_triangle()` to `collision.hpp/.cpp` for exact mesh picking.
2. **Volume clamping:** Clamp `volume` inside `AudioSystem::set_volume()` to `[0.0f, 1.0f]` (ignoring `NaN`) so accidental negative gains never distort audio.
3. **One-shot sound polyphony:** Currently `AudioChannel::Effect` holds one `ma_sound` (restarting cuts off the previous sound). Replace it with a small ring buffer of 4–8 sounds so rapid effects overlap naturally.

# Lesson 07 — Window, OpenGL 4.1 Core, Input, & Procedural Meshes

- **Branch**: `tutorial-07-window-opengl-meshes`
- **Previous**: [Lesson 06 — 3D Collision, Ray Picking, & Audio](06-collision-and-audio.md)
- **Next**: [Lesson 08 — Deferred G-Buffer & Materials](08-deferred-gbuffer.md)
- **Prerequisites**: Lesson 06, basic OpenGL concepts (context, VAO/VBO/EBO, vertex/fragment shaders, textures, framebuffers).

## Learning Objectives
1. Open a HiDPI-aware **OpenGL 4.1 Core** window with GLFW (`window.hpp/.cpp`) compatible across macOS, Linux, and Windows.
2. Design **fixed-timestep-safe `Input`** (`input.hpp/.cpp`) that never drops or double-fires key/mouse edges.
3. Compile, cache uniforms, and hot-reload **GLSL 410 Core** shaders (`shader.hpp/.cpp`).
4. Build RAII wrappers for **`Texture2D`** (`stb_image` + procedural generators) and MRT **`Framebuffer`**s.
5. Generate procedural meshes (`Quad`, `Cube`, `Sphere`, `Cylinder`, `Torus`) with **verified outward CCW winding** plus optional `ufbx` `.fbx` loading.
6. Implement a **`NaN`-safe `Camera`** and Unity-style **`DebugCamera`**.

---

## 1. Welcome to Part II — Platform & OpenGL 4.1 Core

Part II introduces two new CMake libraries above `tessel_core`:

```text
tessel_core  (Lesson 00–06, pure CPU)
     ^
     |
tessel_platform  (gl_loader, stb_image_impl, window, input, shader, texture, framebuffer, mesh)
     ^           + links glfw, ufbx (v0.16.0), OpenGL::GL
     |
tessel_render    (camera.cpp; grows into deferred renderer in Lessons 08–11)
```

### Why OpenGL 4.1 Core?
Apple froze macOS OpenGL at **4.1 Core Profile**. Targeting 4.1 Core lets the exact same C++ and GLSL codebase run natively on **macOS, Linux, and Windows** — as long as we avoid 4.2+/4.3+ features:
- **No compute shaders** (Lessons 10 & 11 use 2-pass fragment shaders for Gaussian and bilateral blur instead).
- **No `layout(binding = N)`** in GLSL (we bind texture slots explicitly with `glActiveTexture` + `shader.set_int("uMap", N)`).
- **Forward-compatible Core Profile** required on macOS (`GLFW_OPENGL_FORWARD_COMPAT = GL_TRUE`).

In `include/tessel/platform/gl.hpp`, notice we also define `NOMINMAX` before `<windows.h>` so Windows macros never collide with `std::min` / `std::max`, and `GL_SILENCE_DEPRECATION` on macOS.

---

## 2. Step-by-Step Implementation

### Step 2.1: HiDPI Window (`include/tessel/platform/window.hpp` & `src/platform/window.cpp`)

On Retina/HiDPI displays, **logical window coordinates** (`1280×720`) differ from **physical framebuffer pixels** (`2560×1440`). `Window` tracks both:
- `width()` / `height()` — Logical size (used for mouse picking in `Ray::from_screen()`).
- `framebuffer_width()` / `framebuffer_height()` — Physical pixel size (used for `glViewport()` and `Framebuffer` allocation!).

Because GLFW callbacks are plain C function pointers, `Window::init()` stores `this` with `glfwSetWindowUserPointer(window_, this)` and recovers it inside stateless lambda trampolines to invoke `on_framebuffer_resize`, `on_focus_changed`, and `on_close_requested`.

Passing `config.visible = false` creates a hidden window with a real OpenGL 4.1 Core context — letting `./build/Tessel --headless-smoke` validate shaders, FBOs, and draw calls automatically without popping a window!

### Step 2.2: Fixed-Timestep-Safe `Input` (`include/tessel/platform/input.hpp` & `src/platform/input.cpp`)

Here is a subtle bug that breaks input in **almost every** beginner fixed-timestep engine:

```text
Render frame 1 (120 FPS, 8ms):
  poll_events()  --> GLFW_PRESS arrives! key.triggered = true
  fixed steps?   --> accumulator = 8ms (< 16.67ms) -> 0 steps run!
  BUGGY engine clears key.triggered at end of render frame --> CLICK DROPPED!

Tessel's separation:
  begin_frame()    --> clears ONLY mouse_delta_ and scroll_delta_ (continuous deltas)
  clear_triggers() --> runs AFTER each fixed simulation step consumes triggers!
```

For one-shot shortcuts (`F1`, `F6`–`F9`, `Esc`), `consume_key_trigger(key)` checks and immediately clears `triggered` so a key fires **once** even if multiple fixed steps run during a lag spike.

`Input` also publishes `KeyTriggeredEvent`, `KeyReleasedEvent`, and `WindowFocusEvent` onto an optional `EventBus`. And notice `detach()`: when `Input` is destroyed (or reattached to another window), it clears `attached_window_->on_focus_changed` and resets `g_active_input` if it still points to `this`, preventing dangling callback pointers.

### Step 2.3: GLSL `Shader` (`include/tessel/platform/shader.hpp` & `src/platform/shader.cpp`)

`Shader` wraps a move-only OpenGL program handle (`GLuint program_`) with:
- File loading + compilation logging (`GL_COMPILE_STATUS` and `GL_LINK_STATUS`).
- Remembering `vert_path_` and `frag_path_` so `reload()` can hot-reload shaders live on **`F9`**!
- Caching `glGetUniformLocation()` results in `uniform_cache_` to avoid driver hash lookups on every draw call.
- Zero-on-move (`other.program_ = 0`) so moved-from temporaries never call `glDeleteProgram` on a live handle.

### Step 2.4: `Texture2D` & Procedural Generators (`include/tessel/platform/texture.hpp` & `src/platform/texture.cpp`)

`Texture2D` handles both disk images and asset-free procedural generation:
- **`load_from_file()`** — Uses `stb_image` with `stbi_set_flip_vertically_on_load(1)` (image row 0 is top-left; OpenGL UV `(0,0)` is bottom-left!) and uploads `GL_RGBA8` with optional mipmaps.
- **`load_hdr_from_file()`** — Loads floating-point `.hdr` equirectangular maps via `stbi_loadf()` (no vertical flip for spherical mapping!), uploads `GL_RGB16F`, uses `GL_REPEAT` on `S` (horizontal wrap around 360°) and **`GL_CLAMP_TO_EDGE` on `T`** (prevents zenith/nadir pole seams!).
- **`create_solid()`, `create_checkerboard()`, `create_radial_glow()`** — Clamps `size` to `[min, 8192]` and computes pixel buffer sizes in `std::size_t` to prevent integer overflow.

### Step 2.5: MRT `Framebuffer` (`include/tessel/platform/framebuffer.hpp` & `src/platform/framebuffer.cpp`)

A `Framebuffer` lets us render offscreen into **multiple color textures simultaneously** (Multiple Render Targets — MRT), the foundation of Lesson 08's G-Buffer:

```cpp
for (std::size_t i = 0; i < color_descs.size(); ++i) {
    // glTexImage2D with nullptr allocates GPU storage at (width_, height_)
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i, GL_TEXTURE_2D, tex, 0);
    draw_buffers.push_back(GL_COLOR_ATTACHMENT0 + i);
}
glDrawBuffers(draw_buffers.size(), draw_buffers.data());
```

If `with_depth` is `true`, it attaches a `GL_DEPTH24_STENCIL8` renderbuffer and verifies `glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE`. Calling `bind()` automatically sets `glViewport(0, 0, width_, height_)`; `Framebuffer::bind_default(w, h)` restores the window backbuffer (`fbo = 0`).

### Step 2.6: `Mesh` & Outward CCW Winding (`include/tessel/platform/mesh.hpp` & `src/platform/mesh.cpp`)

Every vertex uses one unified interleaved layout uploaded into a VAO + VBO + EBO:

```text
Vertex (32 bytes = 8 floats):
+----------------------+----------------------+------------------+
| position (Vec3, 12B) |  normal (Vec3, 12B)  | tex_coord (Vec2) |
+----------------------+----------------------+------------------+
  location = 0           location = 1           location = 2
  offset = 0             offset = 12            offset = 24
```

`Mesh::upload()` binds the VAO first so the EBO binding and all three attribute pointers become permanently recorded inside that VAO state object:

```cpp
glGenVertexArrays(1, &vao_);
glGenBuffers(1, &vbo_);
glGenBuffers(1, &ebo_);

glBindVertexArray(vao_);

glBindBuffer(GL_ARRAY_BUFFER, vbo_);
glBufferData(GL_ARRAY_BUFFER,
             static_cast<GLsizeiptr>(data.vertices.size() * sizeof(Vertex)),
             data.vertices.data(),
             GL_STATIC_DRAW);

glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
glBufferData(GL_ELEMENT_ARRAY_BUFFER,
             static_cast<GLsizeiptr>(data.indices.size() * sizeof(u32)),
             data.indices.data(),
             GL_STATIC_DRAW);

glEnableVertexAttribArray(0);
glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));
glEnableVertexAttribArray(1);
glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
glEnableVertexAttribArray(2);
glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, tex_coord)));

glBindVertexArray(0);
```

Notice we use `offsetof(Vertex, ...)` rather than hard-coded byte offsets (`12`, `24`) so the attribute table stays valid if you ever reorder or pad `Vertex`. Calling `mesh.draw()` later simply binds `vao_` and issues `glDrawElements(GL_TRIANGLES, index_count_, GL_UNSIGNED_INT, nullptr)`.

Procedural CPU builders (`build_quad_cpu`, `build_cube_cpu`, `build_sphere_cpu`, `build_cylinder_cpu`, `build_torus_cpu`) clamp segment counts defensively (`stacks >= 2`, `slices/segs/sides >= 3`) and compute an exact `local_aabb`. Keeping CPU geometry separate from GL upload allows unit tests to validate winding without an OpenGL context!

#### Verifying Outward Counter-Clockwise (CCW) Winding
In OpenGL, front-facing triangles wind counter-clockwise when viewed from outside. By the right-hand rule, for every triangle `(v0, v1, v2)`:

```text
face_normal = cross(v1.position - v0.position, v2.position - v0.position)
dot(face_normal, v0.normal + v1.normal + v2.normal) > 0
```

If even one cap or ring of a sphere/cylinder/torus is wound backwards, enabling `GL_CULL_FACE` turns the shape inside-out! `test_mesh_winding_and_bounds` tests **every triangle** of all 5 procedural shapes.

`Mesh::load_fbx_cpu()` also integrates **`ufbx`** (single C file compiled with `-w` to silence third-party warnings), converting loaded scenes to right-handed Y-up meters, triangulating arbitrary polygons, and transforming normals with `ufbx_matrix_for_normals()`.

### Step 2.7: `NaN`-Safe `Camera` & `DebugCamera` (`include/tessel/render/camera.hpp` & `src/render/camera.cpp`)

Calling `glm::normalize(Vec3(0))` produces `NaN`, instantly turning the entire screen black. `camera.cpp` routes every basis calculation through `safe_normalize(v, fallback)`:
- `forward()` falls back to `(0, 0, -1)` if `position == target`.
- `right()` detects when `forward` is nearly collinear with `up` (looking straight up or down) and picks an alternate up axis `(0, 0, -1)` before taking the cross product.
- `DebugCamera::update()` provides Unity-style controls:
  - **RMB drag** — Spherical orbit around `target_` (pitch clamped to `[-1.45, +1.45]` rad to avoid gimbal flip).
  - **MMB drag** — Screen-plane pan scaled by orbit radius.
  - **Scroll wheel** — Zoom toward/away from `target_` (clamped `radius >= 1.5f`).
  - **RMB + WASD / Q / E** — Free-fly translation, gated by `allow_keyboard` so UI text boxes never move the camera!

---

## 3. Pitfalls & Edge Cases Avoided

- **Dropped clicks at high frame rates:** Solved by splitting `Input::begin_frame()` (continuous deltas) from `Input::clear_triggers()` (discrete edges).
- **Retina viewport showing in only 1/4 of the window:** Always pass `framebuffer_width()` / `framebuffer_height()` (not logical `width()` / `height()`) to `glViewport` and `Framebuffer`.
- **Inverted `.png` textures:** `stbi_set_flip_vertically_on_load(1)` aligns top-down image files with OpenGL bottom-up UVs.
- **Explicit GL teardown before `window.shutdown()`:** In `src/main.cpp`, `cube.destroy()`, `sphere.destroy()`, `torus.destroy()`, and `shader.destroy()` run **before** `window.shutdown()` destroys the OpenGL context (destroying GL handles after `glfwTerminate()` crashes or leaks).
- **Zero-radius camera scroll / degenerate look vectors:** Protected by `safe_normalize()`.

---

## 4. Putting It Together (`src/main.cpp` & Verification)

Lesson 07's `src/main.cpp` opens a 1280×720 OpenGL 4.1 Core window, compiles `shaders/geometry.vert` + `shaders/forward_demo.frag` (a simple Lambertian directional shader), draws a rotating red cube, cyan sphere, and orange torus side by side, wires `window.on_framebuffer_resize` to keep the projection aspect updated, supports `--headless-smoke` (3 invisible frames), and tears down all GL resources cleanly before `window.shutdown()`.

### Build & Run
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel --headless-smoke
./build/Tessel
```

### Automated Tests (`tests/test_main.cpp`)
- `camera_degenerate_axes` — Verifies `position == target` and straight-up/down views produce finite matrices (no `NaN`).
- `mesh_winding_and_bounds` — Verifies outward CCW winding on every triangle of `Quad`, `Cube`, `Sphere`, `Cylinder`, and `Torus`, valid `local_aabb`, and zero-segment safety clamps.
- `input_edge_consumption` — Verifies `begin_frame()` preserves triggers while `consume_key_trigger()` / `clear_triggers()` clear them cleanly.
- `ray_from_screen` — Verifies center-screen unprojection aligns directly with `Camera::forward()`.

---

## 5. Hands-On Exercises

1. **Back-face culling check:** Add `glEnable(GL_CULL_FACE); glCullFace(GL_BACK);` in `src/main.cpp` and orbit around all 3 shapes to visually confirm outward CCW winding.
2. **Procedural `Cone` mesh:** Add `Mesh::build_cone_cpu(u32 slices)` and `Mesh::create_cone()`, then add it to `test_mesh_winding_and_bounds` to verify side and bottom-cap winding.
3. **Wireframe toggle:** Bind `F2` to flip between `glPolygonMode(GL_FRONT_AND_BACK, GL_LINE)` and `GL_FILL` to inspect mesh topology live.

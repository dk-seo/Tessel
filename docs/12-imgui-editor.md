# Lesson 12 — Dear ImGui Editor Overlay & Reflection-Driven Inspector

- **Branch**: `tutorial-12-imgui-editor`
- **Previous**: [Lesson 11 — SSAO, Bilateral Blur, & Particles](11-ssao-particles.md)
- **Next**: [Lesson 13 — Sample Games & Full Engine Validation](13-sample-games.md)
- **Prerequisites**: Lesson 05 (`TypeRegistry`), Lesson 11 (`DeferredRenderer`), basic understanding of immediate-mode GUIs.

## Learning Objectives
1. Integrate **Dear ImGui v1.91.5** via `FetchContent` using its built-in OpenGL 3 loader (`#version 410`) and GLFW backend.
2. Design a decoupled **`EditorUI`** lifecycle (`init`, `begin_frame`, `draw`, `end_frame`, `shutdown`) wired through `EditorSampleInfo` and `EditorCallbacks`.
3. Build a **reflection-driven Component Inspector** that automatically generates typed UI widgets for any registered component — zero per-component UI boilerplate!
4. Expose live **Deferred Renderer & Profiler** controls (debug views, SSAO/ESM toggles, clamped ESM exponent `[5, 80]`, zero-length sun guard, `F9` shader hot-reload, pass timings).
5. Handle **mouse & keyboard capture** cleanly so the always-on HUD never clicks through into the 3D scene while **`F1`** always toggles the editor.

---

## 1. Immediate-Mode vs. Retained-Mode UI

Traditional **retained-mode** GUIs (HTML DOM, Qt, CEGUI) ask you to allocate widget objects, store pointers, synchronize state manually via event listeners, and destroy them when scenes change.

**Immediate-mode** GUI (**Dear ImGui**) flips the model completely: you describe your UI straight from live engine data **every frame**:

```cpp
if (ImGui::Checkbox("SSAO + Bilateral Blur", &s.ssao_enabled)) {
    // s.ssao_enabled is already mutated!
}
```

- **Zero stale state:** There is no second copy of `TransformComponent::position` or `RenderSettings::esm_exponent` to fall out of sync.
- **Tiny CMake footprint:** Six `.cpp` files compiled into `imgui_glfw_gl3` (`imgui.cpp`, `imgui_draw.cpp`, `imgui_tables.cpp`, `imgui_widgets.cpp`, `imgui_impl_glfw.cpp`, `imgui_impl_opengl3.cpp`).
- **Built-in OpenGL 3 loader:** Passing `"#version 410"` to `ImGui_ImplOpenGL3_Init()` works seamlessly on macOS OpenGL 4.1 Core, Linux, and Windows without adding GLAD/GLEW!

---

## 2. Step-by-Step Implementation

### Step 2.1: CMake Library Layering

Lesson 12 adds `tessel_editor` sitting directly beside `tessel_engine`:

```text
tessel_render  <---  tessel_editor  (PUBLIC imgui_glfw_gl3)
               <---  tessel_engine  (components)
```

Note that `imgui_glfw_gl3` defines `GL_SILENCE_DEPRECATION` on macOS and links `glfw`. Neither `tessel_core` nor `tessel_render` knows ImGui exists!

### Step 2.2: `EditorUI` Lifecycle & Decoupled Callbacks (`include/tessel/editor/editor_ui.hpp`)

Every frame follows the exact ImGui sandwich inside `src/main.cpp` (and Lesson 13's `SampleHost`):

```cpp
editor.begin_frame();                                      // NewFrame (GL3 + GLFW + ImGui)
editor.draw(world, renderer, camera, fps, info, cb);       // Emit widgets
editor.end_frame();                                        // Render draw lists on top of backbuffer
```

Notice `editor.draw()` runs **after** `renderer.render()` (including `pass_final_blit`, sprites, and particles) so the editor draws crisply *on top* without being tone-mapped or blurred!

To keep `tessel_editor` decoupled from `tessel_samples`, Lesson 12 passes two lightweight structs:
- **`EditorSampleInfo`** — Display strings (`sample_names`, `active_index`, `active_name`, `description`, `controls_hint`).
- **`EditorCallbacks`** — Action hooks (`on_select_sample`, `on_restart_sample`, `on_reload_shaders`, `on_reset_camera`, `on_draw_game_hud`).

### Step 2.3: Reflection-Driven Inspector (`draw_inspector`)

Remember `TypeRegistry` from Lesson 05? Here is where it pays off enormously! `draw_inspector(Entity* entity)` walks every component attached to the selected entity and looks up its reflected fields dynamically:

```cpp
const auto& registry = TypeRegistry::instance();
for (const auto& comp : entity->components()) {
    const std::string cname = comp->type_name();
    if (ImGui::CollapsingHeader(cname.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::PushID(comp.get());
        const TypeInfo* info = registry.find_type(cname);
        if (!info) {
            ImGui::TextDisabled("(No reflected fields)");
        } else {
            for (const auto& field : info->fields) {
                FieldValue val = field.getter(comp.get());
                switch (field.type) {
                    case FieldType::Bool:   /* ImGui::Checkbox  */ break;
                    case FieldType::Int:    /* ImGui::DragInt   */ break;
                    case FieldType::Float:  /* ImGui::DragFloat */ break;
                    case FieldType::String: /* ImGui::InputText */ break;
                    case FieldType::Vec2:   /* ImGui::DragFloat2*/ break;
                    case FieldType::Vec3:   /* ImGui::DragFloat3*/ break;
                    case FieldType::Vec4: {
                        Vec4 v = std::get<Vec4>(val);
                        bool changed = ImGui::ColorEdit3(field.name.c_str(), &v.x);
                        std::string intensity_label = field.name + " Intensity";
                        changed |= ImGui::DragFloat(intensity_label.c_str(), &v.w, 0.1f, 0.0f, 100.0f);
                        if (changed) field.setter(comp.get(), v);
                        break;
                    }
                }
            }
        }
        ImGui::PopID();
    }
}
```

Two important ImGui details here:
1. **`ImGui::PushID(comp.get())` / `PopID()`:** ImGui hashes widget *label strings* to identify active controls. If two components both expose a field named `"Tag"` or `"Color"`, omitting `PushID` makes editing one silently mutate the other! Hashing the unique `Component*` pointer prevents ID collisions completely.
2. **Why `FieldType::Vec4` uses `ColorEdit3` + `DragFloat([0, 100])`:** In Tessel, `PointLightComponent::color` packs RGB tint in `.xyz` and **HDR light intensity** in `.w` (values like `4.5` or `9.0`). Using `ColorEdit4` would clamp `.w` to `[0.0, 1.0]` and dim every light! Separating `.xyz` and `.w` keeps color picking intuitive while permitting full HDR brightness.

### Step 2.4: Editor Panels Overview

All 5 visual regions laid out by `EditorUI::draw()` on a 1280×720 screen:

```text
+----------------------------------------------------------------------+
| Samples  Game  Engine                         (Main Menu Bar, if F1) |
+----------------------+---------------------------+-------------------+
| Sample HUD           |                           | Inspector         |
| (always visible)     |                           | (Reflected fields)|
+----------------------+      Live 3D Deferred     +-------------------+
| Scene Hierarchy      |         Viewport          | Deferred Renderer |
| [Filter: ____]       |                           | & Profiler        |
| > Floor              |                           | [o] Final [ ] G-B |
| > KeyLight  (sel)    |                           | Pass timings (ms) |
+----------------------+---------------------------+-------------------+
```

When `EditorUI::draw()` executes, it renders:
1. **Always-on `Sample HUD` (top-left):** Displays active name, FPS, description, optional game HUD callback (`on_draw_game_hud`), and shortcut legend — visible even when the full editor is toggled off with `F1`!
2. **Top Main Menu Bar** (when `visible_`):
   - `Samples` menu (lists samples with `1`/`2`/`3` shortcuts)
   - `Game` menu (`Restart Sample`, `Reset Camera`)
   - `Engine` menu (`Reload Shaders F9`)
3. **`Scene Hierarchy` panel:** Case-insensitive search box (`filter_buf_` + `to_lower()`), selectable entity list using `name + "##" + id` (the `##` suffix hides the numeric ID visually while keeping ImGui IDs unique for duplicate entity names!).
4. **`Inspector` panel:** Entity ID, name, tag, `Active` checkbox, and all reflected components.
5. **`Deferred Renderer & Profiler` panel:**
   - Radio buttons for all 5 `DebugView` modes (`Final`, `G-Buffer`, `ESM`, `ESM Blur`, `SSAO`)
   - Toggles: `SSAO + Bilateral Blur`, `ESM Shadows + Blur`, `Procedural SkyDome`
   - Sliders: `ESM Exponent` (`[5.0, 80.0]`), `AO Range` (`[0.2, 8.0]`), `AO Scale` (`[0.2, 6.0]`), `AO Contrast` (`[0.5, 4.0]`)
   - `Ambient` color picker, `Sun Dir` drag vector (guarded with `glm::length(sun_dir) > 1e-4f` so dragging through `(0,0,0)` never produces a zero direction!), `Sun Color`, and `Reload Shaders (F9)` button
   - Live stats (`Meshes`, `Particles`, `Cam` position) and sorted `Profiler::instance().entries()` timings (`last_ms` and rolling `avg_ms`).

Note that every window passes `ImGuiCond_FirstUseEver` to `SetNextWindowPos`/`SetNextWindowSize`, so users can drag, resize, or reposition panels during a session without them snapping back every frame!

### Step 2.5: Input Capture Gating (`F1` Escape Hatch!)

Look at the exact shortcut order in `src/main.cpp`:

```cpp
if (input.consume_key_trigger(GLFW_KEY_F1)) editor.toggle_visible();
if (!editor.wants_keyboard_capture()) {
    if (input.consume_key_trigger(GLFW_KEY_ESCAPE)) window.request_close();
    if (input.consume_key_trigger(GLFW_KEY_F6)) { /* G-Buffer */ }
    if (input.consume_key_trigger(GLFW_KEY_F7)) { /* Raw ESM */ }
    if (input.consume_key_trigger(GLFW_KEY_F8)) { /* Blurred ESM */ }
    if (input.consume_key_trigger(GLFW_KEY_F9)) renderer.reload_shaders();
}
debug_cam.update(camera, input, dt,
                 !editor.wants_mouse_capture(),
                 !editor.wants_keyboard_capture());
```

Three subtle UX rules make this feel rock-solid:
1. **`F1` is checked OUTSIDE `!editor.wants_keyboard_capture()`:** Otherwise, if an ImGui window has keyboard focus, pressing `F1` to hide the editor would be swallowed!
2. **`wants_mouse_capture()` / `wants_keyboard_capture()` do NOT return `false` when `!visible_`:** Because the always-on `Sample HUD` stays visible when the editor panels are hidden, ImGui's `io.WantCaptureMouse` still prevents clicks on the HUD from leaking through into the 3D scene or shooting a target!
3. **Typing `"Floor"` into the Hierarchy Filter** sets `io.WantCaptureKeyboard = true`, automatically freezing `F6`–`F9`, `Esc`, and `DebugCamera` WASD fly keys while you type.

---

## 3. Pitfalls & Edge Cases Avoided

- **ImGui widget ID collisions on duplicate entity/field names:** Solved by `ImGui::PushID(comp.get())` and `name + "##" + id`.
- **HDR light intensity clamped to `1.0`:** Solved by `ColorEdit3` + `DragFloat([0, 100])` for `FieldType::Vec4`.
- **Dragging `Sun Dir` to `(0, 0, 0)`:** Ignored by `if (... && glm::length(sun_dir) > 1e-4f)`.
- **Trapped inside ImGui when pressing `F1`:** `F1` sits outside the keyboard-capture gate.
- **Shutdown order:** `editor.shutdown()` runs **before** `renderer.shutdown()` and `window.shutdown()` so `ImGui_ImplOpenGL3_Shutdown()` still has a live OpenGL context!
- **Headless smoke safety:** `if (!headless) editor.init(window);` keeps `--headless-smoke` lightweight and deterministic.

---

## 4. Putting It Together (`src/main.cpp` & Verification)

Lesson 12's `src/main.cpp` opens the full deferred sandbox (`Floor`, `Cube`, `Sphere`, `Torus`, plus a warm `KeyLight` `PointLightComponent`) with the live **`F1` Dear ImGui editor overlay** active. Try selecting `KeyLight` in the **Scene Hierarchy**, dragging its `Position` or `Color Intensity`, and toggling between `Final`, `G-Buffer`, `ESM`, `ESM Blur`, and `SSAO` in real time!

### Build & Run
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel --headless-smoke
./build/Tessel
```

### Automated Tests (`tests/test_main.cpp`)
- Verifies all 4 reflected engine components are registered in `TypeRegistry` and case-insensitive `MaterialLibrary` lookup works.
- `--headless-smoke` validates the full deferred pipeline and clean teardown with zero OpenGL errors.

---

## 5. Hands-On Exercises

1. **Add/Remove Component buttons in Inspector:** At the bottom of `draw_inspector()`, add a combo box allowing users to attach `PointLightComponent` or `BoxColliderComponent` to any selected entity live.
2. **Spawn / Delete Entity in Hierarchy:** Add `+ Spawn Sphere` and `Delete` buttons calling `world.create_entity()` / `world.destroy_entity()`.
3. **Expose `Exposure` slider:** Add `ImGui::SliderFloat("Exposure", &s.exposure, 0.05f, 2.0f)` to the Renderer panel and note it affects equirectangular HDR sky maps.

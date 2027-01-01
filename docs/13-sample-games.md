# Lesson 13 — Sample Games, Engine Integration, & Full Validation

- **Branch**: `tutorial-13-sample-games` (merged into `main`)
- **Previous**: [Lesson 12 — Dear ImGui Editor Overlay](12-imgui-editor.md)
- **Next**: [Lesson 14 — Advanced Reflection, Factories, & Serialization](14-advanced-reflection.md)
- **Prerequisites**: Lessons 00–12 (the complete Tessel engine!).

## Learning Objectives
1. Unify all 6 CMake libraries (`tessel_core`, `tessel_platform`, `tessel_render`, `tessel_engine`, `tessel_editor`, `tessel_samples`) behind a clean **`ISampleGame` / `SampleHost`** architecture.
2. Build **3 self-contained, asset-free procedural 3D games** exercising every engine subsystem built in Lessons 00–12.
3. Diagnose and prevent **real-world integration bugs** discovered while building actual games (stale context copies, collider sync order, transient light clearing, brick row-gap pinballing, and UI input gating).
4. Validate the entire engine automatically with a **29-test asset-free CTest suite**, an **OpenGL 4.1 Core `--headless-smoke` test**, and **GitHub Actions CI**.

---

## 1. The Complete Engine Architecture

Every library built across Lessons 00–13 snaps together into a strict acyclic dependency graph:

```text
                       +-------------------+
                       |      Tessel       |  (src/main.cpp: CLI flags -> SampleHost)
                       +---------+---------+
                                 |
                       +---------v---------+
                       |  tessel_samples   |  (ISampleGame, SampleHost, 3 games)
                       +----+---------+----+
                            |         |
            +---------------+         +---------------+
            v                                         v
  +-------------------+                     +-------------------+
  |   tessel_editor   |                     |   tessel_engine   |
  | (Dear ImGui F1)   |                     | (4 ECS components)|
  +---------+---------+                     +---------+---------+
            |                                         |
            +-------------------+---------------------+
                                v
                      +-------------------+
                      |   tessel_render   |  (Camera, Material, AssetManager,
                      |                   |   8-pass DeferredRenderer)
                      +---------+---------+
                                v
                      +-------------------+
                      |  tessel_platform  |  (GLFW Window, Input, Shader, Texture2D,
                      |                   |   Framebuffer, Mesh + ufbx, GL 4.1 Core)
                      +---------+---------+
                                v
                      +-------------------+
                      |    tessel_core    |  (Clock, Memory, StringId/Handle, EventBus,
                      |                   |   JobSystem, Profiler, SystemManager, ECS,
                      |                   |   Reflection, XML, StateStack, Collision, Audio)
                      +-------------------+
```

---

## 2. Host Architecture (`ISampleGame` & `SampleHost`)

### Step 2.1: `ISampleGame` & `SampleContext` (`include/tessel/samples/sample_game.hpp`)

Each game implements one concise interface:

```cpp
class ISampleGame {
public:
    virtual ~ISampleGame() = default;
    virtual std::string id() const = 0;
    virtual std::string name() const = 0;
    virtual std::string description() const = 0;
    virtual std::string controls_hint() const = 0;

    virtual void on_enter(SampleContext& ctx) = 0;
    virtual void on_update(f32 dt) = 0;
    virtual void on_draw(f32 /*dt*/) {}
    virtual void on_draw_hud() {}
    virtual void on_exit() {}
    virtual void reset_camera() {}
};
```

`SampleContext` bundles non-owning pointers to the host's subsystems (`world`, `assets`, `renderer`, `camera`, `input`, `events`, `window`) plus **per-frame live state** (`viewport_size`, `ui_captures_mouse`, `ui_captures_keyboard`).

**Critical C++ lifetime detail:** Each sample stores a **pointer `SampleContext* ctx_ = nullptr`**, *not* a by-value copy! If a game copied `SampleContext ctx_ = ctx;` inside `on_enter()`, then `ctx_.ui_captures_mouse`, `ctx_.ui_captures_keyboard`, and `ctx_.viewport_size` updated by `SampleHost` each frame would never be visible to the game! Every sample guards `if (!ctx_) return;` and resets `ctx_ = nullptr;` in `on_exit()`.

### Step 2.2: Member Destruction Order in `SampleHost` (`include/tessel/samples/sample_host.hpp`)

C++ destroys class members in **reverse declaration order**. Look at `SampleHost`'s member layout:

```cpp
Window window_;            // Constructed 1st, destroyed LAST (GLFW context outlives all!)
EventBus event_bus_;
Input input_;              // Detaches from window_ cleanly while window_ is alive
Clock clock_{1.0 / 60.0};
AssetManager assets_;
DeferredRenderer renderer_;
Camera camera_;
DebugCamera debug_camera_;
World world_;
EditorUI editor_ui_;
```

`SampleHost::shutdown()` also tears down explicitly in safe order: `active_sample->on_exit()` → `editor_ui_.shutdown()` → `world_.clear()` → `renderer_.shutdown()` → `assets_.shutdown()` → `window_.shutdown()`.

### Step 2.3: The Production Game Loop (`samples/sample_host.cpp`)

```cpp
while (!window_.should_close()) {
    input_.begin_frame();
    window_.poll_events();

    const f32 dt = clock_.tick();
    if (input_.consume_key_trigger(GLFW_KEY_F1)) editor_ui_.toggle_visible();
    if (!editor_ui_.wants_keyboard_capture()) handle_shortcuts();

    ctx_.viewport_size = Vec2{static_cast<f32>(window_.width()), static_cast<f32>(window_.height())};
    ctx_.ui_captures_mouse = editor_ui_.wants_mouse_capture();
    ctx_.ui_captures_keyboard = editor_ui_.wants_keyboard_capture();

    while (clock_.consume_fixed_step()) {
        const f32 fdt = clock_.fixed_dt();
        samples_[active_index_]->on_update(fdt);
        world_.update_all(fdt);
        renderer_.update_particles(fdt);
        input_.clear_triggers();
    }

    debug_camera_.update(camera_, input_, dt, !ctx_.ui_captures_mouse, !ctx_.ui_captures_keyboard);

    renderer_.begin_frame();
    samples_[active_index_]->on_draw(dt);
    world_.draw_all(dt);
    renderer_.render(camera_, assets_);

    editor_ui_.begin_frame();
    editor_ui_.draw(world_, renderer_, camera_, clock_.fps(), info, cb);
    editor_ui_.end_frame();

    window_.swap_buffers();
}
```

### Step 2.4: Command-Line Flags (`src/main.cpp`)
- `--sample <id>` — Launch directly into `arena` (`1`), `breakout` (`2`), or `gallery` (`3`).
- `--no-editor` — Start with the `F1` editor panels hidden (keeping the compact HUD visible).
- `--headless-smoke` — Run 3 invisible offscreen deferred frames for **every** sample game, check `check_gl_errors()` and `draw_calls_meshes() > 0`, and exit `0`/`1`.

---

## 3. Walkthrough of the Three Sample Games

### 3.1 Gravity Arena (`samples/arena_dodger.cpp`)

**Demonstrates:** Multi-light deferred shading, ESM shadows, SSAO, radial gravity math, circle-vs-circle push-out, `EventBus` scoring (`SampleScoreEvent`), and additive particle bursts.

- **Arena setup:** `36×36` checkerboard floor, 4 perimeter walls, spinning central `VortexCore` + `AccretionRing` torus (`PointLightComponent`), **8 shadow-casting stone pillars**, player sphere (`PointLightComponent`), 3 orbiting + 1 chaser red hazard cubes, and a bobbing collectible gold orb.
- **Gravity & controls:** Applies a capped radial pull toward the origin (`min(6.5f, 22.0f / (dist_center + 1.5f))`). Holding `WASD`/Arrows moves (`11.0 u/s`); pressing `Space` triggers a `0.22s` dash at `2.5×` speed (`1.1s` cooldown) with a cyan burst.
- **Input gating:** Movement and dash check `!ctx_->ui_captures_keyboard && !ctx_->input->is_mouse_down(GLFW_MOUSE_BUTTON_RIGHT)` so free-fly camera flight or typing in the Inspector never kills the player!
- **Damage & blink feedback:** Hits trigger `1.6s` invulnerability, blink between `"PlayerBlink"` and `"PlayerCyan"`, reset `streak_`, and emit a 28-particle red burst.

### 3.2 3D Deferred Breakout (`samples/brick_breaker.cpp`)

**Demonstrates:** Specular walls, dynamic ECS entity destruction (`world->destroy_entity()`) & wave respawning, AABB collision + penetration-axis separation, and a moving energy ball carrying a live `PointLightComponent`.

- **Board geometry:** `half_width_ = 10.5`, `top_z_ = -11.0`, `paddle_z_ = 9.5`, `ball_radius_ = 0.35` (diameter `0.70`), and a **4×8 grid of bricks** (`brick_w = 2.15`, `brick_d = 0.85`, `gap_x = 0.28`, **`gap_z = 0.75`**).
- **2-HP top row:** Row `0` spawns with `hp = 2`; its first hit swaps its material to `"BrickAmber"` instead of destroying it.
- **Minimum-penetration separation (`ox < oz`):** On any ball-vs-brick hit, we compute overlap along `X` and `Z`, flip the velocity component on the **shallowest** penetration axis, and push the ball **strictly outside** the brick (`+0.01f` margin) so a 2-HP brick never double-hits on consecutive frames!
- **Why `gap_z = 0.75 > 2 * ball_radius_ (0.70)`?** Earlier during testing, a narrower gap trapped the ball bouncing back and forth between two adjacent rows. Sizing the row gap strictly wider than the ball diameter guarantees the ball passes cleanly between rows.

### 3.3 3D Raycast Gallery (`samples/ray_pick_shooter.cpp`)

**Demonstrates:** Timed 45-second shooting range, `Ray::from_screen()` unprojection, **rotated `OBB` ray picking** (`Ray::intersect_obb()`), combo/accuracy tracking, and transient impact flash point lights.

- **Two classic engine bugs caught and fixed here:**
  1. **Sync colliders *after* animation, *before* ray-picking:** Each frame animates target position + X/Y rotation, immediately calls `col->on_update(0.0f)` to rebuild `world_obb`, and *only then* checks `shoot_at_cursor()`. Otherwise, clicking the *visible* edge of a spinning cube misses its stale previous-frame OBB!
  2. **Submit transient lights inside `on_draw(dt)`, never `on_update(dt)`:** `SampleHost` calls `renderer_.begin_frame()` (which clears `point_lights_`) *between* `on_update()` and `on_draw()`. Submitting impact flash lights inside `on_update()` silently erased every flash before rendering! Moving flash submission into `RayPickShooterSample::on_draw(dt)` fixed them immediately.

---

## 4. Verification: 29-Test CTest Suite, Smoke Test, & CI

Lesson 13 consolidates every subsystem test from Lessons 00–13 into a single **29-test asset-free suite** in `tests/test_main.cpp`:

| Category | Tests |
| :--- | :--- |
| **Memory & Timing** | `linear_allocator_alignment_and_rewind`, `linear_allocator_oom_and_reset`, `pool_allocator_reuse_and_paging`, `object_pool_lifecycle_and_leaks`, `clock_clamping` |
| **IDs, Events, Jobs, Profiling** | `string_id_constexpr_and_interning`, `handle_pool`, `event_bus`, `event_bus_lifetime`, `job_system`, `profiler_scopes`, `system_manager`, `system_manager_duplicate` |
| **ECS, Reflection, XML, States** | `ecs_component_lifecycle_and_removal`, `ecs_spawn_during_update`, `ecs_queries_and_prefabs`, `reflection`, `xml_roundtrip`, `state_stack_lifecycle_and_transparency`, `state_stack_deferred_self_transition` |
| **Math, Mesh, Input, Audio** | `camera_degenerate_axes`, `collision`, `mesh_winding_and_bounds`, `input_edge_consumption`, `audio_headless_safety` |
| **Sample Games** | `brick_breaker_2hp_separation`, `ray_pick_shooter_aim_and_hit`, `arena_dodger_gameplay`, `sample_games_headless` |

### Build & Run Everything
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel --headless-smoke
./build/Tessel
```

### Continuous Integration (`.github/workflows/ci.yml`)
On `main`, GitHub Actions runs on `ubuntu-latest` (1× free-tier minute multiplier) using `actions/checkout@v7` and `actions/cache@v6` (SHA-256 Git repository compatible) to cache `build/_deps`, configure CMake Release (`-DGLFW_BUILD_WAYLAND=OFF`), compile with zero warnings, and run `ctest --output-on-failure -V`.

---

## 5. Key Takeaways From Building the Full Engine

1. **Test every layer independently:** Separating `tessel_core` from OpenGL let us catch allocator overflows, event UAFs, nested job deadlocks, and SAT OBB bugs in milliseconds on every push.
2. **Never copy mutable host context structs:** Pass live pointers (`SampleContext*`) and clear them in `on_exit()`.
3. **Order frame phases explicitly:** Poll events → fixed-step `on_update` + collider sync + `flush_destroyed` + `clear_triggers` → `begin_frame()` → `on_draw()` (submit meshes & transient lights) → `render()` → ImGui overlay → `swap_buffers()`.
4. **Keep platform portability simple:** Targeting OpenGL 4.1 Core without compute shaders gave us one codebase that builds cleanly on macOS, Linux, and Windows.

---

## 6. Hands-On Exercises

1. **Build a 4th sample game:** Subclass `ISampleGame` (e.g. a 3D obstacle runner, pinball table, or procedural voxel explorer), add its `.cpp` to `tessel_samples` in `CMakeLists.txt`, register it in `SampleHost::init()`, and watch `--headless-smoke` test it automatically!
2. **High-score persistence:** Use `tinyxml2` (already linked into `tessel_core`!) to save and load best scores per sample ID in a local XML file.
3. **Audio feedback hooks:** Wire `AudioSystem` into `EventBus` subscribing to `SampleScoreEvent` to trigger a synthesized sound effect whenever the player scores.

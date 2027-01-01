# Lesson 15 — Script Runtime & Lua 5.4 Scripting

- **Branch**: `tutorial-15-lua-scripting`
- **Previous**: [Lesson 14 — Advanced Reflection, Factories, & Serialization](14-advanced-reflection.md)
- **Next**: [Lesson 16 — Python 3 Scripting & Cross-Language Parity](16-python-scripting.md)
- **Prerequisites**: Lesson 14 (`TypeRegistry` v2), basic C stack mental model, familiarity with Lua tables & metatables.

## Learning Objectives
1. Design a **language-agnostic scripting layer** (`IScriptBackend`, `ScriptManager`, `ScriptComponent`, `ScriptStateStore`) so multiple languages plug in with zero ECS changes.
2. Embed **Lua 5.4.7** directly via the C API (no wrapper template bloat, zero external system packages).
3. Drive **automatic component binding** through **one single Lua metatable** (`tessel.Component`) backed by `TypeRegistry` v2.
4. Defend against **dangling entity pointers, infinite loops, and unsafe standard libraries** (`io`, `os`, `package`, `debug`).
5. Build a **modular, live hot-reloadable (`F10`) 3D sample game** written in Lua (`scripts/lua/`).

---

## 1. Architecture: One Contract, Multiple Languages

Lesson 15 introduces the `tessel_script` static library sitting beside `tessel_engine` and `tessel_editor`:

```text
+-------------------------------------------------------------------+
|  tessel_samples  (LuaSampleGame + SampleHost)                     |
+--------------------+--------------------+-------------------------+
                     |                    |
                     v                    v
            +----------------+   +------------------------+
            | tessel_script  |   |     tessel_editor      |
            | ScriptManager  |   | (F10 Reload callback)  |
            | ScriptComponent|   +------------------------+
            | IScriptBackend |
            |   └── Lua 5.4  |  <-- Lesson 16 adds Python 3 here!
            +--------+-------+
                     |
                     v
            +----------------+
            | tessel_engine  |  <-- TypeRegistry v2 (fields, methods, factories)
            +----------------+
```

**Why raw Lua 5.4 C API?**
- Lua itself is ~30 tiny C files compiled straight into `lua_core` via `FetchContent`.
- Teaching the real Lua stack and metatables gives you total control over sandboxing, instruction-count hooks, userdata destructors (`__gc`), and clean error tracebacks.
- **Zero header leakage:** `include/tessel/script/lua_backend.hpp` uses Pimpl — no `<lua.hpp>` ever enters engine or game headers!

---

## 2. Step-by-Step Implementation

### Step 2.1: Language-Agnostic Interfaces (`include/tessel/script/`)

- **`script_backend.hpp`** defines:
  - `ScriptLanguage { Lua, Python }` (registered in `TypeRegistry` as an enum!).
  - `ScriptError { script_name, line, message }`.
  - `ScriptEvent { name, number_value, string_value }` — published over `EventBus` so C++, Lua, and Python can communicate seamlessly!
  - `ScriptStateStore` — simple key/value store for sharing HUD counters (`score`, `lives`, `streak`) with C++ hosts and unit tests.
  - `ScriptHostContext` — non-owning pointers (`World*`, `EventBus*`, `Input*`, `DeferredRenderer*`, `AssetManager*`, `ComponentContext*`, `ScriptStateStore*`, `ScriptManager*`).
  - `IScriptBackend` — uniform lifecycle interface (`init`, `shutdown`, `create_from_file`, `create_from_string`, `destroy_instance`, `reload_instance`, `call_init`, `call_update`, `call_draw`, `call_shutdown`, `eval`).
- **`script_manager.cpp`** owns registered backends, tracks file modification times (`std::filesystem::last_write_time`) for `poll_hot_reload()`, handles `reload_all_files()` (`F10`), and resolves relative paths against `TESSEL_DEFAULT_SCRIPTS_DIR`.
- **`script_component.cpp`** is a normal ECS `Component` registered in `TypeRegistry` (`ScriptPath`, `Language` enum, `AutoReload`, read-only `LastError`, method `reload()`, and factory pulling `ScriptManager*` from `ComponentContext`).

### Step 2.2: Understanding the Lua Virtual Stack

Every C ↔ Lua call communicates through a virtual stack indexed from `1` (bottom) or `-1` (top):

```text
  Lua calls:  tc:translate(Vec3(1, 2, 3))
  Stack inside C closure:
    [ 1 ]  LuaComponentRef  ("TransformComponent", entity #7)
    [ 2 ]  Vec3             (1.0, 2.0, 3.0)
    top = 2  -->  argc = top - 1 = 1
    upvalue(1) = "TransformComponent"
    upvalue(2) = "translate"
```

### Step 2.3: Safe Handle Userdata (Zero Use-After-Free)

Lua **never** holds raw `Entity*` or `Component*` pointers. Instead, userdata stores lightweight IDs:

```cpp
struct LuaEntityRef { u32 entity_id = 0; };
struct LuaComponentRef { u32 entity_id = 0; std::string type_name; };
```

Every access resolves live via `world->find_by_id(entity_id)`. If another script destroys that entity and flushes the world, touching the stale Lua handle raises a **clean Lua error** instead of corrupting memory!

And because `LuaComponentRef` holds a `std::string`, we construct it with placement `new` and explicitly invoke `ref->~LuaComponentRef()` inside the `"tessel.Component"` **`__gc`** metamethod.

### Step 2.4: One Metatable Drives Every Reflected Component

Instead of writing per-component binding files, `"tessel.Component"` queries `TypeRegistry::instance()` dynamically:

```text
  Lua reads:  comp.Position          Lua calls:  comp:translate(v)
       │                                  │
       ▼                                  ▼
  __index(comp, key)                 __index(comp, key)
       │                                  │
       ├── info->find_field(key)?         ├── info->find_method(key)?
       │     YES -> push FieldValue       │     YES -> push C closure
       │            (Enum as string!)     │            capturing (type, method)
       └── else nil                       └── invokes MethodInfo::invoker()

  Lua writes: comp.Position = v
       │
       ▼
  __newindex(comp, key, v)
       ├── info->find_field(key)?
       ├── check !field->attrs.read_only
       └── lua_to_field_value -> field->setter(comp, val)
```

Register a new C++ component in `TypeRegistry` tomorrow, and Lua can immediately call `entity:add_component("MyComp")`, read/write its fields, and invoke its methods!

### Step 2.5: Sandboxing, Per-Instance `_ENV`, & Instruction Limit

1. **Restricted stdlibs:** Only `base`, `math`, `string`, `table`, and `utf8` are opened. `io`, `os`, `package`, `debug`, `dofile`, `loadfile`, `load`, and `collectgarbage` are excluded (`debug.traceback` is saved privately in the C registry for error reporting).
2. **Per-instance `_ENV`:** In Lua 5.4, a chunk's first upvalue is `_ENV`. Setting `_ENV` to a fresh table whose metatable `__index` points to the shared sandbox lets 10 different entities each define their own `local` state and `on_update(entity, dt)` without overwriting one another!
3. **Runaway-loop protection:** Before every `lua_pcall`, we arm `lua_sethook(L, timeout_hook, LUA_MASKCOUNT, max_instructions)` (default `2,000,000`) and disarm it immediately afterward. An accidental `while true do end` aborts cleanly with a `ScriptError`.
4. **Automatic event unsubscription:** Every `tessel.events.on(name, fn)` stores both its `EventBus::Subscription` and its `luaL_ref` handle on the active `LuaInstance`. Destroying or reloading the instance automatically resets the subscription and calls `luaL_unref`!

### Step 2.6: Safe Member Destruction Order in `SampleHost`

In `include/tessel/samples/sample_host.hpp`, `ScriptManager` **must** be declared **before** `World`:

```cpp
ComponentContext comp_ctx_;
ScriptStateStore script_state_;
ScriptManager script_manager_;  // Destroyed AFTER world_
World world_;                   // Calls ScriptComponent::on_shutdown() first!
```

And `SampleHost::shutdown()` explicitly calls `world_.clear()` before `script_manager_.shutdown_all()`.

---

## 3. Sample Game: Lua Orbital Collector (`scripts/lua/`)

Key **`4`** (or `--sample lua`) launches a full 3D arcade game implemented in three modular Lua scripts inside `scripts/lua/`:

- **`scripts/lua/game_controller.lua`** — Spawns the arena, central glowing torus beacon, player sphere, 4 orbiting hazard sentinels, and collectible gold orb; handles scoring, streaks, lives, invulnerability, and additive particle bursts.
- **`scripts/lua/player_controller.lua`** — Reads `tessel.input` (`WASD`/Arrows + `Space` dash), clamps to arena walls, and shifts `PointLightComponent.Color` & `Radius` during dash.
- **`scripts/lua/orbit_sentinel.lua`** — Drives each sentinel cube in orbit using `TransformComponent.Position` and `tc:rotate_euler(...)`.
- **`scripts/lua/README.md`** — Concise walkthrough and hot-reload instructions.

`samples/lua_sample_game.cpp` is a thin ~85-line C++ shell that configures lighting/camera, attaches `lua/game_controller.lua` to a single entity, bridges `ScriptEvent("lua_score")` → `SampleScoreEvent`, and renders the HUD from `ScriptStateStore`.

---

## 4. Pitfalls & Edge Cases Avoided

- **The `Vec3` value-copy trap:** Reading `tc.Position` returns a **copied** `Vec3` userdata. Writing `tc.Position.x = 5` mutates a temporary copy — Lua scripts assign `tc.Position = Vec3(...)` or call `tc:translate(...)`.
- **Leaking `std::string` inside Lua userdata:** Solved with placement `new` + explicit `~LuaComponentRef()` in `__gc`.
- **Global `on_update` collisions:** Solved by isolating each script instance inside its own Lua 5.4 `_ENV` upvalue table.
- **Hot-reload losing live scene on syntax error:** `reload_instance()` compiles and executes into a **brand-new** `_ENV` table first; if loading fails, the old `_ENV` is restored!
- **Dangling event callbacks after reload:** `release_instance_subs()` unsubscribes old `EventBus` listeners before executing the new script version.

---

## 5. Verification

### Build & Run Tests
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel --sample lua
```

### New Automated Tests (`tests/script/script_manager.cpp`, `tests/script/lua_backend.cpp`, `tests/samples/lua_sample_game.cpp`)
- `script.manager` — `DetectLanguageCaseInsensitiveAndFallback`, `ResolveScriptPathRelativeAndAbsolute`, `ScriptComponentXmlRoundtripPreservesEnumAndSkipsLastError`, `InvalidAndWrongLanguageHandlesRejectedCleanly`.
- `script.lua` — 17 focused single-behavior tests covering reflection fields/methods, read-only enforcement, `on_init`/`on_update`/`on_draw`/`on_shutdown`, hot-reload & atomic rollback, dangling handles, self-removal during `on_update` and event callbacks, sandbox isolation, instruction-limit hook & nested emits, `Vec2`/`Vec3`/`Vec4` math & divide-by-zero, numeric bounds, `tessel.input`, events & auto-unsubscribe, disk hot-reload, and 50-entity/200-error stress.
- `samples.lua` — `LuaOrbitalCollectorSpawnsTicksAndScores`.

---

## 6. Hands-On Exercises

1. **Add a power-up script:** Create `scripts/lua/speed_boost.lua` that spawns a cyan octahedron/sphere granting 5 seconds of faster movement when collected.
2. **Add `Vec3:cross(other)`:** Extend `MT_VEC3`'s `__index` in `src/script/lua_backend.cpp` to expose `glm::cross`.
3. **Automatic disk hot-reload:** Call `script_manager_.poll_hot_reload()` once per second inside `SampleHost::run()` so saving a `.lua` file updates the game immediately without even pressing `F10`!

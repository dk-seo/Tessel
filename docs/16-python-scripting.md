# Lesson 16 — Python 3 Scripting, Editor Console, & Cross-Language Parity

- **Branch**: `tutorial-16-python-scripting` (fast-forwarded into `main`)
- **Previous**: [Lesson 15 — Script Runtime & Lua 5.4 Scripting](15-lua-scripting.md)
- **Prerequisites**: Lesson 14 (`TypeRegistry` v2), Lesson 15 (`IScriptBackend`, `ScriptManager`, `ScriptComponent`), Python 3 basics.

## Learning Objectives
1. Embed **Python 3** via **`pybind11` v2.13.6** (`PYBIND11_EMBEDDED_MODULE`) behind the exact same `IScriptBackend` contract built in Lesson 15.
2. Understand **CPython vs. Lua** embedding trade-offs (footprint, single-interpreter lifetime, GIL, exception handling, and `sys.modules` reload traps).
3. Mirror Lua's automatic reflection metatable with a Pythonic **`PyComponentProxy`** (`__getattr__`, `__setattr__`, and `__dir__`!).
4. Build a **modular, hot-reloadable (`F10`) Python 3 sample game** (`scripts/python/Cyber Grid`).
5. Add a live **Editor Script Console** (Lua & Python REPL) and prove **cross-language interop** with Lua and Python running side-by-side in the same `World`.

---

## 1. Lua 5.4 vs. Python 3 as Embedded Game Engines

| Dimension | Lua 5.4 (`LuaBackend`) | Python 3 (`PythonBackend`) |
| :--- | :--- | :--- |
| **Runtime Footprint** | Tiny (~30 C files, < 300 KB compiled) | Full CPython runtime (system/framework library) |
| **Multiple VMs** | Trivial (`luaL_newstate()` per host/test) | **Single process-lifetime interpreter** (re-init breaks C modules!) |
| **Isolation Model** | Fresh `_ENV` table per script instance | Fresh `py::dict` globals per script instance |
| **Runaway-Loop Guard** | `lua_sethook` instruction counter | Exceptions / external watchdog (CPython lacks a built-in instruction limit) |
| **Reflection Bridge** | `"tessel.Component"` `__index` / `__newindex` | `PyComponentProxy` `__getattr__` / `__setattr__` / `__dir__` |
| **Error Boundary** | `lua_pcall` + `debug.traceback` | `try/catch (const py::error_already_set&)` |
| **Best Fit** | Hot-loop gameplay, tight sandboxing, consoles | Rapid prototyping, tooling, editor automation, rich ecosystem |

---

## 2. Step-by-Step Implementation

### Step 2.1: Optional CMake Integration & CI Enforcement

`CMakeLists.txt` exposes two clean options:
- `TESSEL_ENABLE_PYTHON` (default `ON`): discovers `Python3 COMPONENTS Interpreter Development.Embed` and fetches `pybind11` v2.13.6.
- `TESSEL_REQUIRE_PYTHON` (default `OFF`, set **`ON`** in `.github/workflows/ci.yml`): guarantees CI builds and tests **both** scripting backends on every push!

When enabled, `tessel_script` compiles `src/script/python_backend.cpp`, links `pybind11::embed` **privately**, and defines `TESSEL_HAS_PYTHON=1` publicly. On macOS, CMake sets `BUILD_RPATH` automatically so `Tessel` and `tessel_tests` locate `Python3.framework` cleanly at runtime.

### Step 2.2: Process-Lifetime Interpreter Singleton

Unlike Lua, CPython cannot reliably destroy and recreate embedded C extension modules (`PYBIND11_EMBEDDED_MODULE`) across multiple `PythonBackend` instances inside a single test executable.

We solve this cleanly with a process-lifetime singleton inside `src/script/python_backend.cpp`:

```cpp
void ensure_python_interpreter() {
    static py::scoped_interpreter interpreter{};
    (void)interpreter;
}
```

Each `PythonBackend` tracks its own `instances` map and releases every `py::dict` and `py::function` inside `PythonBackend::shutdown()`, well before `main()` exits and static teardown runs. An RAII **`ActiveScope`** guard binds `g_active_py_impl` around every Python call so the shared `tessel` module always routes to the calling backend's `World`, `EventBus`, and `ScriptStateStore`!

### Step 2.3: Automatic Reflection Proxy (`PyComponentProxy`)

Just like Lua's metatable, `PyComponentProxy` stores **no raw pointers** — only `{ u32 entity_id, std::string type_name }` — and resolves live against `World` and `TypeRegistry`:

```python
tc = entity.get_component("TransformComponent")
tc.Position = tessel.Vec3(1.0, 2.0, 3.0)   # __setattr__ -> FieldInfo::setter
tc.translate(tessel.Vec3(0.0, 5.0, 0.0))   # __getattr__ -> MethodInfo::invoker
dir(tc)                                    # __dir__     -> ['Position', 'Scale', 'Rotation', 'world_matrix', ...]
```

Read-only fields raise `AttributeError`, mismatched types raise `TypeError`, and destroyed entities raise `RuntimeError` — every exception is caught by `py::error_already_set` and recorded into `ScriptError` without crashing the frame loop.

### Step 2.4: Hot-Reload Without `sys.modules` Cache Traps

If you used Python's `importlib.reload()` with module names, relative paths and stale references quickly desync. Instead, `PythonBackend::reload_instance()` executes the updated source text with **`py::exec(new_source, fresh_globals)`** into a brand-new `py::dict`:
1. Unsubscribes old `EventBus` listeners (`release_instance_subs()`).
2. Compiles/executes `new_source` into `fresh_globals` (if it throws, restores `old_globals` so the entity keeps running!).
3. Invokes `on_init(entity)`.

### Step 2.5: Editor Script Console Panel (`src/editor/editor_ui.cpp`)

To keep `tessel_editor` decoupled from `tessel_script`, we pass a single callback in `EditorCallbacks`:

```cpp
std::function<std::pair<bool, std::string>(int lang_idx, const std::string& code)> on_eval_script;
```

Inside the **`F1`** editor overlay, the new **Script Console** panel lets you switch live between **Lua** and **Python**, evaluate expressions or statements against the running `World`, inspect return values/errors, and click **Reload Scripts (`F10`)**.

---

## 3. Sample Game: Python Cyber Grid (`scripts/python/`)

Key **`5`** (or `--sample python`) launches a complete 3D arcade game implemented across three Python modules inside `scripts/python/`:

- **`scripts/python/game_controller.py`** — Spawns the neon grid arena, central rotating pylon, glowing player sphere, 4 sweeping patrol drones, and respawning golden data crystals. Tracks score, wave progression, lives, invulnerability, and additive particle bursts.
- **`scripts/python/player_controller.py`** — Reads `tessel.input` (`WASD`/Arrows + `Space` phase dash), updates `TransformComponent.Position` and `PointLightComponent` via Python attributes.
- **`scripts/python/patrol_drone.py`** — Sweeps drones horizontally across assigned Z lanes, speeds up with each wave, calls `tc.rotate_euler(...)`, and pulses light radius.
- **`scripts/python/README.md`** — Concise walkthrough, `F10` hot-reload guide, and `dir()` introspection snippet.

---

## 4. Cross-Language Interop (Lua + Python in One `World`)

Because **both** backends bind the exact same `TypeRegistry` v2 and publish the exact same `ScriptEvent` over `EventBus`, entities scripted in **different languages** cooperate natively:

```text
  Entity "LuaSender"  (Lua 5.4)            Entity "PyReceiver" (Python 3)
  ──────────────────────────────           ────────────────────────────────
  tc:translate(Vec3(1, 0, 0))              tessel.events.on("boost", handle)
  tessel.events.emit("boost", 2.5, "...") ────► tc.translate(Vec3(0, 2.5, 0))
```

No Lua-to-Python bridge code exists anywhere — `EventBus` + `TypeRegistry` decouple them completely!

---

## 5. Pitfalls & Edge Cases Avoided

- **Re-initializing CPython across unit tests:** Solved with a process-lifetime `py::scoped_interpreter` singleton while resetting per-backend instances cleanly in `shutdown()`.
- **Holding `py::function` past interpreter exit:** `release_instance_subs()` clears every subscription's `py::function` inside `shutdown()`, which runs before `main()` exits.
- **`pybind11` headers leaking into game/editor code:** `python_backend.hpp` uses Pimpl so only `src/script/python_backend.cpp` includes `<pybind11/embed.h>`.
- **Zero-crash syntax/runtime errors:** Every `py::exec` / `py::eval` / callback runs inside `try/catch (const py::error_already_set&)`.
- **Stale `sys.modules` on hot-reload:** Executing into a fresh `py::dict` avoids module cache collisions across entities and reloads.

---

## 6. Verification

### Build & Run Tests
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DTESSEL_REQUIRE_PYTHON=ON
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel --sample python
```

### New Automated Tests (Modular TDD Suites)
Run individually with `ctest --test-dir build -R 'script\.python|script\.interop|samples\.python' --output-on-failure`:

- **`tests/script/python_backend.cpp`** (`script.python` — 13 tests):
  - `ReflectedFieldsMethodsAndDirIntrospection`, `ReadOnlyFieldWriteRaisesAttributeError`, `LifecycleHooksIncludingOnDrawAndShutdown`, `HotReloadReplacesBehavior`, `FailedHotReloadRollbackPreservesUpdateAndEvents`, `DanglingEntityAndStaleDirRaiseRuntimeError`, `SelfRemovalDuringUpdate`, `SelfRemovalInsideEventCallback`, `EvalSingleExecutionGuaranteeAndReplPersistence`, `BoolRejectedForNumericFieldsAndBoundsValidation`, `Vec2Vec3Vec4ArithmeticAndZeroDivisionError`, `InputPollingAndUiKeyboardCapture`, `MultiEntityIsolationAndSyntaxErrorStress`
- **`tests/script/cross_language.cpp`** (`script.interop` — 4 tests):
  - `LuaAndPythonEventBusInterop`, `SharedNumericHandleIdDoesNotCollideAcrossBackends`, `RuntimeErrorIsolationBetweenLuaAndPython`, `LuaAttachesPythonScriptOnSpawnedEntity`
- **`tests/samples/python_sample_game.cpp`** (`samples.python` — 1 test):
  - `PythonCyberGridSpawnsTicksAndScores`

---

## 7. Hands-On Exercises

1. **Add a Python `ScriptComponent` to `ArenaDodgerSample`:** Attach a small `.py` script that orbits a bonus light around the vortex beacon.
2. **Add an Inspector `"Open Script"` / `"Reload"` button:** When a `ScriptComponent` is selected in `EditorUI`, show a one-click `Reload Script` button invoking its reflected `reload()` method!
3. **Add `tessel.world.load_scene(path)` / `save_scene(path)`:** Expose Lesson 14's reflection-driven `xml_loader::serialize_world` and `deserialize_world` to both Lua and Python for one-line scripted scene save/load!

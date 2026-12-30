# Lesson 05 — Reflection, XML Serialization, & Game State Machine

- **Branch**: `tutorial-05-reflection-serialization-state`
- **Previous**: [Lesson 04 — Components, ECS Queries, & Prefabs](04-components-and-ecs.md)
- **Next**: [Lesson 06 — 3D Collision, Ray Picking, & Audio](06-collision-and-audio.md)

## Learning Objectives
1. Build runtime **Reflection** (`TypeRegistry` + `FieldInfo`) using `std::variant` so serialization and editor UI share one schema.
2. Save and load multi-root scene XML with **`tinyxml2`** (`xml_loader.hpp/.cpp`).
3. Manage game flow (Title → Playing → Pause Overlay → Game Over) with a **deferred-transition `StateStack`**.

## Deferred Game State Stack (`state_machine.hpp/.cpp`)
Directly mutating a state stack inside `on_update()` (e.g., a menu calling `pop()` or `replace()` on itself) invalidates the active pointer or frame loop. Tessel queues all `Push`, `Pop`, `Replace`, and `Clear` requests into `pending_` and drains them safely in `apply_pending()`:

```text
Push(Overlay) over Menu:
  Menu::on_pause()  ->  Overlay::on_enter()

Update (top-to-bottom until !transparent_update()):
  Overlay::on_update(dt)   [stops if !transparent_update()]

Draw (bottom-to-top starting from lowest transparent_draw()):
  Menu::on_draw(dt) -> Overlay::on_draw(dt)

Replace(Game) over Overlay (with Menu below):
  Overlay::on_exit() -> Game::on_enter()   [Menu is NOT spuriously resumed!]
```

Notice `apply_pending()` swaps `pending_` into a local batch inside a `while (!pending_.empty())` loop, so states that trigger *another* transition inside `on_enter()` or `on_exit()` remain completely safe.

## Key Files
- `include/tessel/core/reflection.hpp` & `src/core/reflection.cpp` — `FieldValue` variant, `FieldInfo`, `TypeInfo`, `TypeRegistry`.
- `include/tessel/core/xml_loader.hpp` & `src/core/xml_loader.cpp` — `SceneData`, `EntityData`, `ComponentData`, `load_scene_xml`, `save_scene_xml`.
- `include/tessel/core/state_machine.hpp` & `src/core/state_machine.cpp` — `IGameState` and `StateStack`.
- `tests/test_main.cpp` — Adds `reflection`, `xml_roundtrip`, `state_stack_lifecycle_and_transparency`, and `state_stack_deferred_self_transition`.

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel
```

## Exercises
1. Drive `xml_loader::save_scene_xml()` directly from `TypeRegistry` fields so newly registered components serialize automatically.
2. Add a fade-in/fade-out `TransitionState` with `transparent_draw() == true` that replaces the underlying state halfway through the fade.

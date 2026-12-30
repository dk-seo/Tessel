# Lesson 04 — Component Architecture, ECS Queries, & Prefabs

- **Branch**: `tutorial-04-components-and-ecs`
- **Previous**: [Lesson 03 — EventBus, JobSystem, Profiler, & SystemManager](03-events-jobs-systems.md)
- **Next**: [Lesson 05 — Reflection, XML Serialization, & Game State Machine](05-reflection-serialization-state.md)

## Learning Objectives
1. Compose game objects from reusable **`Component`**s attached to an **`Entity`** (composition over deep inheritance).
2. Manage component lifecycle cleanly: `on_init`, `on_update`, `on_draw`, reverse-order `on_shutdown`, safe duplicate replacement, and `remove_component<T>()`.
3. Prevent iterator invalidation when entities spawn mid-frame using **index-based snapshots** and **deferred destruction**.
4. Query active entities matching arbitrary component sets with variadic **`World::each<CompTs...>()`**.
5. Stamp out reusable entity archetypes using **`PrefabRegistry`**.

## Component Ownership & Lifecycle
```text
Entity
├── components_: vector<unique_ptr<Component>>   (deterministic init & reverse shutdown order)
└── typed_map_:  unordered_map<type_index, Component*>  (O(1) get_component<T>() / has_component<T>())
```
- Adding a component of a type that already exists shuts down and replaces the old instance in place — preventing ghost components and leaks.
- `remove_component<T>()` erases from both `typed_map_` and `components_` after invoking `on_shutdown()`.
- `World::clear()` and `Entity::shutdown_components()` tear down components in **reverse attachment order** so dependent components shut down before the data they reference (e.g., `MeshRenderer` before `Transform`).

## Why Index-Based Iteration in `World::update_all()` and `World::each()`?
If a component spawns a new entity inside `on_update()`, `std::vector::push_back` may reallocate `entities_`, immediately invalidating range-for iterators. Snapshotting `count = entities_.size()` and looping by index avoids undefined behavior cleanly.

## Archetypes / Prefabs (`PrefabRegistry`)
```cpp
prefabs.register_prefab("Enemy", [](tessel::Entity& e) {
    e.add_component<HealthComp>(100);
    e.add_component<AIComp>();
});
Entity* bot = prefabs.instantiate(world, "Enemy", "Bot_01", "Hostile");
```

## Key Files
- `include/tessel/core/ecs.hpp` & `src/core/ecs.cpp` — `Component`, `Entity`, `World`, and `PrefabRegistry`.
- `src/main.cpp` — Registers an archetype prefab, spawns entities, queries via `World::each<...>()`, and demonstrates deferred destruction.
- `tests/test_main.cpp` — Adds `ecs_component_lifecycle_and_removal`, `ecs_spawn_during_update`, and `ecs_queries_and_prefabs`.

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel
```

## Exercises
1. Store `World::each<T>()` results backed by an `ObjectPool<T>` (from Lesson 01) for contiguous cache-friendly iteration.
2. Add a `parent_id` field to `Entity` to build a scene transform hierarchy.

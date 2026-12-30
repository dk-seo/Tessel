# Lesson 03 — EventBus, JobSystem, Profiler, & SystemManager

- **Branch**: `tutorial-03-events-jobs-systems`
- **Previous**: [Lesson 02 — StringId & Generational Handles](02-string-id-and-handles.md)
- **Next**: [Lesson 04 — Components, ECS Queries, & Prefabs](04-components-and-ecs.md)

## Learning Objectives
1. Decouple subsystems with a **lifetime-safe RAII `EventBus`** using `std::shared_ptr` + `std::weak_ptr`.
2. Parallelize CPU workloads with a worker-thread **`JobSystem`** and `parallel_for()`.
3. Measure per-pass timings using an RAII **`Profiler`** (`TESSEL_PROFILE_SCOPE`).
4. Order engine startup and reverse shutdown via **Kahn's topological sort** (`SystemManager`).

## Pitfalls Avoided

### Lifetime-Safe EventBus (`event_bus.hpp`)
Capturing a raw `this` pointer inside an RAII `Subscription` causes a **use-after-free crash** if the `EventBus` is destroyed before a `Subscription`. Storing `listeners_` in a `std::shared_ptr` and capturing a `std::weak_ptr` eliminates the crash completely. Snapshotting the listener list inside `publish()` also makes unsubscribing inside a callback safe.

### Topological SystemManager (`system_manager.hpp/.cpp`)
```text
Renderer --depends on--> Platform
Audio    --independent
Init order:     [Platform, Audio, Renderer]
Shutdown order: [Renderer, Audio, Platform]
```
Duplicate `add_system<T>()` calls check `emplace()` insertion so `registration_order_` never duplicates entries (which would cause false cycle detection in Kahn's algorithm).

## Key Files
- `include/tessel/core/event_bus.hpp` — Type-indexed publish/subscribe bus with RAII `Subscription`.
- `include/tessel/core/job_system.hpp` & `src/core/job_system.cpp` — Worker pool with `enqueue()` and `parallel_for()`.
- `include/tessel/core/profiler.hpp` & `src/core/profiler.cpp` — `Profiler` singleton and `TESSEL_PROFILE_SCOPE`.
- `include/tessel/core/system_manager.hpp` & `src/core/system_manager.cpp` — Dependency graph & lifecycle runner.
- `tests/test_main.cpp` — Adds `event_bus`, `event_bus_lifetime`, `job_system`, `profiler_scopes`, `system_manager`, and `system_manager_duplicate`.

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel
```

## Exercises
1. Extend `Profiler` with a fixed-size ring buffer of the last 120 frame timings for sparkline plotting in Lesson 12.
2. Add a `wait_idle()` stress test to `JobSystem` with nested task submissions.

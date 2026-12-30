# Lesson 00 — CMake Setup, Core Types, Assertions, & Fixed-Timestep Clock

- **Branch**: `tutorial-00-cmake-setup`
- **Previous**: `Initial commit`
- **Next**: [Lesson 01 — Memory Manager](01-memory-manager.md)

## Learning Objectives
1. Configure a cross-platform **C++20** CMake project with strict compiler warnings (`-Wall -Wextra -Wpedantic` / `/W4`) and CTest integration.
2. Pull third-party libraries cleanly using `FetchContent` (`glm`).
3. Define fixed-width engine aliases, logging helpers, and `TESSEL_ASSERT` / `TESSEL_VERIFY` macros in `include/tessel/core/types.hpp`.
4. Implement a **fixed-timestep accumulator** `Clock` to decouple simulation stability from frame rate.

## Why Fixed-Timestep Simulation?

A naive game loop calls `update(frame_dt)`. When frame rate drops or spikes, physics can tunnel through walls or behave differently across machines. Instead, Tessel accumulates real elapsed time and drains it in constant slices (`fixed_dt = 1/60s`), clamping huge spikes (`max_frame_dt = 0.25s`) to prevent the *spiral of death*:

```text
frame_dt = min(real_elapsed, 0.25s) * max(0.0, time_scale)
accumulator += frame_dt
while (accumulator >= 1/60s):
    update_simulation(1/60s)
    accumulator -= 1/60s
```

We also clamp `time_scale >= 0.0` so callers can pause (`0.0`) or slow down (`0.5`), but never run simulation time backwards.

## Assertions vs. Verify (`types.hpp`)
- `TESSEL_ASSERT(cond, msg)` — Debug-only contract check that prints file/line and calls `std::abort()`. Compiles away in `Release` (`NDEBUG`).
- `TESSEL_VERIFY(cond, msg)` — Always evaluates `cond` (even in `Release`) and logs `[VERIFY]` on failure without crashing — ideal for checks whose side effects must always run.

## Key Files
- `CMakeLists.txt` — Minimal `tessel_core`, `tessel_warnings`, `Tessel`, and `tessel_tests` targets.
- `include/tessel/core/types.hpp` — `i32`/`u32`/`f32`/`f64`, GLM aliases (`Vec2`, `Vec3`, `Vec4`, `Mat3`, `Mat4`, `Quat`), `log_msg`, `to_lower`, `TESSEL_ASSERT`, `TESSEL_VERIFY`.
- `include/tessel/core/clock.hpp` & `src/core/clock.cpp` — `std::chrono::steady_clock` loop timer with fixed-step accumulator and smoothed FPS.
- `src/main.cpp` — Runs 5 frames printing real `dt` and accumulated fixed steps.
- `tests/test_main.cpp` — Validates `time_scale` clamping, fixed-step draining, and `to_lower`.

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel
```

## Exercises
1. Add a `pause()` / `resume()` helper to `Clock` that saves and restores the previous `time_scale_`.
2. Add an `alpha()` method returning `accumulator_ / fixed_dt_` for render interpolation between fixed physics states.

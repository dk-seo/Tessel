# Lesson 00 — CMake Setup, Core Types, Assertions, & Fixed-Timestep Clock

- **Branch**: `tutorial-00-cmake-setup`
- **Previous**: `Initial commit`
- **Next**: [Lesson 01 — Memory Manager](01-memory-manager.md)
- **Prerequisites**: C++20 compiler, CMake 3.20+, basic familiarity with `std::chrono` and CMake targets.

## Learning Objectives
1. Configure a cross-platform **C++20** CMake project with strict compiler warnings (`-Wall -Wextra -Wpedantic` / `/W4 /permissive-`) and CTest integration.
2. Pull dependencies declaratively using `FetchContent` (`glm` 1.0.1) with fast offline reconfiguration support.
3. Establish engine-wide fixed-width integer types, GLM math aliases, logging helpers, and distinct `TESSEL_ASSERT` / `TESSEL_VERIFY` macros.
4. Derive and implement a **fixed-timestep accumulator `Clock`** that keeps simulation deterministic across arbitrary frame rates and prevents the *spiral of death*.

---

## 1. Why Start With Build Discipline and Time?

Before writing a single line of OpenGL or gameplay code, every resilient C++ engine solves two unglamorous problems:

1. **Reproducible, warning-clean builds.** If your project only builds inside one IDE or relies on globally installed libraries, anyone cloning it on a different OS hits broken include paths immediately. By using **CMake** + `FetchContent` + an interface warning target, Lesson 00 compiles identically on macOS, Linux, and Windows with strict diagnostics enabled from day one.
2. **A stable heartbeat (`Clock`).** Every physics step, animation, cooldown timer, and particle burst depends on `dt` (delta time). If time handling is fragile — allowing negative durations, `NaN`, or unbounded frame spikes — bugs ripple unpredictably through the entire engine.

Here is the minimal target graph we build in Lesson 00:

```text
          +----------------+
          |  glm::glm      |  (FetchContent 1.0.1)
          +-------+--------+
                  | PUBLIC
                  v
          +----------------+      PRIVATE     +-------------------+
          |  tessel_core   | <--------------- |  tessel_warnings  |
          |  (clock.cpp)   |                  |  (-Wall -Wextra   |
          +---+--------+---+                  |   -Wpedantic /W4) |
              |        |                      +----+---------+----+
    PRIVATE   |        | PRIVATE                   |         |
              v        v                           |         |
        +---------+  +--------------+              |         |
        |  Tessel |  | tessel_tests | <------------+---------+
        +---------+  +--------------+
```

Notice how `tessel_warnings` is linked `PRIVATE`: our engine code compiles under strict warnings, while third-party headers inside `glm` do not flood your terminal with noise.

---

## 2. Theory: Variable vs. Fixed Timestep

### Why Naive `update(frame_dt)` Breaks

The simplest loop in graphics programming passes the elapsed wall-clock time straight into game logic:

```cpp
// Naive approach — DO NOT DO THIS for physics or gameplay
while (running) {
    float dt = measure_elapsed_seconds();
    update_physics(dt);
    render();
}
```

On a 144 Hz monitor `dt ≈ 0.0069s`; on a 30 Hz laptop `dt ≈ 0.033s`; after dragging the OS window or hitting a debugger breakpoint, `dt` can spike to **`5.0s`**. That causes three classic failures:

1. **Tunneling:** Moving `position += velocity * 5.0f` teleports a bullet or ball straight through a thin wall in a single frame.
2. **Non-deterministic physics:** Numerical integration (Euler/Verlet) depends on step size; a jump height calculated at 144 FPS differs from one calculated at 30 FPS.
3. **Instability on spikes:** Spring forces and gravity explode when multiplied by huge `dt`.

### The Fixed-Timestep Accumulator Pattern

Instead, we decouple **simulation time** from **render time**. We collect real elapsed time into an `accumulator_` bucket and drain it in constant slices (`fixed_dt = 1.0 / 60.0 ≈ 0.01667s`):

```text
Real frame times:   |-- 10ms --|-- 10ms --|-- 22ms --|---- 400ms spike ----|
Clamp max_frame_dt: |-- 10ms --|-- 10ms --|-- 22ms --|--- clamped 250ms ---|
Accumulator drain:  [0 steps]  [1 step ]  [1 step ]  [15 fixed steps (16.67ms each)]
Leftover carried:     10ms       3.3ms      8.7ms      remainder saved for next frame
```

Look at the two safeguards baked into that diagram:

- **`max_frame_dt` (`0.25s`) prevents the *spiral of death*.** Suppose updating one simulation step takes 20 ms, which is longer than the 16.67 ms slice it simulates. Without a clamp, the next frame has an even larger `accumulator_`, runs even more steps, falls further behind, and freezes forever. Clamping `raw_dt` at `0.25s` caps catch-up work per render frame at 15 steps.
- **`time_scale >= 0.0` enables pause and slow motion.** Setting `time_scale = 0.0` pauses gameplay cleanly while rendering keeps ticking; `0.5` yields silky half-speed motion. Negative scales are clamped to `0.0` so simulation time can never run backwards.

### Why `std::chrono::steady_clock`?

`std::chrono::system_clock` tracks wall-clock date/time and can jump backwards or forwards during NTP sync or daylight saving changes. `std::chrono::steady_clock` is guaranteed **monotonic** — ideal for frame deltas. We still clamp `raw_dt < 0.0` defensively against buggy virtualized timers.

---

## 3. Step-by-Step Implementation

### Step 3.1: `CMakeLists.txt`

Let's examine the key sections of Lesson 00's `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.20)
project(Tessel VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

enable_testing()
include(FetchContent)

FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.1
    GIT_SHALLOW TRUE
    FIND_PACKAGE_ARGS
)
FetchContent_MakeAvailable(glm)
```

- `CMAKE_CXX_EXTENSIONS OFF` enforces pure ISO C++20 (`-std=c++20` instead of `-std=gnu++20`), catching compiler-specific extensions early.
- `CMAKE_EXPORT_COMPILE_COMMANDS ON` generates `compile_commands.json` so editors (clangd, VS Code) get accurate autocomplete and diagnostics.
- `GIT_SHALLOW TRUE` clones only the single tagged commit (`1.0.1`) rather than years of git history.
- `FIND_PACKAGE_ARGS` lets CMake reuse a system-installed GLM package if one already exists; otherwise it downloads and builds from GitHub automatically.

Next, we define our warning interface target and libraries:

```cmake
add_library(tessel_warnings INTERFACE)
if(MSVC)
    target_compile_options(tessel_warnings INTERFACE /W4 /permissive-)
else()
    target_compile_options(tessel_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

add_library(tessel_core STATIC
    src/core/clock.cpp
)
target_include_directories(tessel_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tessel_core PUBLIC glm::glm)
target_link_libraries(tessel_core PRIVATE tessel_warnings)
```

Putting `include` in `PUBLIC` means any target linking `tessel_core` (both `Tessel` and `tessel_tests`, and future libraries like `tessel_platform` and `tessel_render`) inherits the header path and GLM dependency automatically.

### Step 3.2: Core Types & Assertions (`include/tessel/core/types.hpp`)

Every source file in Tessel includes `tessel/core/types.hpp`. It establishes compact, predictable type names:

```cpp
using i8  = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;
using u8  = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using f32 = float;
using f64 = double;

using Vec2 = glm::vec2;
using Vec3 = glm::vec3;
using Vec4 = glm::vec4;
using Mat3 = glm::mat3;
using Mat4 = glm::mat4;
using Quat = glm::quat;
```

Using fixed-width aliases guarantees binary serialization formats, hashes, and GPU buffer structs have identical sizes across platforms. Wrapping GLM behind `Vec3`/`Mat4` keeps math syntax clean across the entire engine.

It also defines two intentionally distinct assertion macros:

```cpp
#ifndef NDEBUG
#define TESSEL_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "[ASSERT] " << __FILE__ << ":" << __LINE__ \
                      << " (" << #cond << "): " << (msg) << '\n'; \
            std::abort(); \
        } \
    } while (0)
#else
#define TESSEL_ASSERT(cond, msg) \
    do { \
        (void)sizeof(cond); \
    } while (0)
#endif
```

Why `(void)sizeof(cond)` in Release instead of an empty macro?
1. The compiler still syntax-checks `cond` so Release builds cannot silently drift out of sync with Debug builds.
2. Variables referenced *only* inside `TESSEL_ASSERT(...)` will not trigger `-Wunused-variable` warnings under `-Wall -Wextra`!
3. `sizeof` is unevaluated, so `cond` incurs **zero** runtime cost in Release.

By contrast, `TESSEL_VERIFY` **always** evaluates its condition — even in Release — and returns `bool`:

```cpp
#define TESSEL_VERIFY(cond, msg) \
    ([&]() -> bool { \
        const bool _tessel_ok = static_cast<bool>(cond); \
        if (!_tessel_ok) { \
            std::cerr << "[VERIFY] " << __FILE__ << ":" << __LINE__ \
                      << " (" << #cond << "): " << (msg) << '\n'; \
        } \
        return _tessel_ok; \
    }())
```

Because it is wrapped in an immediately invoked lambda (`([&]() -> bool { ... }())`), you can safely embed it directly inside expressions like `if (!TESSEL_VERIFY(shader.load(...), "shader missing")) return false;`, and `cond` is evaluated **exactly once**.

Finally, `log_msg(LogLevel, std::string_view)` routes `Info` to `std::cout` and `Warn`/`Error` to `std::cerr`, while `to_lower(std::string_view)` performs locale-independent ASCII lowercasing for case-insensitive asset lookups (avoiding `std::tolower` UB on negative `char` values).

### Step 3.3: Fixed-Timestep `Clock` (`include/tessel/core/clock.hpp` & `src/core/clock.cpp`)

In the constructor, we sanitize both interval parameters against `NaN`, `Inf`, and invalid signs:

```cpp
Clock::Clock(f64 fixed_dt, f64 max_frame_dt)
    : last_time_(SteadyClock::now())
    , fixed_dt_((std::isfinite(fixed_dt) && fixed_dt > 0.0) ? fixed_dt : kDefaultFixedDt)
    , max_frame_dt_((std::isfinite(max_frame_dt) && max_frame_dt >= 0.0) ? max_frame_dt : kDefaultMaxFrameDt) {}
```

And in `set_time_scale(f64 scale)`:

```cpp
void set_time_scale(f64 scale) {
    if (!std::isfinite(scale)) {
        return;
    }
    time_scale_ = std::max(0.0, scale);
}
```

Each render frame calls `tick()` once:

```cpp
f32 Clock::tick() {
    const auto now = SteadyClock::now();
    f64 raw_dt = std::chrono::duration<f64>(now - last_time_).count();
    last_time_ = now;

    if (raw_dt < 0.0) {
        raw_dt = 0.0;
    }
    const f64 clamped_dt = std::min(raw_dt, max_frame_dt_);
    frame_dt_ = clamped_dt * time_scale_;
    total_time_ += frame_dt_;
    accumulator_ += frame_dt_;

    if (raw_dt > 1e-6) {
        const f32 inst_fps = static_cast<f32>(1.0 / raw_dt);
        fps_ = fps_ * 0.9f + inst_fps * 0.1f;
    }

    return static_cast<f32>(frame_dt_);
}
```

Notice we store `frame_dt_`, `accumulator_`, and `total_time_` as **`f64` (double)** internally even though `tick()` returns `f32`. After a few hours of play, a 32-bit `float` loses sub-millisecond precision when accumulating tiny increments (`1/60s`). Keeping internal math in `double` eliminates drift.

The FPS display uses an **exponential moving average (EMA)** — `90%` old value, `10%` instantaneous reading — so the HUD readout stays readable instead of jittering wildly. And `raw_dt > 1e-6` prevents division-by-zero when two back-to-back calls happen within the same microsecond.

Then the game loop drains fixed steps:

```cpp
bool Clock::consume_fixed_step() {
    if (!std::isfinite(accumulator_) || !(fixed_dt_ > 0.0)) {
        return false;
    }
    if (accumulator_ >= fixed_dt_) {
        accumulator_ -= fixed_dt_;
        return true;
    }
    return false;
}
```

Note the double safeguard: `!(fixed_dt_ > 0.0)` catches `NaN` too (unlike `fixed_dt_ <= 0.0`, which evaluates `false` for `NaN`!).

---

## 4. Pitfalls & Edge Cases Avoided

- **Forgetting `std::isfinite()` on time parameters:** Passing `NaN` to `std::max(0.0, scale)` or `std::min(raw_dt, max_frame_dt)` silently propagates `NaN` into `accumulator_`, making `while (clock.consume_fixed_step())` loop forever or halt permanently. Guarding with `std::isfinite()` prevents both.
- **Using `std::tolower(c)` directly on `char`:** On platforms where `char` is signed, non-ASCII bytes (`-128..-2`) trigger undefined behavior in `<cctype>`. Our ASCII range check (`c >= 'A' && c <= 'Z'`) is safe and locale-independent.
- **Mixing `f32` accumulation over long sessions:** Storing `accumulator_` and `total_time_` in `f64` keeps 60 Hz step intervals exact indefinitely.
- **Empty Release macro for `TESSEL_ASSERT`:** Using `(void)sizeof(cond)` prevents unused-variable warnings without executing `cond`.

---

## 5. Putting It Together (`src/main.cpp` & Verification)

In Lesson 00's `src/main.cpp`, we construct a 60 Hz `Clock` and simulate 5 frames sleeping 16 ms each:

```cpp
tessel::Clock clock(1.0 / 60.0);
tessel::log_msg(tessel::LogLevel::Info, "Lesson 00: CMake Setup & Fixed-Timestep Clock");

for (int frame = 0; frame < 5; ++frame) {
    std::this_thread::sleep_for(std::chrono::milliseconds(16));
    clock.tick();
    int steps = 0;
    while (clock.consume_fixed_step()) {
        ++steps;
    }
    std::cout << "  frame=" << frame << " dt=" << clock.delta_time()
              << "s steps=" << steps << " fps=" << clock.fps() << '\n';
}
```

### Build & Run
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel
```

For subsequent offline reconfigures after `glm` is already cached in `build/_deps`:
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DFETCHCONTENT_UPDATES_DISCONNECTED=ON
```

### Automated Tests (`tests/test_main.cpp`)
- `clock_clamping` — Verifies negative, `NaN`, and `Inf` inputs to `Clock` and `set_time_scale()` are sanitized safely, and `time_scale = 0.0` pauses elapsed time.
- `clock_fixed_step` — Verifies accumulating real elapsed time drains discrete `1/60s` steps properly.
- `to_lower` — Verifies ASCII lowercasing leaves digits, punctuation, and already-lowercase characters untouched.

---

## 6. Hands-On Exercises

1. **Pause / Resume helpers.** Add `pause()` and `resume()` methods to `Clock` in `include/tessel/core/clock.hpp` that save `time_scale_` before setting it to `0.0` and restore it on resume. *Hint:* Keep a `saved_time_scale_` member defaulting to `1.0` and ignore repeated `pause()` calls when already paused so you do not overwrite the saved scale with `0.0`.
2. **Render interpolation factor (`alpha()`).** Return `static_cast<f32>(accumulator_ / fixed_dt_)` from `Clock::alpha()`. When rendering runs between physics steps, engines blend `glm::mix(prev_pos, curr_pos, clock.alpha())` for silky-smooth visuals at 120/144 Hz.
3. **Compile-time `static_assert` size checks.** Add `static_assert(sizeof(tessel::u32) == 4);` and `static_assert(sizeof(tessel::Vec3) == 12);` to `tests/test_main.cpp` to confirm your target ABI assumptions.

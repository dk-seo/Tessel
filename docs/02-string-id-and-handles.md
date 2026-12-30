# Lesson 02 — StringId, String Interning, & Generational Handles

- **Branch**: `tutorial-02-string-id-and-handles`
- **Previous**: [Lesson 01 — Memory Manager](01-memory-manager.md)
- **Next**: [Lesson 03 — EventBus, JobSystem, Profiler, & SystemManager](03-events-jobs-systems.md)

## Learning Objectives
1. Replace slow runtime string comparisons with **compile-time 64-bit FNV-1a `StringId`** (`"Player"_sid`).
2. Keep human-readable debugging via a **thread-safe `StringInterner`** reverse-lookup table.
3. Prevent dangling pointers and ABA bugs when reusing array/pool slots using **generational `HandlePool<T>`**.

## Compile-Time Hashing (`string_id.hpp`)
Comparing `"MeshRendererComponent" == "MeshRendererComponent"` at runtime allocates or walks bytes on every frame. With a `constexpr` 64-bit FNV-1a hash:

```cpp
using namespace tessel::literals;
constexpr tessel::StringId kPlayer = "Player"_sid;
static_assert(kPlayer == tessel::StringId("Player"));
```

- At runtime, comparing two `StringId`s is a single 64-bit integer comparison (`cmp`).
- `std::hash<tessel::StringId>` lets you use `StringId` directly as an `unordered_map` key.
- `StringInterner::resolve(id)` returns `std::string` by value under a `std::mutex`, making reverse lookup strictly thread-safe for logs, editors, and serialization.

## Generational Handles (`handle.hpp`)
Raw pointers dangle when pool slots are freed and reused for a new object:

```text
Slot 0: [ gen=1 | value=42 ]  <-- h1 = { index: 0, generation: 1 }
Destroy h1 -> Slot 0 becomes [ gen=2 | free ]
Create h3  -> Slot 0 becomes [ gen=2 | value=777 ]  <-- h3 = { index: 0, generation: 2 }

pool.is_valid(h1)  // 1 != 2 -> false! Stale handle rejected cleanly.
pool.is_valid(h3)  // 2 == 2 -> true!
```

## Key Files
- `include/tessel/core/string_id.hpp` & `src/core/string_id.cpp` — `fnv1a_64`, `StringId`, `_sid` literal, `StringInterner`.
- `include/tessel/core/handle.hpp` — `Handle<Tag>` and `HandlePool<T>`.
- `src/main.cpp` — Demonstrates compile-time `StringId`, interning lookup, and stale handle rejection.
- `tests/test_main.cpp` — Adds `string_id_constexpr_and_interning` and `handle_pool`.

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel
```

## Exercises
1. Add a collision check inside `StringInterner::intern()` that asserts if two different strings ever map to the same 64-bit hash.
2. Add a `for_each()` iterator on `HandlePool<T>` that visits only live slots.

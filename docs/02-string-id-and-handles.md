# Lesson 02 — StringId, String Interning, & Generational Handles

- **Branch**: `tutorial-02-string-id-and-handles`
- **Previous**: [Lesson 01 — Memory Manager](01-memory-manager.md)
- **Next**: [Lesson 03 — EventBus, JobSystem, Profiler, & SystemManager](03-events-jobs-systems.md)
- **Prerequisites**: Lesson 01, C++ `constexpr`, user-defined literals, `std::mutex`, `std::optional`.

## Learning Objectives
1. Replace expensive runtime string comparisons with **compile-time 64-bit FNV-1a `StringId`** hashes (`"Player"_sid`).
2. Keep human-readable names for logs, serialization, and editors via a **thread-safe `StringInterner`**.
3. Eliminate dangling pointers and the **ABA reuse bug** using **generational `Handle<Tag>` and `HandlePool<T, Tag>`**.

---

## 1. Two Classic Engine Reference Problems

Engines constantly refer to two kinds of things:

1. **Names** — tags (`"Enemy"`), material keys (`"FloorGrid"`), bone names, events. Comparing `std::string` byte by byte inside inner loops wastes cycles and causes heap allocations.
2. **Dynamic resources** — meshes, textures, entities, sound instances. Passing raw pointers (`Mesh*`) across systems creates **dangling pointers**: if slot `0` is freed and immediately reused for a *new* object, the old pointer still points to valid memory — silently corrupting the *wrong* object!

Lesson 02 solves both problems with tiny, zero-overhead value types: **`StringId`** (8 bytes) and **`Handle<Tag>`** (8 bytes).

---

## 2. Theory: 64-Bit FNV-1a Hashing (`string_id.hpp`)

**Fowler–Noll–Vo (FNV-1a)** is a simple, fast, well-distributed non-cryptographic hash ideal for short identifier strings. Its two 64-bit magic constants are standardized by the FNV specification:

- Offset basis: `14695981039346656037ULL` (`0xcbf29ce484222325`)
- FNV prime: `1099511628211ULL` (`0x100000001b3`)

In FNV-1a, you **XOR first, then multiply** for each byte (reversing the order from FNV-1 gives better avalanche on the final byte):

```cpp
constexpr u64 fnv1a_64(std::string_view sv) noexcept {
    u64 hash = 14695981039346656037ULL;
    for (char ch : sv) {
        hash ^= static_cast<u8>(ch);
        hash *= 1099511628211ULL;
    }
    return hash;
}
```

Casting `ch` to `u8` prevents sign-extension on platforms where `char` is signed. Because `fnv1a_64` is `constexpr`, the compiler folds literals into a single integer constant at **compile time**:

```cpp
using namespace tessel::literals;
constexpr tessel::StringId kPlayer = "Player"_sid;
static_assert(kPlayer == tessel::StringId("Player"));
```

At runtime, `if (tag == "Player"_sid)` compiles down to a single 64-bit CPU compare (`cmp`), with **zero** heap allocation and **zero** loops.

Notice two subtle design choices in `StringId`:
- **Empty string maps to `0`:** `sv.empty() ? 0 : fnv1a_64(sv)`. That gives a clean, unambiguous `empty()` sentinel distinct from real hashes.
- **Spaceship operator (`<=>`) and `std::hash`:** Defaulting `operator==` and `operator<=>` lets `StringId` work in `std::map` / sorting, and specializing `std::hash<tessel::StringId>` lets it serve directly as an `std::unordered_map` key.

### Thread-Safe Reverse Lookup (`StringInterner`)

Hashes are one-way — debugging `"error in asset 14928137492341"` is miserable! `StringInterner` keeps a singleton reverse-lookup table (`std::unordered_map<u64, std::string>`) guarded by a `std::mutex`:

```cpp
std::string StringInterner::resolve(StringId id) const {
    if (id.empty()) {
        return {};
    }
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = table_.find(id.value());
    return (it != table_.end()) ? it->second : std::string{};
}
```

**Why return `std::string` by value instead of `const std::string&` or `std::string_view`?**
Because once `resolve()` releases `mutex_`, another thread calling `intern()` can trigger an `unordered_map` rehash or resize — invalidating any reference or view held by the caller! Returning by value is 100% thread-safe.

---

## 3. Theory: Generational Handles & the ABA Problem

Suppose you store objects in a flat `std::vector<Slot>` for cache locality and fast slot reuse. Watch what happens if you only hand out integer indices:

```text
Naive index handle (BROKEN — ABA bug):
  Create enemy A -> gets index 0
  Destroy A      -> slot 0 pushed onto free_list
  Create enemy B -> pops slot 0 (reuses index 0!)
  Bullet targeting A checks pool.get(0) -> HITS ENEMY B!
```

Now add a **generation counter** to every slot and every handle:

```text
Generational Handle { index, generation }:
  Initial state:
    Slot 0: [ gen=1 | alive=false | value=nullopt ]

  1. h1 = pool.create(42):
    Slot 0: [ gen=1 | alive=true  | value=42 ]  --> returns h1 { idx: 0, gen: 1 }

  2. pool.destroy(h1):
    Slot 0: [ gen=2 | alive=false | value=nullopt ]  (destructor runs immediately!)

  3. h2 = pool.create(99):
    Slot 0: [ gen=2 | alive=true  | value=99 ]  --> returns h2 { idx: 0, gen: 2 }

  Lookup:
    pool.is_valid(h1)  -->  slot.alive (true) && slot.gen (2) == h1.gen (1)  --> FALSE!
    pool.is_valid(h2)  -->  slot.alive (true) && slot.gen (2) == h2.gen (2)  --> TRUE!
```

### Phantom Type Tagging

```cpp
template <typename Tag>
struct Handle {
    u32 index = 0;
    u32 generation = 0;

    bool valid() const { return generation != 0; }
    bool operator==(const Handle& other) const = default;
};
```

The `Tag` template parameter adds **zero** memory overhead, yet makes `Handle<Mesh>` and `Handle<Texture>` completely incompatible types at compile time — you can never accidentally pass a texture handle into a mesh lookup!

And note that default-constructed handles have `generation == 0`, which `valid()` immediately rejects. Valid live slots always start at `generation = 1`, and wrap-around skips `0`:

```cpp
slot.generation = (slot.generation + 1 == 0) ? 1 : (slot.generation + 1);
```

---

## 4. Step-by-Step Implementation (`include/tessel/core/handle.hpp`)

Each slot stores `std::optional<T>`:

```cpp
struct Slot {
    std::optional<T> value;
    u32 generation = 1;
    bool alive = false;
};
```

Why `std::optional<T>` instead of a plain `T` or `std::vector<T>`?
- Types `T` do **not** need a default constructor.
- Calling `slot.value.reset()` inside `destroy()` immediately invokes `~T()`, releasing GPU handles, files, or memory right away instead of keeping dead objects alive until the slot is reused.

### Exception-Safe `create()` and `destroy()`

Look at the exact ordering inside `create()`:

```cpp
if (!free_list_.empty()) {
    idx = free_list_.back();
    auto& slot = slots_[idx];
    slot.value.emplace(std::forward<Args>(args)...); // May throw!
    free_list_.pop_back();                            // Only mutate after success
    slot.alive = true;
    ++live_count_;
    return HandleType{idx, slot.generation};
}
```

If `T`'s constructor throws, `free_list_` has **not** been popped, `slot.alive` is still `false`, and `live_count_` is unchanged — leaving the pool completely consistent!

Similarly, `destroy()` reserves space in `free_list_` **before** clearing `slot.alive` and resetting `slot.value`:

```cpp
free_list_.reserve(free_list_.size() + 1);
auto& slot = slots_[handle.index];
slot.alive = false;
slot.generation = (slot.generation + 1 == 0) ? 1 : (slot.generation + 1);
slot.value.reset();
free_list_.push_back(handle.index);
--live_count_;
```

And look at `clear()`:

```cpp
void clear() {
    free_list_.clear();
    free_list_.reserve(slots_.size());
    for (std::size_t i = slots_.size(); i > 0; --i) {
        auto& slot = slots_[i - 1];
        slot.alive = false;
        slot.generation = (slot.generation + 1 == 0) ? 1 : (slot.generation + 1);
        slot.value.reset();
        free_list_.push_back(static_cast<u32>(i - 1));
    }
    live_count_ = 0;
}
```

**Why does `clear()` NOT call `slots_.clear()`?**
If you wiped `slots_`, the very next `create()` would start slot `0` back at `generation = 1` — making **every old handle from before `clear()` magically become valid again**! Keeping `slots_` and bumping every slot's generation guarantees every pre-`clear()` handle stays permanently invalidated.

---

## 5. Pitfalls & Edge Cases Avoided

- **Returning references from a mutex-protected interner:** `StringInterner::resolve()` returns `std::string` by value so concurrent `intern()` calls cannot dangle references.
- **Wrapping `generation` through `0`:** `0` is reserved for null/default-constructed handles; incrementing explicitly skips `0` and wraps `UINT32_MAX -> 1`.
- **Stale handles resurrected by `clear()`:** `clear()` preserves generation history and pushes indices onto `free_list_` in reverse so slot `0` is handed out first.
- **Corrupted pool state on throwing constructors:** `slot.value.emplace(...)` happens before mutating `free_list_` or `live_count_`.
- **64-bit hash collisions:** With 64-bit FNV-1a, birthday-paradox collision probability stays vanishingly tiny for typical engines (< 100k interned strings), though Exercise 1 shows how to add a debug collision assertion.

---

## 6. Putting It Together (`src/main.cpp` & Verification)

Lesson 02's `src/main.cpp` interns `"PlayerMesh"`, prints its 64-bit hash and resolved string, then creates a handle `h1 = pool.create(42)`, destroys `h1`, creates `h2 = pool.create(99)` (which reuses slot `0` with generation `2`), and prints:
- `stale h1 valid=0`
- `fresh h2 valid=1 val=99`

### Build & Run
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel
```

### Automated Tests (`tests/test_main.cpp`)
- `clock_clamping` — Verifies `Clock` clamping (regression test from Lesson 00).
- `memory` — Verifies `LinearAllocator` and `ObjectPool` (regression test from Lesson 01).
- `string_id_constexpr_and_interning` — Verifies compile-time `"Player"_sid` matches runtime `StringId("Player")`, empty strings yield `0`, and `StringInterner` round-trips names safely.
- `handle_pool` — Verifies handle creation, lookup, destruction, stale-handle rejection after slot reuse, and generation preservation across `clear()`.

---

## 7. Hands-On Exercises

1. **Collision detection in `StringInterner::intern()`:** When `id.value()` is already present in `table_`, check `it->second == sv` with `TESSEL_ASSERT(it->second == sv, "StringId hash collision!")`. *Hint:* Look inside `src/core/string_id.cpp` under the `mutex_` lock.
2. **Iterate only live items (`for_each`):** Add a template method `HandlePool::for_each(Fn&& fn)` that skips slots where `!slot.alive || !slot.value`, passing `(HandleType{i, slot.generation}, *slot.value)` to `fn`.
3. **Bit-packed 64-bit handle:** Keep `index` in the low 24 bits (16M objects) and `generation` in the high 40 bits (1 trillion reuses) inside a single `u64` if you ever want atomic handle swaps.

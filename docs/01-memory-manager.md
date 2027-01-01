# Lesson 01 — Memory Manager: Arenas & Paged Object Pools

- **Branch**: `tutorial-01-memory-manager`
- **Previous**: [Lesson 00 — CMake Setup](00-cmake-setup.md)
- **Next**: [Lesson 02 — StringId & Generational Handles](02-string-id-and-handles.md)
- **Prerequisites**: Lesson 00, C++ pointers, `new`/`delete`, placement new, move semantics.

## Learning Objectives
1. Understand why general-purpose `malloc`/`new` hurts frame-time consistency (latency variance, cache misses, external fragmentation).
2. Derive and verify power-of-two **memory alignment bit-math** (`is_power_of_two`, `align_up`).
3. Build a cache-line-aligned **frame arena (`LinearAllocator`)** with O(1) allocation, scoped `mark()`/`rewind()`, and bulk `reset()`.
4. Build a **paged fixed-block `PoolAllocator`** using an intrusive O(1) free list that never invalidates existing pointers when growing.
5. Wrap raw blocks with **`ObjectPool<T>`** for safe placement-new construction and exception rollback.

---

## 1. Why Custom Allocators Matter in Game Engines

In a 60 FPS game, every frame has a **16.67 ms** budget (8.33 ms at 120 FPS). Calling `new` and `delete` thousands of times per frame for temporary arrays, particles, projectiles, or render commands creates three problems:

1. **Unpredictable latency:** General-purpose allocators maintain thread locks, size-class bins, and OS `mmap`/`VirtualAlloc` fallbacks. One unlucky call can stall a frame.
2. **External fragmentation:** Allocating and freeing objects of varying sizes leaves unusable Swiss-cheese gaps between live objects.
3. **Poor cache locality:** Scattered heap allocations miss L1/L2 CPU cache lines constantly.

Most game allocations fall into two clean **lifetime patterns**:

| Pattern | Typical Uses | Allocator | Cost |
| :--- | :--- | :--- | :--- |
| **Scoped / per-frame scratch** | Sort keys, contact lists, string formatting, frame draw data | `LinearAllocator` (arena) | O(1) bump, O(1) bulk reset |
| **Many identical dynamic objects** | Particles, bullets, AI agents, audio voices | `PoolAllocator` / `ObjectPool<T>` | O(1) pop/push free list, zero fragmentation |

---

## 2. Theory: Alignment Bit-Math

CPUs read memory efficiently on natural boundaries (4 bytes for `float`, 16 bytes for SSE `vec4`, 64 bytes for a typical CPU cache line). Misaligned reads split across cache lines or even fault on strict SIMD instructions.

### Checking Power of Two

Every power of two has **exactly one** `1` bit in binary (`1 = 0001`, `2 = 0010`, `4 = 0100`, `8 = 1000`). Subtracting `1` flips that bit to `0` and sets all lower bits to `1` (`8 - 1 = 0111`), so `n & (n - 1) == 0`:

```cpp
constexpr bool is_power_of_two(std::size_t n) noexcept {
    return n > 0 && (n & (n - 1)) == 0;
}
```

### Rounding Up With a Bitmask

For any power-of-two `alignment`, `alignment - 1` is a mask of its low bits, and `~(alignment - 1)` clears those low bits. Adding `alignment - 1` first ensures any non-aligned address crosses into the next multiple, while an already-aligned address stays put:

```cpp
constexpr std::size_t align_up(std::size_t value, std::size_t alignment) noexcept {
    return (value + (alignment - 1)) & ~(alignment - 1);
}
```

Concrete example with `alignment = 16` (`0x10`, mask `~(0x0F) = ...FFF0`):

| `value` | `value + 15` | `& ~0x0F` | Result |
| ---: | ---: | ---: | ---: |
| `0` | `15` (`0x0F`) | `0x00` | `0` (already aligned!) |
| `1` | `16` (`0x10`) | `0x10` | `16` |
| `17` | `32` (`0x20`) | `0x20` | `32` |
| `32` | `47` (`0x2F`) | `0x20` | `32` (already aligned!) |

Note that `align_up` produces garbage if `alignment` is **not** a power of two (e.g., `6` or `0`), so `LinearAllocator::allocate` checks `is_power_of_two(alignment)` up front.

---

## 3. Step-by-Step Implementation

### Step 3.1: `LinearAllocator` (Frame Arena)

```text
|<------------------------ capacity_ ------------------------>|
+------------------+-----+-------------+----------------------+
|   already used   | pad |  new alloc  |    remaining free    |
+------------------+-----+-------------+----------------------+
^buffer_           ^offset_            ^new offset_
                   |<--->|
                   aligned to `alignment`
```

In `src/core/memory.cpp`, the arena allocates one single buffer aligned to a **64-byte cache line** (`kArenaBaseAlignment = 64`) using C++17 aligned `::operator new`:

```cpp
LinearAllocator::LinearAllocator(std::size_t capacity_bytes)
    : capacity_(capacity_bytes) {
    if (capacity_ > 0) {
        buffer_ = static_cast<std::byte*>(
            ::operator new(capacity_, std::align_val_t{kArenaBaseAlignment}));
    }
}
```

Allocating advances `offset_` after computing exact alignment padding — carefully structured to avoid unsigned integer overflow:

```cpp
void* LinearAllocator::allocate(std::size_t size, std::size_t alignment) {
    if (!buffer_ || size == 0 || !is_power_of_two(alignment)) {
        return nullptr;
    }
    const std::uintptr_t base_addr = reinterpret_cast<std::uintptr_t>(buffer_);
    const std::uintptr_t current_addr = base_addr + offset_;
    const std::uintptr_t aligned_addr = align_up(current_addr, alignment);
    const std::size_t padding = static_cast<std::size_t>(aligned_addr - current_addr);

    if (padding > capacity_ - offset_ || size > capacity_ - offset_ - padding) {
        return nullptr;
    }

    offset_ += padding + size;
    peak_used_ = std::max(peak_used_, offset_);
    return reinterpret_cast<void*>(aligned_addr);
}
```

Look closely at the overflow-safe bounds check:
- Writing `offset_ + padding + size > capacity_` could wrap around `SIZE_MAX` and bypass the check when `size` is huge.
- Writing `padding > capacity_ - offset_ || size > capacity_ - offset_ - padding` uses **subtraction only**, because we already know `offset_ <= capacity_`.

For typed allocations in `include/tessel/core/memory.hpp`:
- `make<T>(args...)` allocates `(sizeof(T), alignof(T))` and runs **placement new** (`::new (mem) T(...)`).
- `allocate_array<T>(count)` checks `count > remaining() / sizeof(T)` (preventing `sizeof(T) * count` overflow!) and enforces at compile time:
  ```cpp
  static_assert(std::is_trivially_destructible_v<T>,
                "LinearAllocator::allocate_array requires trivially destructible types");
  ```
  Why? Because `rewind()` and `reset()` simply assign `offset_ = marker.offset` or `offset_ = 0` — they **never** call individual destructors. Rejecting types like `std::string` or `std::vector` at compile time prevents silent memory leaks!

Finally, both `LinearAllocator` and `PoolAllocator` delete copy operations (preventing double-free) and implement move operations using `std::exchange` so moved-from allocators are left cleanly empty (`buffer_ = nullptr`, `capacity_ = 0`).

### Step 3.2: `PoolAllocator` (Paged Intrusive Free List)

How do you track which slots are free **without** allocating a separate linked-list array? Store the `next` pointer **inside the unused slot itself**!

```text
Page 0 (blocks_per_page_ = 4):
+--------------+--------------+--------------+--------------+
| [next -> &1] | [next -> &2] | [next -> &3] | [next -> nil]|
+--------------+--------------+--------------+--------------+
  ^
  free_head_

After allocate() -> returns slot 0:
+--------------+--------------+--------------+--------------+
|   USER DATA  | [next -> &2] | [next -> &3] | [next -> nil]|
+--------------+--------------+--------------+--------------+
                 ^
                 free_head_

After deallocate(slot 0):
+--------------+--------------+--------------+--------------+
| [next -> &1] | [next -> &2] | [next -> &3] | [next -> nil]|
+--------------+--------------+--------------+--------------+
  ^
  free_head_
```

Because each free slot must fit at least one `void*`, the constructor enforces:

```cpp
const std::size_t min_size = std::max(block_size, sizeof(void*));
if (min_size > std::numeric_limits<std::size_t>::max() - (block_alignment_ - 1)) {
    throw std::bad_alloc();
}
block_size_ = align_up(min_size, block_alignment_);
if (blocks_per_page_ > std::numeric_limits<std::size_t>::max() / block_size_) {
    throw std::bad_alloc();
}
```

`normalize_alignment()` also rounds non-power-of-two alignments up to the next power of two (clamping to at least `alignof(void*)` and throwing `std::bad_alloc` if larger than the highest representable power of two).

When `free_head_` is `nullptr`, `allocate_page()` allocates a fresh page **without moving or invalidating any existing page**. Existing pointers into earlier pages remain valid for the lifetime of the pool!

```cpp
void PoolAllocator::allocate_page() {
    // Grow capacity geometrically before allocating so insert() cannot throw and leak the page.
    if (pages_.size() == pages_.capacity()) {
        pages_.reserve(pages_.empty() ? 4 : pages_.capacity() * 2);
    }
    const std::size_t page_bytes = block_size_ * blocks_per_page_;
    std::byte* page = static_cast<std::byte*>(
        ::operator new(page_bytes, std::align_val_t{block_alignment_}));
    auto insert_pos = std::lower_bound(
        pages_.begin(), pages_.end(), page, std::less<const std::byte*>{});
    pages_.insert(insert_pos, page);

    // Chain blocks in reverse so the first allocated block is page[0].
    for (std::size_t i = blocks_per_page_; i > 0; --i) {
        std::byte* slot = page + (i - 1) * block_size_;
        ::new (slot) void*(free_head_);
        free_head_ = slot;
    }
}
```

Two subtle details here are worth highlighting:

1. **Exception safety via pre-reserve:** If `pages_.reserve(...)` happened *after* `::operator new(...)` and threw `std::bad_alloc`, the newly allocated `page` would leak immediately. Reserving geometrically up front ensures `pages_.insert()` is guaranteed not to reallocate.
2. **Sorted `pages_` for O(log P) ownership checks:** Keeping `pages_` sorted by base address lets `owns(ptr)` run `std::upper_bound`, grab `std::prev(it)`, and verify both range (`addr - start < page_bytes`) and exact slot alignment (`(addr - start) % block_size_ == 0`). That prevents stray stack pointers or interior pointers into the middle of a block from corrupting the free list.
3. **Why `::new (slot) void*(free_head_)`?** In strict C++20, writing `*reinterpret_cast<void**>(slot) = free_head_` on raw `std::byte` storage technically violates object-lifetime rules; placement-new cleanly begins the lifetime of the `void*` pointer inside the free slot.
4. **Why `std::less<const std::byte*>`?** Comparing unrelated pointers with raw `<` is unspecified in C++; `std::less<T*>` is guaranteed by the standard to form a strict total order.

### Step 3.3: `ObjectPool<T>` (Typed Placement-New Wrapper)

`ObjectPool<T>` composes a `PoolAllocator` configured with `(sizeof(T), blocks_per_page, alignof(T))`:

```cpp
template <typename... Args>
T* create(Args&&... args) {
    void* mem = pool_.allocate();
    if (!mem) {
        throw std::bad_alloc();
    }
    try {
        return ::new (mem) T(std::forward<Args>(args)...);
    } catch (...) {
        pool_.deallocate_owned(mem);
        throw;
    }
}

void destroy(T* ptr) {
    if (!ptr || !pool_.owns(ptr)) {
        return;
    }
    ptr->~T();
    pool_.deallocate_owned(ptr);
}
```

- If `T`'s constructor throws, the `catch (...)` block immediately returns `mem` to the pool via the private `deallocate_owned()` (skipping a redundant `owns()` binary search) and rethrows — zero leaked slots!
- If the `PoolAllocator` was moved-from, `block_size_` is `0`, so `pool_.allocate()` returns `nullptr` and `ObjectPool::create()` cleanly throws `std::bad_alloc()`.

---

## 4. Pitfalls & Edge Cases Avoided

- **Integer overflow in alignment/page sizing:** Checked in `LinearAllocator::allocate`, `LinearAllocator::allocate_array`, and `PoolAllocator::PoolAllocator`.
- **Moved-from pool allocation:** After `PoolAllocator b = std::move(a);`, `a.block_size_` is set to `0`. `allocate()` checks `if (block_size_ == 0) return nullptr;` instead of allocating 0-byte pages.
- **Unaligned or foreign pointers passed to `destroy()` / `deallocate()`:** Caught by `owns(ptr)`, which checks both page bounds and exact slot alignment modulo `block_size_`.
- **Linear `pages_` push cost:** Pre-reserving geometrically (`4, 8, 16, ...`) avoids O(P²) growth overhead when pools span many pages.
- **Leaked non-trivial destructors in arenas:** Blocked at compile time by `static_assert(std::is_trivially_destructible_v<T>)`.

---

## 5. Putting It Together (`src/main.cpp` & Verification)

Lesson 01's `src/main.cpp` creates a 1 KB frame arena, saves a `Marker`, allocates an array of 32 floats, reports `used()`/`peak_used()`, and rewinds back to zero. Then it creates an `ObjectPool<Particle>` with 4 blocks per page, constructs two particles, prints `active_count()` and `page_count()`, and destroys both.

### Build & Run
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel
```

### Automated Tests (`tests/test_main.cpp`)
- `clock_clamping` — Carries forward Lesson 00's clock sanitization test.
- `linear_allocator_alignment_and_rewind` — Verifies 16/32/64-byte alignment, non-power-of-two rejection, `mark()`/`rewind()`, and `peak_used()`.
- `linear_allocator_oom_and_reset` — Verifies out-of-memory returns `nullptr`, overflow counts return `nullptr`, and `reset()` allows full reuse.
- `pool_allocator_reuse_and_paging` — Verifies O(1) slot reuse, multi-page growth preserving earlier pointers, foreign pointer rejection, and moved-from safety.
- `object_pool_lifecycle_and_leaks` — Verifies constructor/destructor call counts match exactly, including exception rollback when a constructor throws.

---

## 6. Hands-On Exercises

1. **`DoubleBufferedArena`:** Wrap two `LinearAllocator` instances and a `swap()` method so previous-frame draw commands remain readable on a render thread while the game thread fills the current frame's arena. *Hint:* Keep an `int active_ = 0;` index, call `arenas_[active_].reset()` inside `swap()` right after flipping `active_ ^= 1`.
2. **Debug poisoning bytes:** In Debug builds (`#ifndef NDEBUG`), `std::memset` newly allocated pool blocks to `0xCD` and freed blocks to `0xDD` (immediately *after* calling `ptr->~T()`, *before* placement-newing the free-list pointer). Any accidental read from uninitialized or freed memory stands out immediately in a debugger.
3. **High-water telemetry:** Report `frame_arena.peak_used()` alongside `Profiler` entries once you reach Lesson 03.

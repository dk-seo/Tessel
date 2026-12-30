# Lesson 01 — Memory Manager: Arenas & Paged Object Pools

- **Branch**: `tutorial-01-memory-manager`
- **Previous**: [Lesson 00 — CMake Setup](00-cmake-setup.md)
- **Next**: [Lesson 02 — StringId & Generational Handles](02-string-id-and-handles.md)

## Learning Objectives
1. Understand **memory alignment**, power-of-two rounding, and why games avoid general-purpose `new`/`delete` inside hot loops.
2. Build a **bump / frame arena (`LinearAllocator`)** with `mark()`, `rewind()`, `reset()`, and peak usage tracking.
3. Build a **paged fixed-block `PoolAllocator`** using an intrusive O(1) free list that grows without invalidating existing pointers.
4. Wrap raw blocks with **`ObjectPool<T>`** using placement new and exception-safe rollback.

## Alignment Math
CPUs require aligned addresses for SIMD/AVX loads and avoid split cache-line penalties. For any power-of-two `alignment`:

```text
align_up(value, alignment) = (value + (alignment - 1)) & ~(alignment - 1)
```

We verify `is_power_of_two(alignment)` before advancing pointers so non-power-of-two requests safely return `nullptr`.

## LinearAllocator (Frame Arena)
```text
[ used bytes ... ][ pad ][ next allocation ][ remaining free space ... ]
^buffer_          ^offset_                  ^capacity_
```
- **O(1) allocate**: align `buffer_ + offset_`, verify remaining space, bump `offset_`.
- **O(1) free**: call `rewind(marker)` for scoped scratch memory, or `reset()` at the start of every frame.
- `allocate_array<T>(count)` enforces `std::is_trivially_destructible_v<T>` at compile time because bulk reset skips individual destructors.

## PoolAllocator & ObjectPool<T>
General-purpose heaps fragment when thousands of particles, bullets, or components are allocated and freed every second. A **paged pool**:
- Splits each page into identical blocks sized `align_up(max(block_size, sizeof(void*)), block_alignment)`.
- Links free blocks **intrusively** by storing the next-free pointer *inside the unused block itself* — zero extra metadata per slot!
- Allocates a new page when `free_head_ == nullptr`, so **existing pointers remain valid forever** (unlike `std::vector` reallocation).
- Guards `deallocate(ptr)` with `owns(ptr)` so stray stack/heap pointers can never corrupt the free list.

## Key Files
- `include/tessel/core/memory.hpp` & `src/core/memory.cpp` — `is_power_of_two`, `align_up`, `LinearAllocator`, `PoolAllocator`, `ObjectPool<T>`.
- `src/main.cpp` — Demonstrates scoped arena `mark()`/`rewind()` and multi-page `ObjectPool` recycling.
- `tests/test_main.cpp` — Adds `linear_allocator_alignment_and_rewind`, `linear_allocator_oom_and_reset`, `pool_allocator_reuse_and_paging`, and `object_pool_lifecycle_and_leaks`.

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel
```

## Exercises
1. Add a `DoubleBufferedArena` that swaps between two `LinearAllocator`s each frame so previous-frame draw data stays valid for the render thread.
2. Add a debug poison fill (`0xCD` on alloc, `0xDD` on free) to `PoolAllocator` to catch use-after-free bugs immediately.

#include "test_harness.hpp"
#include "tessel/core/memory.hpp"

#include <cstdint>
#include <limits>
#include <new>
#include <vector>

TESSEL_TEST("core.memory", LinearAllocatorAlignmentAndRewind) {
    tessel::LinearAllocator arena(1024);
    EXPECT_EQ(arena.used(), 0u);
    EXPECT_EQ(arena.capacity(), 1024u);

    void* p1 = arena.allocate(1, 16);
    REQUIRE_NOT_NULL(p1);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(p1) % 16u, 0u);

    auto mark = arena.mark();
    void* p2 = arena.allocate(7, 32);
    void* p3 = arena.allocate(12, 64);
    REQUIRE_NOT_NULL(p2);
    REQUIRE_NOT_NULL(p3);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(p2) % 32u, 0u);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(p3) % 64u, 0u);
    const std::size_t peak = arena.peak_used();
    EXPECT_TRUE(peak >= arena.used() && peak > 64u);

    arena.rewind(mark);
    EXPECT_EQ(arena.used(), mark.offset);
    EXPECT_EQ(arena.peak_used(), peak);

    struct Pair { int a; float b; };
    Pair* pair = arena.make<Pair>(42, 3.5f);
    REQUIRE_NOT_NULL(pair);
    EXPECT_EQ(pair->a, 42);
    EXPECT_NEAR(pair->b, 3.5f, 1e-5f);

    float* arr = arena.allocate_array<float>(16);
    REQUIRE_NOT_NULL(arr);
    arr[0] = 1.0f;
    arr[15] = 2.0f;
    EXPECT_EQ(arr[15], 2.0f);
}

TESSEL_TEST("core.memory", LinearAllocatorOomAndReset) {
    tessel::LinearAllocator arena(128);
    EXPECT_EQ(arena.allocate(0, 16), nullptr);
    EXPECT_EQ(arena.allocate(16, 12), nullptr);
    EXPECT_EQ(arena.allocate(256, 16), nullptr);

    const std::size_t wrap_count = (std::size_t{1} << (sizeof(std::size_t) * 8 - 3)) + 1;
    EXPECT_EQ(arena.allocate_array<tessel::u64>(wrap_count), nullptr);

    void* ok = arena.allocate(64, 16);
    REQUIRE_NOT_NULL(ok);
    EXPECT_EQ(arena.allocate(100, 16), nullptr);
    EXPECT_EQ(arena.remaining(), 64u);

    arena.reset();
    EXPECT_EQ(arena.used(), 0u);
    EXPECT_EQ(arena.remaining(), 128u);
    EXPECT_TRUE(arena.allocate(128, 64) != nullptr);
}

TESSEL_TEST("core.memory", PoolAllocatorReuseAndPaging) {
    tessel::PoolAllocator pool(24, 4, 16);
    EXPECT_EQ(pool.block_size(), 32u);
    EXPECT_EQ(pool.page_count(), 0u);

    std::vector<void*> ptrs;
    for (int i = 0; i < 10; ++i) {
        void* p = pool.allocate();
        REQUIRE_NOT_NULL(p);
        EXPECT_EQ(reinterpret_cast<std::uintptr_t>(p) % 16u, 0u);
        EXPECT_TRUE(pool.owns(p));
        ptrs.push_back(p);
    }
    EXPECT_EQ(pool.page_count(), 3u);
    EXPECT_EQ(pool.capacity_blocks(), 12u);
    EXPECT_EQ(pool.active_allocations(), 10u);
    EXPECT_EQ(pool.peak_allocations(), 10u);

    int stack_var = 0;
    EXPECT_FALSE(pool.owns(&stack_var));
    pool.deallocate(&stack_var);
    EXPECT_EQ(pool.active_allocations(), 10u);

    auto* interior = static_cast<tessel::u8*>(ptrs[0]) + 1;
    EXPECT_FALSE(pool.owns(interior));
    pool.deallocate(interior);
    EXPECT_EQ(pool.active_allocations(), 10u);

    const std::size_t max_pow2 = std::size_t{1} << (sizeof(std::size_t) * 8 - 1);
    bool threw_align = false;
    try { tessel::PoolAllocator bad(16, 4, max_pow2 + 1); } catch (const std::bad_alloc&) { threw_align = true; }
    EXPECT_TRUE(threw_align);

    bool threw_round = false;
    try { tessel::PoolAllocator bad(std::numeric_limits<std::size_t>::max(), 4, 16); } catch (const std::bad_alloc&) { threw_round = true; }
    EXPECT_TRUE(threw_round);

    bool threw_page = false;
    try { tessel::PoolAllocator bad(max_pow2 + 16, 2, 16); } catch (const std::bad_alloc&) { threw_page = true; }
    EXPECT_TRUE(threw_page);

    void* recycled = ptrs[3];
    pool.deallocate(recycled);
    EXPECT_EQ(pool.active_allocations(), 9u);
    void* reacquired = pool.allocate();
    EXPECT_EQ(reacquired, recycled);
    EXPECT_EQ(pool.active_allocations(), 10u);

    for (void* p : ptrs) {
        pool.deallocate(p);
    }
    EXPECT_EQ(pool.active_allocations(), 0u);
}

TESSEL_TEST("core.memory", ObjectPoolLifecycleAndLeaks) {
    static int alive = 0;
    static int dtors = 0;
    alive = 0;
    dtors = 0;

    struct Tracked {
        int id;
        explicit Tracked(int i) : id(i) { ++alive; }
        ~Tracked() { --alive; ++dtors; }
    };

    tessel::ObjectPool<Tracked> pool(4);
    std::vector<Tracked*> objs;
    for (int i = 0; i < 9; ++i) {
        objs.push_back(pool.create(i));
    }
    EXPECT_EQ(alive, 9);
    EXPECT_EQ(pool.page_count(), 3u);
    EXPECT_EQ(pool.active_count(), 9u);
    EXPECT_EQ(pool.peak_count(), 9u);
    EXPECT_EQ(objs[5]->id, 5);

    for (Tracked* o : objs) {
        pool.destroy(o);
    }
    EXPECT_EQ(alive, 0);
    EXPECT_EQ(dtors, 9);
    EXPECT_EQ(pool.active_count(), 0u);
}

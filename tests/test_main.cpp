#include "tessel/core/clock.hpp"
#include "tessel/core/memory.hpp"
#include "tessel/core/types.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <new>
#include <vector>

namespace {
int g_failures = 0;
int g_test_failures = 0;

#define EXPECT_TRUE(cond) \
    do { if (!(cond)) { std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << ": " << #cond << '\n'; ++g_failures; ++g_test_failures; } } while (0)
#define EXPECT_EQ(a, b) \
    do { if (!((a) == (b))) { std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << ": " << #a << " != " << #b << '\n'; ++g_failures; ++g_test_failures; } } while (0)

void run_test(const char* name, void (*fn)()) {
    g_test_failures = 0;
    fn();
    std::cout << (g_test_failures == 0 ? "[PASS] " : "[FAIL] ") << name << '\n';
}

void test_clock_clamping() {
    tessel::Clock clock(1.0 / 60.0);
    clock.set_time_scale(-2.0);
    EXPECT_EQ(clock.time_scale(), 0.0);
}

void test_linear_allocator_alignment_and_rewind() {
    tessel::LinearAllocator arena(1024);
    void* p1 = arena.allocate(1, 16);
    EXPECT_TRUE(p1 != nullptr && (reinterpret_cast<std::uintptr_t>(p1) % 16u) == 0u);
    auto mark = arena.mark();
    void* p2 = arena.allocate(7, 32);
    void* p3 = arena.allocate(12, 64);
    EXPECT_TRUE(p2 != nullptr && (reinterpret_cast<std::uintptr_t>(p2) % 32u) == 0u);
    EXPECT_TRUE(p3 != nullptr && (reinterpret_cast<std::uintptr_t>(p3) % 64u) == 0u);
    const std::size_t peak = arena.peak_used();
    arena.rewind(mark);
    EXPECT_EQ(arena.used(), mark.offset);
    EXPECT_EQ(arena.peak_used(), peak);
    struct Pair { int a; float b; };
    Pair* pair = arena.make<Pair>(42, 3.5f);
    EXPECT_TRUE(pair != nullptr && pair->a == 42 && std::abs(pair->b - 3.5f) < 1e-5f);
}

void test_linear_allocator_oom_and_reset() {
    tessel::LinearAllocator arena(128);
    EXPECT_EQ(arena.allocate(0, 16), nullptr);
    EXPECT_EQ(arena.allocate(16, 12), nullptr);
    EXPECT_EQ(arena.allocate(256, 16), nullptr);
    // Reject overflowing element count before multiplying by sizeof(T)
    const std::size_t wrap_count = (std::size_t{1} << (sizeof(std::size_t) * 8 - 3)) + 1;
    EXPECT_EQ(arena.allocate_array<tessel::u64>(wrap_count), nullptr);

    EXPECT_TRUE(arena.allocate(64, 16) != nullptr);
    EXPECT_EQ(arena.allocate(100, 16), nullptr);
    arena.reset();
    EXPECT_EQ(arena.remaining(), 128u);
}

void test_pool_allocator_reuse_and_paging() {
    tessel::PoolAllocator pool(24, 4, 16);
    EXPECT_EQ(pool.block_size(), 32u);
    std::vector<void*> ptrs;
    for (int i = 0; i < 10; ++i) {
        void* p = pool.allocate();
        EXPECT_TRUE(p != nullptr && pool.owns(p));
        ptrs.push_back(p);
    }
    EXPECT_EQ(pool.page_count(), 3u);
    EXPECT_EQ(pool.active_allocations(), 10u);
    // Misaligned interior pointer must be rejected
    auto* interior = static_cast<tessel::u8*>(ptrs[0]) + 1;
    EXPECT_TRUE(!pool.owns(interior));
    pool.deallocate(interior);
    EXPECT_EQ(pool.active_allocations(), 10u);

    // Reject unrepresentable alignments, overflowing block rounding, and overflowing page sizes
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
    EXPECT_EQ(pool.allocate(), recycled);
    for (void* p : ptrs) pool.deallocate(p);
    EXPECT_EQ(pool.active_allocations(), 0u);
}

void test_object_pool_lifecycle_and_leaks() {
    static int alive = 0;
    alive = 0;
    struct Tracked {
        int id;
        explicit Tracked(int i) : id(i) { ++alive; }
        ~Tracked() { --alive; }
    };
    tessel::ObjectPool<Tracked> pool(4);
    std::vector<Tracked*> objs;
    for (int i = 0; i < 9; ++i) objs.push_back(pool.create(i));
    EXPECT_EQ(alive, 9);
    EXPECT_EQ(pool.page_count(), 3u);
    for (Tracked* o : objs) pool.destroy(o);
    EXPECT_EQ(alive, 0);
    EXPECT_EQ(pool.active_count(), 0u);
}
} // namespace

int main() {
    run_test("clock_clamping", test_clock_clamping);
    run_test("linear_allocator_alignment_and_rewind", test_linear_allocator_alignment_and_rewind);
    run_test("linear_allocator_oom_and_reset", test_linear_allocator_oom_and_reset);
    run_test("pool_allocator_reuse_and_paging", test_pool_allocator_reuse_and_paging);
    run_test("object_pool_lifecycle_and_leaks", test_object_pool_lifecycle_and_leaks);
    if (g_failures == 0) { std::cout << "Lesson 01 tests passed!\n"; return 0; }
    return 1;
}

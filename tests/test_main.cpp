#include "tessel/core/clock.hpp"
#include "tessel/core/handle.hpp"
#include "tessel/core/memory.hpp"
#include "tessel/core/string_id.hpp"
#include "tessel/core/types.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <unordered_map>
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

void test_memory() {
    tessel::LinearAllocator arena(256);
    EXPECT_TRUE(arena.allocate(32, 16) != nullptr);
    arena.reset();
    EXPECT_EQ(arena.used(), 0u);
    tessel::ObjectPool<int> pool(4);
    int* p = pool.create(7);
    EXPECT_EQ(*p, 7);
    pool.destroy(p);
    EXPECT_EQ(pool.active_count(), 0u);
}

void test_string_id_constexpr_and_interning() {
    using namespace tessel::literals;
    constexpr tessel::StringId kPlayer = "Player"_sid;
    constexpr tessel::StringId kEnemy = "Enemy"_sid;
    static_assert(kPlayer == tessel::StringId("Player"));
    static_assert(kPlayer != kEnemy);
    static_assert((""_sid).empty());

    std::unordered_map<tessel::StringId, int> table;
    table[kPlayer] = 100;
    EXPECT_EQ(table[tessel::StringId("Player")], 100);
    auto id = tessel::intern_string("GravityArena");
    EXPECT_EQ(tessel::StringInterner::instance().resolve(id), "GravityArena");
}

void test_handle_pool() {
    tessel::HandlePool<int> pool;
    auto h1 = pool.create(42);
    EXPECT_TRUE(pool.is_valid(h1));
    EXPECT_EQ(*pool.get(h1), 42);
    EXPECT_TRUE(pool.destroy(h1));
    EXPECT_TRUE(!pool.is_valid(h1));
    auto h2 = pool.create(777);
    EXPECT_EQ(h2.index, h1.index);
    EXPECT_TRUE(h2.generation != h1.generation);
    EXPECT_TRUE(!pool.is_valid(h1));
    EXPECT_EQ(*pool.get(h2), 777);
}
} // namespace

int main() {
    run_test("clock_clamping", test_clock_clamping);
    run_test("memory", test_memory);
    run_test("string_id_constexpr_and_interning", test_string_id_constexpr_and_interning);
    run_test("handle_pool", test_handle_pool);
    if (g_failures == 0) { std::cout << "Lesson 02 tests passed!\n"; return 0; }
    return 1;
}

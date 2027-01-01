#include "test_harness.hpp"
#include "tessel/core/handle.hpp"

TESSEL_TEST("core.handle", HandlePoolGenerationAndReuse) {
    tessel::HandlePool<int> pool;
    auto h1 = pool.create(42);
    auto h2 = pool.create(99);
    EXPECT_TRUE(pool.is_valid(h1));
    EXPECT_TRUE(pool.is_valid(h2));
    REQUIRE_NOT_NULL(pool.get(h1));
    REQUIRE_NOT_NULL(pool.get(h2));
    EXPECT_EQ(*pool.get(h1), 42);
    EXPECT_EQ(*pool.get(h2), 99);
    EXPECT_EQ(pool.size(), 2u);

    EXPECT_TRUE(pool.destroy(h1));
    EXPECT_FALSE(pool.is_valid(h1));
    EXPECT_EQ(pool.get(h1), nullptr);
    EXPECT_EQ(pool.size(), 1u);

    auto h3 = pool.create(777);
    EXPECT_EQ(h3.index, h1.index);
    EXPECT_NE(h3.generation, h1.generation);
    EXPECT_FALSE(pool.is_valid(h1));
    REQUIRE_NOT_NULL(pool.get(h3));
    EXPECT_EQ(*pool.get(h3), 777);
}

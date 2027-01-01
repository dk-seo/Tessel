#include "test_harness.hpp"
#include "tessel/core/string_id.hpp"

#include <unordered_map>

TESSEL_TEST("core.string_id", StringIdConstexprAndInterning) {
    using namespace tessel::literals;
    constexpr tessel::StringId kPlayer = "Player"_sid;
    constexpr tessel::StringId kPlayer2("Player");
    constexpr tessel::StringId kEnemy = "Enemy"_sid;
    constexpr tessel::StringId kEmpty = ""_sid;

    static_assert(kPlayer == kPlayer2, "StringId must match at compile time");
    static_assert(kPlayer != kEnemy, "Distinct strings must hash differently");
    static_assert(kEmpty.empty(), "Empty string must produce empty StringId");
    static_assert(tessel::fnv1a_64("Tessel") != 0u, "fnv1a_64 must be constexpr");

    std::unordered_map<tessel::StringId, int> scores;
    scores[kPlayer] = 100;
    scores[kEnemy] = 25;
    EXPECT_EQ(scores[tessel::StringId("Player")], 100);
    EXPECT_EQ(scores["Enemy"_sid], 25);

    auto id = tessel::intern_string("GravityArena");
    EXPECT_TRUE(tessel::StringInterner::instance().contains(id));
    EXPECT_EQ(tessel::StringInterner::instance().resolve(id), "GravityArena");
    EXPECT_EQ(id, "GravityArena"_sid);
}

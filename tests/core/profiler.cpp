#include "test_harness.hpp"
#include "tessel/core/profiler.hpp"

TESSEL_TEST("core.profiler", ProfilerScopes) {
    auto& prof = tessel::Profiler::instance();
    prof.reset();
    {
        TESSEL_PROFILE_SCOPE("TestUnitPass");
        volatile int sink = 0;
        for (int i = 0; i < 1000; ++i) sink += i;
    }
    const auto entry = prof.find("TestUnitPass");
    REQUIRE_TRUE(entry.has_value());
    EXPECT_EQ(entry->samples, 1u);
    EXPECT_TRUE(entry->last_ms >= 0.0);

    prof.begin_frame();
    EXPECT_TRUE(prof.find("TestUnitPass").has_value());
    prof.reset();
    EXPECT_EQ(prof.entries().size(), 0u);
}

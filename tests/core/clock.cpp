#include "test_harness.hpp"
#include "tessel/core/clock.hpp"
#include "tessel/core/types.hpp"

#include <cmath>
#include <limits>

TESSEL_TEST("core.clock", ClockClamping) {
    tessel::Clock clock(1.0 / 60.0);
    clock.set_time_scale(-2.0);
    EXPECT_EQ(clock.time_scale(), 0.0);

    clock.set_time_scale(1.5);
    EXPECT_EQ(clock.time_scale(), 1.5);

    const tessel::f64 inf = std::numeric_limits<tessel::f64>::infinity();
    const tessel::f64 nan = std::numeric_limits<tessel::f64>::quiet_NaN();
    clock.set_time_scale(inf);
    EXPECT_EQ(clock.time_scale(), 1.5);
    clock.set_time_scale(-inf);
    EXPECT_EQ(clock.time_scale(), 1.5);
    clock.set_time_scale(nan);
    EXPECT_EQ(clock.time_scale(), 1.5);

    const tessel::Clock bad_inputs[] = {
        tessel::Clock(0.0, -1.0),
        tessel::Clock(-0.5, inf),
        tessel::Clock(nan, nan)
    };
    for (tessel::Clock c : bad_inputs) {
        EXPECT_TRUE(std::isfinite(c.fixed_dt()) && c.fixed_dt() > 0.0f);
        const tessel::f32 dt = c.tick();
        EXPECT_TRUE(std::isfinite(dt) && dt >= 0.0f);
        int steps = 0;
        while (c.consume_fixed_step() && steps < 1000) ++steps;
        EXPECT_TRUE(steps < 1000);
    }
}

TESSEL_TEST("core.clock", ToLowerAscii) {
    EXPECT_EQ(tessel::to_lower("HeLLo_123!"), "hello_123!");
    EXPECT_EQ(tessel::to_lower(""), "");
}

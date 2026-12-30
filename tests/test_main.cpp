#include "tessel/core/clock.hpp"
#include "tessel/core/types.hpp"

#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <thread>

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
    EXPECT_TRUE(TESSEL_VERIFY(clock.fixed_dt() > 0.0, "fixed_dt must be positive"));
    for (tessel::Clock c : bad_inputs) {
        EXPECT_TRUE(std::isfinite(c.fixed_dt()) && c.fixed_dt() > 0.0f);
        const tessel::f32 dt = c.tick();
        EXPECT_TRUE(std::isfinite(dt) && dt >= 0.0f);
        int steps = 0;
        while (c.consume_fixed_step() && steps < 1000) ++steps;
        EXPECT_TRUE(steps < 1000);
    }
}


void test_clock_fixed_step() {
    tessel::Clock clock(1.0 / 60.0);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    clock.tick();
    int steps = 0;
    while (clock.consume_fixed_step()) ++steps;
    EXPECT_TRUE(steps >= 1);
}

void test_to_lower() {
    EXPECT_EQ(tessel::to_lower("TeSsEl_00"), "tessel_00");
}
} // namespace

int main() {
    run_test("clock_clamping", test_clock_clamping);
    run_test("clock_fixed_step", test_clock_fixed_step);
    run_test("to_lower", test_to_lower);
    if (g_failures == 0) { std::cout << "Lesson 00 tests passed!\n"; return 0; }
    return 1;
}

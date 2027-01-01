#include "test_harness.hpp"
#include "tessel/core/job_system.hpp"

#include <atomic>

TESSEL_TEST("core.job_system", JobSystemParallelFor) {
    tessel::JobSystem jobs(4);
    std::atomic<int> total{0};
    jobs.parallel_for(10000, [&](std::size_t i) {
        total.fetch_add(static_cast<int>(i % 7), std::memory_order_relaxed);
    });
    int expected = 0;
    for (std::size_t i = 0; i < 10000; ++i) expected += static_cast<int>(i % 7);
    EXPECT_EQ(total.load(), expected);
}

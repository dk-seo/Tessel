#include "tessel/core/event_bus.hpp"
#include "tessel/core/job_system.hpp"
#include "tessel/core/profiler.hpp"
#include "tessel/core/system_manager.hpp"
#include "tessel/core/types.hpp"

#include <atomic>
#include <iostream>

struct LogSystem : tessel::ISystem {
    std::string name() const override { return "LogSystem"; }
    void init() override { tessel::log_msg(tessel::LogLevel::Info, "  init LogSystem"); }
    void shutdown() override { tessel::log_msg(tessel::LogLevel::Info, "  shutdown LogSystem"); }
};

struct RenderStub : tessel::ISystem {
    std::string name() const override { return "RenderStub"; }
    void init() override { tessel::log_msg(tessel::LogLevel::Info, "  init RenderStub"); }
    void shutdown() override { tessel::log_msg(tessel::LogLevel::Info, "  shutdown RenderStub"); }
};

int main() {
    tessel::log_msg(tessel::LogLevel::Info, "Lesson 03: EventBus, JobSystem, Profiler, & SystemManager");
    tessel::SystemManager sm;
    sm.add_system<LogSystem>();
    sm.add_system<RenderStub>();
    sm.add_dependency<RenderStub, LogSystem>();
    sm.init_all();

    {
        TESSEL_PROFILE_SCOPE("ParallelSum");
        tessel::JobSystem jobs(4);
        std::atomic<int> total{0};
        jobs.parallel_for(1000, [&](std::size_t i) { total.fetch_add(static_cast<int>(i), std::memory_order_relaxed); });
        std::cout << "  parallel sum(0..999) = " << total.load() << '\n';
    }
    if (const auto e = tessel::Profiler::instance().find("ParallelSum")) {
        std::cout << "  ParallelSum took " << e->last_ms << " ms\n";
    }
    sm.shutdown_all();
    return 0;
}

#include "tessel/core/clock.hpp"
#include "tessel/core/event_bus.hpp"
#include "tessel/core/handle.hpp"
#include "tessel/core/job_system.hpp"
#include "tessel/core/memory.hpp"
#include "tessel/core/profiler.hpp"
#include "tessel/core/string_id.hpp"
#include "tessel/core/system_manager.hpp"
#include "tessel/core/types.hpp"

#include <atomic>
#include <iostream>
#include <string>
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

void test_event_bus() {
    struct TestEvt { int value = 0; };
    tessel::EventBus bus;
    int sum = 0;
    {
        auto s1 = bus.subscribe<TestEvt>([&](const TestEvt& e) { sum += e.value; });
        auto s2 = bus.subscribe<TestEvt>([&](const TestEvt& e) { sum += e.value * 2; });
        bus.publish(TestEvt{5});
        EXPECT_EQ(sum, 15);
    }
    bus.publish(TestEvt{10});
    EXPECT_EQ(sum, 15);
}

void test_event_bus_lifetime() {
    struct Evt { int x = 0; };
    tessel::EventBus::Subscription sub;
    int count = 0;
    {
        tessel::EventBus bus;
        sub = bus.subscribe<Evt>([&](const Evt&) { ++count; });
        bus.publish(Evt{1});
        tessel::EventBus::Subscription self_sub;
        self_sub = bus.subscribe<Evt>([&](const Evt&) { ++count; self_sub.reset(); });
        bus.publish(Evt{2});
        bus.publish(Evt{3});
        EXPECT_EQ(count, 4);
    }
    sub.reset();
    EXPECT_TRUE(true);
}

void test_job_system() {
    tessel::JobSystem jobs(4);
    std::atomic<int> total{0};
    jobs.parallel_for(10000, [&](std::size_t i) { total.fetch_add(static_cast<int>(i % 7), std::memory_order_relaxed); });
    int expected = 0;
    for (std::size_t i = 0; i < 10000; ++i) expected += static_cast<int>(i % 7);
    EXPECT_EQ(total.load(), expected);
}

void test_profiler_scopes() {
    auto& prof = tessel::Profiler::instance();
    prof.reset();
    {
        TESSEL_PROFILE_SCOPE("TestUnitPass");
        volatile int sink = 0;
        for (int i = 0; i < 1000; ++i) sink += i;
    }
    EXPECT_TRUE(prof.find("TestUnitPass").has_value());
    prof.begin_frame();
    EXPECT_TRUE(prof.find("TestUnitPass").has_value());
    prof.reset();
    EXPECT_EQ(prof.entries().size(), 0u);
}

void test_system_manager() {
    static std::vector<std::string> log;
    log.clear();
    struct SysA : tessel::ISystem {
        std::string name() const override { return "A"; }
        void init() override { log.push_back("init_A"); }
        void shutdown() override { log.push_back("shut_A"); }
    };
    struct SysB : tessel::ISystem {
        std::string name() const override { return "B"; }
        void init() override { log.push_back("init_B"); }
        void shutdown() override { log.push_back("shut_B"); }
    };
    struct SysC : tessel::ISystem {
        std::string name() const override { return "C"; }
        void init() override { log.push_back("init_C"); }
        void shutdown() override { log.push_back("shut_C"); }
    };
    tessel::SystemManager sm;
    sm.add_system<SysA>(); sm.add_system<SysB>(); sm.add_system<SysC>();
    sm.add_dependency<SysA, SysB>(); sm.add_dependency<SysB, SysC>();
    EXPECT_TRUE(sm.init_all());
    sm.shutdown_all();
    EXPECT_EQ(log.size(), 6u);
    EXPECT_EQ(log[0], "init_C"); EXPECT_EQ(log[2], "init_A");
    EXPECT_EQ(log[3], "shut_A"); EXPECT_EQ(log[5], "shut_C");

    tessel::SystemManager cyclic;
    cyclic.add_system<SysA>(); cyclic.add_system<SysB>();
    cyclic.add_dependency<SysA, SysB>(); cyclic.add_dependency<SysB, SysA>();
    EXPECT_TRUE(!cyclic.resolve_order());
}

void test_system_manager_duplicate() {
    static int init_count = 0;
    init_count = 0;
    struct DupSys : tessel::ISystem {
        std::string name() const override { return "Dup"; }
        void init() override { ++init_count; }
    };
    tessel::SystemManager sm;
    sm.add_system<DupSys>(); sm.add_system<DupSys>();
    EXPECT_TRUE(sm.resolve_order() && sm.init_all());
    EXPECT_EQ(init_count, 1);
    sm.shutdown_all();
}
} // namespace

int main() {
    run_test("event_bus", test_event_bus);
    run_test("event_bus_lifetime", test_event_bus_lifetime);
    run_test("job_system", test_job_system);
    run_test("profiler_scopes", test_profiler_scopes);
    run_test("system_manager", test_system_manager);
    run_test("system_manager_duplicate", test_system_manager_duplicate);
    if (g_failures == 0) { std::cout << "Lesson 03 tests passed!\n"; return 0; }
    return 1;
}

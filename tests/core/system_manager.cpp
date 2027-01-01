#include "test_harness.hpp"
#include "tessel/core/system_manager.hpp"

#include <string>
#include <vector>

TESSEL_TEST("core.system_manager", SystemManagerTopologicalOrderAndCycle) {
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
    sm.add_system<SysA>();
    sm.add_system<SysB>();
    sm.add_system<SysC>();
    sm.add_dependency<SysA, SysB>();
    sm.add_dependency<SysB, SysC>();
    EXPECT_TRUE(sm.init_all());
    sm.shutdown_all();

    REQUIRE_EQ(log.size(), 6u);
    EXPECT_EQ(log[0], "init_C");
    EXPECT_EQ(log[1], "init_B");
    EXPECT_EQ(log[2], "init_A");
    EXPECT_EQ(log[3], "shut_A");
    EXPECT_EQ(log[4], "shut_B");
    EXPECT_EQ(log[5], "shut_C");

    tessel::SystemManager cyclic;
    cyclic.add_system<SysA>();
    cyclic.add_system<SysB>();
    cyclic.add_dependency<SysA, SysB>();
    cyclic.add_dependency<SysB, SysA>();
    EXPECT_FALSE(cyclic.resolve_order());
}

TESSEL_TEST("core.system_manager", SystemManagerDuplicateRegistration) {
    static int init_count = 0;
    init_count = 0;
    struct DupSys : tessel::ISystem {
        std::string name() const override { return "Dup"; }
        void init() override { ++init_count; }
    };
    tessel::SystemManager sm;
    sm.add_system<DupSys>();
    sm.add_system<DupSys>();
    EXPECT_TRUE(sm.resolve_order());
    EXPECT_TRUE(sm.init_all());
    EXPECT_EQ(init_count, 1);
    sm.shutdown_all();
}

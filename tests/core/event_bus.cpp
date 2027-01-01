#include "test_harness.hpp"
#include "tessel/core/event_bus.hpp"

TESSEL_TEST("core.event_bus", EventBusPublishAndUnsubscribe) {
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

TESSEL_TEST("core.event_bus", EventBusLifetimeOutlivesBus) {
    struct Evt { int x = 0; };
    tessel::EventBus::Subscription sub;
    int count = 0;
    {
        tessel::EventBus bus;
        sub = bus.subscribe<Evt>([&](const Evt&) { ++count; });
        bus.publish(Evt{1});
        EXPECT_EQ(count, 1);

        tessel::EventBus::Subscription self_sub;
        self_sub = bus.subscribe<Evt>([&](const Evt&) {
            ++count;
            self_sub.reset();
        });
        bus.publish(Evt{2});
        bus.publish(Evt{3});
        EXPECT_EQ(count, 4);
    }
    sub.reset();
    EXPECT_TRUE(true);
}

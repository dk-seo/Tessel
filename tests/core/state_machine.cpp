#include "test_harness.hpp"
#include "tessel/core/state_machine.hpp"

#include <string>
#include <vector>

TESSEL_TEST("core.state", LifecycleAndTransparency) {
    static std::vector<std::string> log;
    log.clear();

    struct LoggedState : tessel::IGameState {
        std::string label;
        bool trans_update = false;
        bool trans_draw = false;
        LoggedState(std::string l, bool tu = false, bool td = false)
            : label(std::move(l)), trans_update(tu), trans_draw(td) {}
        std::string name() const override { return label; }
        void on_enter() override { log.push_back("enter:" + label); }
        void on_exit() override { log.push_back("exit:" + label); }
        void on_pause() override { log.push_back("pause:" + label); }
        void on_resume() override { log.push_back("resume:" + label); }
        void on_update(tessel::f32) override { log.push_back("update:" + label); }
        void on_draw(tessel::f32) override { log.push_back("draw:" + label); }
        bool transparent_update() const override { return trans_update; }
        bool transparent_draw() const override { return trans_draw; }
    };

    tessel::StateStack stack;
    stack.push<LoggedState>("Menu");
    stack.push<LoggedState>("Overlay", false, true);
    stack.apply_pending();

    REQUIRE_EQ(stack.size(), 2u);
    EXPECT_EQ(log[0], "enter:Menu");
    EXPECT_EQ(log[1], "pause:Menu");
    EXPECT_EQ(log[2], "enter:Overlay");

    log.clear();
    stack.update(1.0f / 60.0f);
    stack.draw(1.0f / 60.0f);
    REQUIRE_EQ(log.size(), 3u);
    EXPECT_EQ(log[0], "update:Overlay");
    EXPECT_EQ(log[1], "draw:Menu");
    EXPECT_EQ(log[2], "draw:Overlay");

    log.clear();
    stack.replace<LoggedState>("Game");
    stack.apply_pending();
    REQUIRE_EQ(log.size(), 2u);
    EXPECT_EQ(log[0], "exit:Overlay");
    EXPECT_EQ(log[1], "enter:Game");

    log.clear();
    stack.pop();
    stack.apply_pending();
    REQUIRE_EQ(log.size(), 2u);
    EXPECT_EQ(log[0], "exit:Game");
    EXPECT_EQ(log[1], "resume:Menu");
}

TESSEL_TEST("core.state", DeferredSelfTransition) {
    struct SelfPopState : tessel::IGameState {
        tessel::StateStack* stack;
        int ticks = 0;
        explicit SelfPopState(tessel::StateStack* s) : stack(s) {}
        std::string name() const override { return "SelfPop"; }
        void on_update(tessel::f32) override {
            ++ticks;
            stack->pop();
        }
    };
    struct BootState : tessel::IGameState {
        tessel::StateStack* stack;
        bool replaced = false;
        explicit BootState(tessel::StateStack* s) : stack(s) {}
        std::string name() const override { return "Boot"; }
        void on_update(tessel::f32) override {
            if (!replaced) {
                replaced = true;
                stack->replace<SelfPopState>(stack);
            }
        }
    };

    tessel::StateStack stack;
    stack.push<BootState>(&stack);
    stack.update(1.0f / 60.0f);
    REQUIRE_EQ(stack.size(), 1u);
    EXPECT_EQ(stack.top()->name(), "SelfPop");

    stack.update(1.0f / 60.0f);
    EXPECT_TRUE(stack.empty());
}

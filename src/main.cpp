#include "tessel/core/state_machine.hpp"
#include "tessel/core/types.hpp"

#include <iostream>

struct TitleState : tessel::IGameState {
    std::string name() const override { return "Title"; }
    void on_enter() override { std::cout << "  enter Title\n"; }
    void on_pause() override { std::cout << "  pause Title\n"; }
    void on_exit() override { std::cout << "  exit Title\n"; }
};

struct PauseOverlay : tessel::IGameState {
    std::string name() const override { return "PauseOverlay"; }
    bool transparent_draw() const override { return true; }
    void on_enter() override { std::cout << "  enter PauseOverlay\n"; }
    void on_draw(tessel::f32) override { std::cout << "  draw PauseOverlay (over Title)\n"; }
    void on_exit() override { std::cout << "  exit PauseOverlay\n"; }
};

int main() {
    tessel::log_msg(tessel::LogLevel::Info, "Lesson 05: Reflection, XML Serialization, & StateStack");
    tessel::StateStack stack;
    stack.push<TitleState>();
    stack.push<PauseOverlay>();
    stack.apply_pending();
    stack.draw(1.0f / 60.0f);
    return 0;
}

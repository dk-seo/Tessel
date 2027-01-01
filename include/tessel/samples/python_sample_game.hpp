#pragma once

#include "tessel/core/event_bus.hpp"
#include "tessel/samples/sample_game.hpp"

#include <string>

namespace tessel {

class PythonSampleGame : public ISampleGame {
public:
    std::string id() const override { return "python"; }
    std::string name() const override { return "Python Cyber Grid (Scripted)"; }
    std::string description() const override {
        return "Sample game written in Python 3 via pybind11 & TypeRegistry v2.";
    }
    std::string controls_hint() const override {
        return "WASD/Arrows: Move  |  Space: Phase Dash  |  F10: Hot-Reload Python Scripts";
    }

    void on_enter(SampleContext& ctx) override;
    void on_update(f32 dt) override;
    void on_draw_hud() override;
    void on_exit() override;
    void reset_camera() override;

    i32 score() const;
    i32 lives() const;
    i32 wave() const;

private:
    SampleContext* ctx_ = nullptr;
    EventBus::Subscription score_sub_;
};

} // namespace tessel

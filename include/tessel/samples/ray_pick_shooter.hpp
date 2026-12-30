#pragma once

#include "tessel/core/ecs.hpp"
#include "tessel/samples/sample_game.hpp"

#include <random>
#include <vector>

namespace tessel {

class RayPickShooterSample : public ISampleGame {
public:
    std::string id() const override { return "gallery"; }
    std::string name() const override { return "3D Raycast Gallery"; }
    std::string description() const override {
        return "Screen-to-world raycasting & rotated OBB picking with dynamic flash lights.";
    }
    std::string controls_hint() const override {
        return "Left Click: Shoot Target  |  RMB/MMB/Scroll: Camera  |  R: Restart";
    }

    void on_enter(SampleContext& ctx) override;
    void on_update(f32 dt) override;
    void on_draw(f32 dt) override;
    void on_draw_hud() override;
    void on_exit() override;
    void reset_camera() override;

    i32 score() const { return score_; }
    i32 hits() const { return hits_; }
    i32 shots() const { return shots_; }
    std::size_t active_flashes() const { return flashes_.size(); }
    bool round_over() const { return round_over_; }

private:
    struct Target {
        Entity* entity = nullptr;
        Vec3 base_pos{0.0f};
        f32 phase = 0.0f;
        f32 bob_amp = 1.0f;
        f32 sway_amp = 2.0f;
        f32 speed = 1.2f;
        bool golden = false;
    };

    struct FlashLight {
        Vec3 pos{0.0f};
        Vec4 color{1.0f, 0.8f, 0.3f, 8.0f};
        f32 life = 0.0f;
    };

    void spawn_target(std::size_t slot);
    void shoot_at_cursor();

    SampleContext* ctx_ = nullptr;
    std::vector<Target> targets_;
    std::vector<FlashLight> flashes_;
    std::mt19937 rng_{2026};

    f32 time_ = 0.0f;
    f32 time_left_ = 45.0f;
    i32 score_ = 0;
    i32 combo_ = 0;
    i32 hits_ = 0;
    i32 shots_ = 0;
    bool round_over_ = false;
};

} // namespace tessel

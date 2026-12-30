#pragma once

#include "tessel/core/ecs.hpp"
#include "tessel/samples/sample_game.hpp"

#include <vector>

namespace tessel {

class BrickBreakerSample : public ISampleGame {
public:
    std::string id() const override { return "breakout"; }
    std::string name() const override { return "3D Deferred Breakout"; }
    std::string description() const override {
        return "Dynamic ECS brick destruction with a moving point-light ball & specular walls.";
    }
    std::string controls_hint() const override {
        return "A/D or Left/Right: Paddle  |  Space: Launch Ball  |  RMB/MMB: Camera";
    }

    void on_enter(SampleContext& ctx) override;
    void on_update(f32 dt) override;
    void on_draw_hud() override;
    void on_exit() override;
    void reset_camera() override;

    i32 score() const { return score_; }
    i32 balls_left() const { return balls_left_; }
    std::size_t bricks_remaining() const { return bricks_.size(); }
    bool game_over() const { return game_over_; }

private:
    struct Brick {
        Entity* entity = nullptr;
        i32 hp = 1;
        std::string color_mat;
        Vec4 burst_color{1.0f};
    };

    void spawn_wave();
    void reset_ball();

    SampleContext* ctx_ = nullptr;
    Entity* paddle_ = nullptr;
    Entity* ball_ = nullptr;
    std::vector<Brick> bricks_;

    f32 half_width_ = 10.5f;
    f32 top_z_ = -11.0f;
    f32 paddle_z_ = 9.5f;
    f32 paddle_half_w_ = 2.1f;
    f32 ball_radius_ = 0.35f;
    Vec3 ball_vel_{0.0f};
    bool ball_launched_ = false;
    f32 base_speed_ = 14.0f;

    i32 score_ = 0;
    i32 combo_ = 0;
    i32 balls_left_ = 3;
    i32 wave_ = 1;
    bool game_over_ = false;
};

} // namespace tessel

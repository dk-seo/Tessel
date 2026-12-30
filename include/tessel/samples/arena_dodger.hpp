#pragma once

#include "tessel/core/ecs.hpp"
#include "tessel/samples/sample_game.hpp"

#include <random>
#include <vector>

namespace tessel {

class ArenaDodgerSample : public ISampleGame {
public:
    std::string id() const override { return "arena"; }
    std::string name() const override { return "Gravity Arena"; }
    std::string description() const override {
        return "Deferred multi-light arena with central gravity, ESM shadows, SSAO, & particles.";
    }
    std::string controls_hint() const override {
        return "WASD/Arrows: Move  |  Space: Dash  |  RMB/MMB/Scroll: Camera";
    }

    void on_enter(SampleContext& ctx) override;
    void on_update(f32 dt) override;
    void on_draw_hud() override;
    void on_exit() override;
    void reset_camera() override;

    // Accessors for unit tests
    i32 score() const { return score_; }
    i32 lives() const { return lives_; }
    bool game_over() const { return game_over_; }

private:
    struct Hazard {
        Entity* entity = nullptr;
        f32 angle = 0.0f;
        f32 orbit_radius = 6.0f;
        f32 orbit_speed = 1.0f;
        bool chaser = false;
    };

    void spawn_orb();
    void handle_player_hit();

    SampleContext* ctx_ = nullptr;
    Entity* player_ = nullptr;
    Entity* vortex_core_ = nullptr;
    Entity* accretion_ = nullptr;
    Entity* orb_ = nullptr;
    std::vector<Entity*> pillars_;
    std::vector<Hazard> hazards_;

    std::mt19937 rng_{42};
    f32 arena_radius_ = 16.5f;
    f32 time_ = 0.0f;
    f32 player_speed_ = 11.0f;
    f32 dash_timer_ = 0.0f;
    f32 dash_cooldown_ = 0.0f;
    Vec3 dash_dir_{0.0f, 0.0f, -1.0f};
    f32 invuln_timer_ = 0.0f;

    i32 score_ = 0;
    i32 streak_ = 0;
    i32 lives_ = 3;
    bool game_over_ = false;
};

} // namespace tessel

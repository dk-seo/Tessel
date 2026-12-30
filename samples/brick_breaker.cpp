#include "tessel/samples/brick_breaker.hpp"
#include "tessel/core/event_bus.hpp"
#include "tessel/engine/components.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/render/asset_manager.hpp"
#include "tessel/render/camera.hpp"
#include "tessel/render/deferred_renderer.hpp"

#include <GLFW/glfw3.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace tessel {

void BrickBreakerSample::reset_camera() {
    if (!ctx_ || !ctx_->camera) return;
    ctx_->camera->set_position(Vec3{0.0f, 22.5f, 18.0f});
    ctx_->camera->set_target(Vec3{0.0f, 0.0f, 0.5f});
    ctx_->camera->set_up(Vec3{0.0f, 1.0f, 0.0f});
    ctx_->camera->update_view();
}

void BrickBreakerSample::on_enter(SampleContext& ctx) {
    ctx_ = &ctx;
    bricks_.clear();
    score_ = 0;
    combo_ = 0;
    balls_left_ = 3;
    wave_ = 1;
    game_over_ = false;
    base_speed_ = 14.0f;

    if (ctx_->renderer) {
        auto& s = ctx_->renderer->settings();
        s.sun.direction = glm::normalize(Vec3{-0.35f, -0.9f, -0.25f});
        s.sun.color = Vec4{0.95f, 0.96f, 1.0f, 1.9f};
        s.ambient = Vec4{0.48f, 0.54f, 0.70f, 1.0f};
    }

    auto make_box = [&](const std::string& name, const std::string& tag,
                        const std::string& mesh, const std::string& mat,
                        const Vec3& pos, const Vec3& scale) -> Entity* {
        Entity* e = ctx_->world->create_entity(name, tag);
        auto* tc = e->add_component<TransformComponent>();
        tc->position = pos;
        tc->scale = scale;
        auto* mr = e->add_component<MeshRendererComponent>(ctx_->renderer, ctx_->assets);
        mr->mesh_name = mesh;
        mr->material_name = mat;
        return e;
    };

    // Board & side walls
    make_box("BoardFloor", "Floor", "Cube", "FloorGrid", Vec3{0.0f, -0.5f, 0.0f}, Vec3{23.0f, 1.0f, 25.0f});
    make_box("WallLeft",  "Wall", "Cube", "WallSlate", Vec3{-half_width_ - 0.5f, 0.6f, 0.0f}, Vec3{1.0f, 1.2f, 25.0f});
    make_box("WallRight", "Wall", "Cube", "WallSlate", Vec3{ half_width_ + 0.5f, 0.6f, 0.0f}, Vec3{1.0f, 1.2f, 25.0f});
    make_box("WallTop",   "Wall", "Cube", "WallSlate", Vec3{0.0f, 0.6f, top_z_ - 0.5f}, Vec3{23.0f, 1.2f, 1.0f});

    // Metallic paddle
    paddle_ = make_box("Paddle", "Paddle", "Cube", "PaddleSteel",
                       Vec3{0.0f, 0.55f, paddle_z_}, Vec3{paddle_half_w_ * 2.0f, 0.8f, 0.9f});
    paddle_->add_component<BoxColliderComponent>()->tag = "Paddle";

    // Luminous energy ball carrying a live deferred point light
    ball_ = make_box("EnergyBall", "Ball", "Sphere", "BallEnergy",
                     Vec3{0.0f, 0.65f, paddle_z_ - 1.1f}, Vec3{ball_radius_ * 2.0f});
    auto* bl = ball_->add_component<PointLightComponent>(ctx_->renderer);
    bl->color = Vec4{0.4f, 0.95f, 1.0f, 5.5f};
    bl->radius = 16.0f;
    bl->offset = Vec3{0.0f, 0.7f, 0.0f};

    spawn_wave();
    reset_ball();

    ctx_->world->init_all();
    reset_camera();
}

void BrickBreakerSample::spawn_wave() {
    bricks_.clear();
    if (!ctx_ || !ctx_->world) return;
    const char* row_mats[4] = {"BrickCoral", "BrickAmber", "BrickEmerald", "BrickCobalt"};
    const Vec4 row_bursts[4] = {
        {1.0f, 0.35f, 0.38f, 1.0f},
        {1.0f, 0.72f, 0.22f, 1.0f},
        {0.25f, 0.92f, 0.55f, 1.0f},
        {0.30f, 0.62f, 1.00f, 1.0f}
    };

    const int rows = 4;
    const int cols = 8;
    const f32 brick_w = 2.15f;
    const f32 brick_d = 0.85f;
    const f32 gap_x = 0.28f;
    const f32 gap_z = 0.75f;
    const f32 start_x = -0.5f * static_cast<f32>(cols - 1) * (brick_w + gap_x);
    const f32 start_z = -8.5f;

    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            const Vec3 pos{
                start_x + static_cast<f32>(c) * (brick_w + gap_x),
                0.55f,
                start_z + static_cast<f32>(r) * (brick_d + gap_z)
            };
            Entity* e = ctx_->world->create_entity(
                "Brick_" + std::to_string(r) + "_" + std::to_string(c), "Brick");
            auto* tc = e->add_component<TransformComponent>();
            tc->position = pos;
            tc->scale = Vec3{brick_w, 0.9f, brick_d};
            auto* mr = e->add_component<MeshRendererComponent>(ctx_->renderer, ctx_->assets);
            mr->mesh_name = "Cube";
            mr->material_name = row_mats[r];
            e->add_component<BoxColliderComponent>()->tag = "Brick";

            Brick b;
            b.entity = e;
            b.hp = (r == 0) ? 2 : 1; // Top row requires 2 hits
            b.color_mat = row_mats[r];
            b.burst_color = row_bursts[r];
            e->init_components();
            bricks_.push_back(b);
        }
    }
}

void BrickBreakerSample::reset_ball() {
    ball_launched_ = false;
    combo_ = 0;
    ball_vel_ = Vec3{0.0f};
    if (paddle_ && ball_) {
        const Vec3 pp = paddle_->get_component<TransformComponent>()->position;
        ball_->get_component<TransformComponent>()->position = Vec3{pp.x, 0.65f, paddle_z_ - 1.05f};
    }
}

void BrickBreakerSample::on_update(f32 dt) {
    if (!ctx_ || game_over_ || !paddle_ || !ball_) return;

    auto* ptc = paddle_->get_component<TransformComponent>();
    auto* btc = ball_->get_component<TransformComponent>();

    // Paddle control
    f32 move_x = 0.0f;
    if (!ctx_->ui_captures_keyboard && ctx_->input && !ctx_->input->is_mouse_down(GLFW_MOUSE_BUTTON_RIGHT)) {
        if (ctx_->input->is_key_down(GLFW_KEY_A) || ctx_->input->is_key_down(GLFW_KEY_LEFT)) move_x -= 1.0f;
        if (ctx_->input->is_key_down(GLFW_KEY_D) || ctx_->input->is_key_down(GLFW_KEY_RIGHT)) move_x += 1.0f;

        if (!ball_launched_ && ctx_->input->is_key_triggered(GLFW_KEY_SPACE)) {
            ball_launched_ = true;
            const f32 speed = base_speed_ + static_cast<f32>(wave_ - 1) * 1.5f;
            ball_vel_ = glm::normalize(Vec3{0.42f, 0.0f, -1.0f}) * speed;
        }
    }

    const f32 max_px = half_width_ - paddle_half_w_ - 0.1f;
    ptc->position.x = std::clamp(ptc->position.x + move_x * 16.5f * dt, -max_px, max_px);

    if (!ball_launched_) {
        btc->position = Vec3{ptc->position.x, 0.65f, paddle_z_ - 1.05f};
        return;
    }

    btc->position += ball_vel_ * dt;

    // Wall bounces
    if (btc->position.x - ball_radius_ < -half_width_) {
        btc->position.x = -half_width_ + ball_radius_;
        ball_vel_.x = std::abs(ball_vel_.x);
    } else if (btc->position.x + ball_radius_ > half_width_) {
        btc->position.x = half_width_ - ball_radius_;
        ball_vel_.x = -std::abs(ball_vel_.x);
    }
    if (btc->position.z - ball_radius_ < top_z_) {
        btc->position.z = top_z_ + ball_radius_;
        ball_vel_.z = std::abs(ball_vel_.z);
    }

    // Paddle bounce
    const AABB ball_box{
        btc->position - Vec3{ball_radius_},
        btc->position + Vec3{ball_radius_}
    };
    const AABB paddle_box{
        ptc->position - Vec3{paddle_half_w_, 0.5f, 0.55f},
        ptc->position + Vec3{paddle_half_w_, 0.5f, 0.55f}
    };
    if (ball_vel_.z > 0.0f && ball_box.intersects(paddle_box)) {
        const f32 hit_norm = std::clamp((btc->position.x - ptc->position.x) / paddle_half_w_, -1.0f, 1.0f);
        const f32 speed = glm::length(ball_vel_);
        Vec3 dir = glm::normalize(Vec3{hit_norm * 0.85f, 0.0f, -1.0f});
        ball_vel_ = dir * speed;
        btc->position.z = ptc->position.z - 0.55f - ball_radius_ - 0.02f;
        combo_ = 0;
        if (ctx_->renderer) {
            ctx_->renderer->spawn_particle_burst(btc->position, Vec4{0.4f, 0.95f, 1.0f, 1.0f}, 10);
        }
    }

    // Brick collisions
    for (std::size_t i = 0; i < bricks_.size(); ++i) {
        auto& brick = bricks_[i];
        auto* b_tc = brick.entity->get_component<TransformComponent>();
        const Vec3 half = b_tc->scale * 0.5f;
        const AABB brick_box{b_tc->position - half, b_tc->position + half};
        if (ball_box.intersects(brick_box)) {
            const Vec3 delta = btc->position - b_tc->position;
            const f32 ox = (half.x + ball_radius_) - std::abs(delta.x);
            const f32 oz = (half.z + ball_radius_) - std::abs(delta.z);
            if (ox < oz) {
                const f32 sign = (delta.x >= 0.0f) ? 1.0f : -1.0f;
                ball_vel_.x = sign * std::abs(ball_vel_.x);
                btc->position.x = b_tc->position.x + sign * (half.x + ball_radius_ + 0.01f);
            } else {
                const f32 sign = (delta.z >= 0.0f) ? 1.0f : -1.0f;
                ball_vel_.z = sign * std::abs(ball_vel_.z);
                btc->position.z = b_tc->position.z + sign * (half.z + ball_radius_ + 0.01f);
            }

            --brick.hp;
            ++combo_;
            const i32 gained = 50 * combo_;
            score_ += gained;
            if (ctx_->events) {
                ctx_->events->publish(SampleScoreEvent{id(), gained, score_});
            }
            if (ctx_->renderer) {
                ctx_->renderer->spawn_particle_burst(b_tc->position, brick.burst_color, 18);
            }

            if (brick.hp <= 0) {
                ctx_->world->destroy_entity(brick.entity->id());
                bricks_.erase(bricks_.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                brick.entity->get_component<MeshRendererComponent>()->material_name = "BrickAmber";
            }
            break;
        }
    }

    // Wave clear
    if (bricks_.empty()) {
        ++wave_;
        spawn_wave();
        reset_ball();
        return;
    }

    // Bottom out
    if (btc->position.z > paddle_z_ + 2.8f) {
        --balls_left_;
        if (balls_left_ <= 0) {
            game_over_ = true;
            ball_launched_ = false;
        } else {
            reset_ball();
        }
    }
}

void BrickBreakerSample::on_draw_hud() {
    ImGui::Text("Score: %d  |  Wave: %d  |  Balls: %d  |  Bricks: %zu",
                score_, wave_, balls_left_, bricks_.size());
    if (!ball_launched_ && !game_over_) {
        ImGui::TextColored(ImVec4(0.45f, 0.95f, 1.0f, 1.0f), "Press SPACE to launch ball");
    }
    if (game_over_) {
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "GAME OVER - Press R to Restart");
    }
}

void BrickBreakerSample::on_exit() {
    bricks_.clear();
    paddle_ = ball_ = nullptr;
    ctx_ = nullptr;
}

} // namespace tessel

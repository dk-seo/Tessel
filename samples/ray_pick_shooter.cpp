#include "tessel/samples/ray_pick_shooter.hpp"
#include "tessel/core/collision.hpp"
#include "tessel/core/event_bus.hpp"
#include "tessel/engine/components.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/platform/window.hpp"
#include "tessel/render/asset_manager.hpp"
#include "tessel/render/camera.hpp"
#include "tessel/render/deferred_renderer.hpp"

#include <GLFW/glfw3.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace tessel {

void RayPickShooterSample::reset_camera() {
    if (!ctx_ || !ctx_->camera) return;
    ctx_->camera->set_position(Vec3{0.0f, 5.5f, 17.0f});
    ctx_->camera->set_target(Vec3{0.0f, 3.5f, -4.0f});
    ctx_->camera->set_up(Vec3{0.0f, 1.0f, 0.0f});
    ctx_->camera->update_view();
}

void RayPickShooterSample::on_enter(SampleContext& ctx) {
    ctx_ = &ctx;
    targets_.clear();
    flashes_.clear();
    time_ = 0.0f;
    time_left_ = 45.0f;
    score_ = 0;
    combo_ = 0;
    hits_ = 0;
    shots_ = 0;
    round_over_ = false;
    rng_.seed(2026);

    if (ctx_->renderer) {
        auto& s = ctx_->renderer->settings();
        s.sun.direction = glm::normalize(Vec3{-0.4f, -0.75f, -0.5f});
        s.sun.color = Vec4{1.0f, 0.96f, 0.9f, 2.1f};
        s.ambient = Vec4{0.52f, 0.58f, 0.72f, 1.0f};
    }

    auto make_prop = [&](const std::string& name, const std::string& mesh, const std::string& mat,
                         const Vec3& pos, const Vec3& scale) -> Entity* {
        Entity* e = ctx_->world->create_entity(name, "Prop");
        auto* tc = e->add_component<TransformComponent>();
        tc->position = pos;
        tc->scale = scale;
        auto* mr = e->add_component<MeshRendererComponent>(ctx_->renderer, ctx_->assets);
        mr->mesh_name = mesh;
        mr->material_name = mat;
        return e;
    };

    // Gallery floor, back wall, and depth pedestals
    make_prop("GalleryFloor", "Cube", "GalleryFloor", Vec3{0.0f, -0.5f, -2.0f}, Vec3{32.0f, 1.0f, 30.0f});
    make_prop("BackWall", "Cube", "WallSlate", Vec3{0.0f, 6.0f, -16.0f}, Vec3{32.0f, 13.0f, 1.0f});

    for (int i = 0; i < 5; ++i) {
        const f32 x = -10.0f + static_cast<f32>(i) * 5.0f;
        const f32 z = (i % 2 == 0) ? -4.0f : -10.0f;
        make_prop("Pedestal_" + std::to_string(i), "Cylinder", "PedestalDark",
                  Vec3{x, 1.2f, z}, Vec3{1.8f, 2.4f, 1.8f});
    }

    // Accent gallery overhead light
    Entity* key_light = ctx_->world->create_entity("GalleryLight", "Light");
    key_light->add_component<TransformComponent>()->position = Vec3{0.0f, 11.0f, 2.0f};
    auto* pl = key_light->add_component<PointLightComponent>(ctx_->renderer);
    pl->color = Vec4{0.75f, 0.88f, 1.0f, 4.5f};
    pl->radius = 32.0f;

    targets_.resize(6);
    for (std::size_t i = 0; i < targets_.size(); ++i) {
        spawn_target(i);
    }

    ctx_->world->init_all();
    reset_camera();
}

void RayPickShooterSample::spawn_target(std::size_t slot) {
    if (!ctx_ || !ctx_->world || slot >= targets_.size()) return;
    if (targets_[slot].entity) {
        ctx_->world->destroy_entity(targets_[slot].entity->id());
        targets_[slot].entity = nullptr;
    }

    std::uniform_real_distribution<f32> x_dist(-9.0f, 9.0f);
    std::uniform_real_distribution<f32> y_dist(2.5f, 7.5f);
    std::uniform_real_distribution<f32> z_dist(-12.5f, -1.5f);
    std::uniform_real_distribution<f32> phase_dist(0.0f, 6.2831853f);
    std::uniform_real_distribution<f32> speed_dist(0.9f, 2.1f);
    std::uniform_int_distribution<int> gold_dist(0, 3);

    Target t;
    t.base_pos = Vec3{x_dist(rng_), y_dist(rng_), z_dist(rng_)};
    t.phase = phase_dist(rng_);
    t.bob_amp = 0.8f;
    t.sway_amp = 2.2f;
    t.speed = speed_dist(rng_);
    t.golden = (gold_dist(rng_) == 0);

    Entity* e = ctx_->world->create_entity("Target_" + std::to_string(slot), "Target");
    auto* tc = e->add_component<TransformComponent>();
    tc->position = t.base_pos;
    tc->scale = t.golden ? Vec3{1.25f} : Vec3{1.65f};
    auto* mr = e->add_component<MeshRendererComponent>(ctx_->renderer, ctx_->assets);
    mr->mesh_name = t.golden ? "Sphere" : "Cube";
    mr->material_name = t.golden ? "TargetGold" : ((slot % 2 == 0) ? "TargetCrimson" : "TargetTeal");

    auto* col = e->add_component<BoxColliderComponent>();
    col->tag = "Target";
    col->on_update(0.0f);

    if (t.golden) {
        auto* gl = e->add_component<PointLightComponent>(ctx_->renderer);
        gl->color = Vec4{1.0f, 0.85f, 0.25f, 3.5f};
        gl->radius = 12.0f;
    }

    t.entity = e;
    targets_[slot] = t;
}

void RayPickShooterSample::shoot_at_cursor() {
    if (!ctx_ || !ctx_->input || !ctx_->camera) return;
    Vec2 vp = ctx_->viewport_size;
    if ((vp.x <= 0.0f || vp.y <= 0.0f) && ctx_->window) {
        vp = Vec2{static_cast<f32>(ctx_->window->width()), static_cast<f32>(ctx_->window->height())};
    }
    if (vp.x <= 0.0f || vp.y <= 0.0f) return;
    ++shots_;

    const Ray ray = Ray::from_screen(ctx_->input->mouse_pos(), vp, ctx_->camera->view(), ctx_->camera->projection());

    std::size_t best_idx = targets_.size();
    f32 best_t = std::numeric_limits<f32>::max();

    for (std::size_t i = 0; i < targets_.size(); ++i) {
        Entity* e = targets_[i].entity;
        if (!e) continue;
        auto* col = e->get_component<BoxColliderComponent>();
        if (!col) continue;
        if (auto hit_t = ray.intersect_obb(col->world_obb)) {
            if (*hit_t < best_t) {
                best_t = *hit_t;
                best_idx = i;
            }
        }
    }

    if (best_idx < targets_.size()) {
        ++hits_;
        ++combo_;
        const bool golden = targets_[best_idx].golden;
        const Vec3 hit_pos = targets_[best_idx].entity->get_component<TransformComponent>()->position;
        const i32 gained = (golden ? 250 : 100) + combo_ * 15;
        score_ += gained;

        if (ctx_->events) {
            ctx_->events->publish(SampleScoreEvent{id(), gained, score_});
        }
        if (ctx_->renderer) {
            const Vec4 burst = golden ? Vec4{1.0f, 0.88f, 0.25f, 1.0f} : Vec4{1.0f, 0.35f, 0.55f, 1.0f};
            ctx_->renderer->spawn_particle_burst(hit_pos, burst, 26);
        }
        flashes_.push_back(FlashLight{hit_pos, golden ? Vec4{1.0f, 0.85f, 0.2f, 9.0f} : Vec4{0.3f, 0.9f, 1.0f, 8.0f}, 0.25f});
        spawn_target(best_idx);
    } else {
        combo_ = 0;
    }
}

void RayPickShooterSample::on_update(f32 dt) {
    time_ += dt;

    // Decay impact flash lights
    for (auto& f : flashes_) {
        f.life -= dt;
    }
    flashes_.erase(std::remove_if(flashes_.begin(), flashes_.end(),
                                  [](const FlashLight& f) { return f.life <= 0.0f; }),
                   flashes_.end());

    // Animate targets & keep OBBs synced BEFORE ray picking
    for (auto& t : targets_) {
        if (!t.entity) continue;
        auto* tc = t.entity->get_component<TransformComponent>();
        tc->position.x = t.base_pos.x + std::sin(time_ * t.speed + t.phase) * t.sway_amp;
        tc->position.y = t.base_pos.y + std::cos(time_ * t.speed * 1.3f + t.phase) * t.bob_amp;
        tc->rotation.y = std::fmod(time_ * 70.0f + t.phase * 40.0f, 360.0f);
        tc->rotation.x = std::sin(time_ * 1.4f + t.phase) * 28.0f;
        if (auto* col = t.entity->get_component<BoxColliderComponent>()) {
            col->on_update(0.0f);
        }
    }

    if (round_over_) return;

    time_left_ = std::max(0.0f, time_left_ - dt);
    if (time_left_ <= 0.0f) {
        round_over_ = true;
        return;
    }

    if (ctx_ && !ctx_->ui_captures_mouse && ctx_->input && ctx_->input->is_mouse_triggered(GLFW_MOUSE_BUTTON_LEFT)) {
        shoot_at_cursor();
    }
}

void RayPickShooterSample::on_draw(f32 /*dt*/) {
    if (!ctx_ || !ctx_->renderer) return;
    for (const auto& f : flashes_) {
        if (f.life <= 0.0f) continue;
        PointLight pl;
        pl.position = f.pos;
        pl.color = f.color;
        pl.color.a = f.color.a * (f.life / 0.25f);
        pl.radius = 16.0f;
        ctx_->renderer->submit_point_light(pl);
    }
}

void RayPickShooterSample::on_draw_hud() {
    const f32 acc = (shots_ > 0) ? (100.0f * static_cast<f32>(hits_) / static_cast<f32>(shots_)) : 0.0f;
    ImGui::Text("Score: %d  |  Combo: x%d  |  Time: %.1fs", score_, combo_, time_left_);
    ImGui::Text("Hits: %d / %d (%.0f%% accuracy)", hits_, shots_, acc);
    if (round_over_) {
        ImGui::TextColored(ImVec4(0.35f, 1.0f, 0.55f, 1.0f), "ROUND COMPLETE! Press R to Play Again");
    }
}

void RayPickShooterSample::on_exit() {
    targets_.clear();
    flashes_.clear();
    ctx_ = nullptr;
}

} // namespace tessel

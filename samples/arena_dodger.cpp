#include "tessel/samples/arena_dodger.hpp"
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

void ArenaDodgerSample::reset_camera() {
    if (!ctx_ || !ctx_->camera) return;
    ctx_->camera->set_position(Vec3{0.0f, 24.0f, 23.0f});
    ctx_->camera->set_target(Vec3{0.0f, 1.0f, 0.0f});
    ctx_->camera->set_up(Vec3{0.0f, 1.0f, 0.0f});
    ctx_->camera->update_view();
}

void ArenaDodgerSample::on_enter(SampleContext& ctx) {
    ctx_ = &ctx;
    pillars_.clear();
    hazards_.clear();
    time_ = 0.0f;
    dash_timer_ = 0.0f;
    dash_cooldown_ = 0.0f;
    invuln_timer_ = 0.0f;
    score_ = 0;
    streak_ = 0;
    lives_ = 3;
    game_over_ = false;
    rng_.seed(42);

    if (ctx_->renderer) {
        auto& s = ctx_->renderer->settings();
        s.sun.direction = glm::normalize(Vec3{-0.45f, -0.85f, -0.35f});
        s.sun.color = Vec4{0.95f, 0.94f, 1.0f, 2.2f};
        s.ambient = Vec4{0.55f, 0.62f, 0.80f, 1.0f};
    }

    auto make_mesh = [&](const std::string& name, const std::string& tag,
                         const std::string& mesh, const std::string& mat,
                         const Vec3& pos, const Vec3& scale, const Vec3& rot = Vec3{0.0f}) -> Entity* {
        Entity* e = ctx_->world->create_entity(name, tag);
        auto* tc = e->add_component<TransformComponent>();
        tc->position = pos;
        tc->scale = scale;
        tc->rotation = rot;
        auto* mr = e->add_component<MeshRendererComponent>(ctx_->renderer, ctx_->assets);
        mr->mesh_name = mesh;
        mr->material_name = mat;
        return e;
    };

    // Checkerboard arena floor
    make_mesh("ArenaFloor", "Floor", "Cube", "FloorGrid",
              Vec3{0.0f, -0.5f, 0.0f}, Vec3{36.0f, 1.0f, 36.0f});

    // Outer perimeter border rails
    make_mesh("WallNorth", "Wall", "Cube", "WallSlate", Vec3{0.0f, 0.8f, -18.0f}, Vec3{37.0f, 1.6f, 1.0f});
    make_mesh("WallSouth", "Wall", "Cube", "WallSlate", Vec3{0.0f, 0.8f,  18.0f}, Vec3{37.0f, 1.6f, 1.0f});
    make_mesh("WallWest",  "Wall", "Cube", "WallSlate", Vec3{-18.0f, 0.8f, 0.0f}, Vec3{1.0f, 1.6f, 37.0f});
    make_mesh("WallEast",  "Wall", "Cube", "WallSlate", Vec3{ 18.0f, 0.8f, 0.0f}, Vec3{1.0f, 1.6f, 37.0f});

    // Central gravity vortex & glowing accretion torus
    vortex_core_ = make_mesh("VortexCore", "Vortex", "Sphere", "VortexCore",
                             Vec3{0.0f, 1.6f, 0.0f}, Vec3{2.8f});
    auto* vortex_light = vortex_core_->add_component<PointLightComponent>(ctx_->renderer);
    vortex_light->color = Vec4{1.0f, 0.45f, 0.12f, 5.5f};
    vortex_light->radius = 22.0f;
    vortex_light->offset = Vec3{0.0f, 1.0f, 0.0f};

    accretion_ = make_mesh("AccretionRing", "Vortex", "Torus", "AccretionOrange",
                           Vec3{0.0f, 1.6f, 0.0f}, Vec3{4.6f, 4.6f, 4.6f}, Vec3{16.0f, 0.0f, 12.0f});

    // 8 stone pillars casting crisp ESM shadows and SSAO
    constexpr f32 PI = 3.14159265359f;
    for (int i = 0; i < 8; ++i) {
        const f32 angle = static_cast<f32>(i) * (2.0f * PI / 8.0f) + 0.39f;
        const Vec3 p{std::cos(angle) * 12.5f, 2.5f, std::sin(angle) * 12.5f};
        Entity* pillar = make_mesh("Pillar_" + std::to_string(i), "Pillar", "Cylinder", "StonePillar",
                                   p, Vec3{1.8f, 5.0f, 1.8f});
        pillar->add_component<BoxColliderComponent>()->tag = "Pillar";
        pillars_.push_back(pillar);
    }

    // Player core with cyan point light
    player_ = make_mesh("PlayerCore", "Player", "Sphere", "PlayerCyan",
                        Vec3{0.0f, 0.9f, 10.0f}, Vec3{1.35f});
    player_->add_component<BoxColliderComponent>()->tag = "Player";
    auto* pl = player_->add_component<PointLightComponent>(ctx_->renderer);
    pl->color = Vec4{0.2f, 0.9f, 1.0f, 4.0f};
    pl->radius = 14.0f;
    pl->offset = Vec3{0.0f, 0.8f, 0.0f};

    // Orbiting + chaser hazards
    for (int i = 0; i < 4; ++i) {
        Hazard h;
        h.angle = static_cast<f32>(i) * (2.0f * PI / 4.0f);
        h.orbit_radius = (i % 2 == 0) ? 6.5f : 10.0f;
        h.orbit_speed = (i % 2 == 0) ? 1.35f : -0.95f;
        h.chaser = (i == 3);
        const Vec3 start{std::cos(h.angle) * h.orbit_radius, 0.9f, std::sin(h.angle) * h.orbit_radius};
        h.entity = make_mesh("Hazard_" + std::to_string(i), "Hazard", "Cube", "HazardRed",
                             start, Vec3{1.2f});
        h.entity->add_component<BoxColliderComponent>()->tag = "Hazard";
        auto* hl = h.entity->add_component<PointLightComponent>(ctx_->renderer);
        hl->color = Vec4{1.0f, 0.18f, 0.22f, 2.5f};
        hl->radius = 10.0f;
        hazards_.push_back(h);
    }

    // Collectible gold orb
    orb_ = make_mesh("EnergyOrb", "Orb", "Sphere", "GoldOrb", Vec3{6.0f, 1.1f, -6.0f}, Vec3{1.0f});
    auto* ol = orb_->add_component<PointLightComponent>(ctx_->renderer);
    ol->color = Vec4{1.0f, 0.82f, 0.2f, 4.5f};
    ol->radius = 13.0f;
    spawn_orb();

    ctx_->world->init_all();
    reset_camera();
}

void ArenaDodgerSample::spawn_orb() {
    if (!orb_) return;
    std::uniform_real_distribution<f32> angle_dist(0.0f, 6.2831853f);
    std::uniform_real_distribution<f32> rad_dist(5.0f, 14.5f);

    Vec3 candidate{8.0f, 1.1f, 0.0f};
    for (int attempt = 0; attempt < 12; ++attempt) {
        const f32 a = angle_dist(rng_);
        const f32 r = rad_dist(rng_);
        candidate = Vec3{std::cos(a) * r, 1.1f, std::sin(a) * r};

        bool clear = true;
        for (Entity* p : pillars_) {
            const Vec3 pp = p->get_component<TransformComponent>()->position;
            if (glm::length(Vec2{candidate.x - pp.x, candidate.z - pp.z}) < 2.6f) {
                clear = false;
                break;
            }
        }
        if (clear && player_) {
            const Vec3 plp = player_->get_component<TransformComponent>()->position;
            if (glm::length(Vec2{candidate.x - plp.x, candidate.z - plp.z}) < 4.0f) {
                clear = false;
            }
        }
        if (clear) break;
    }

    orb_->get_component<TransformComponent>()->position = candidate;
}

void ArenaDodgerSample::handle_player_hit() {
    if (invuln_timer_ > 0.0f || game_over_) return;
    --lives_;
    streak_ = 0;
    invuln_timer_ = 1.6f;

    if (ctx_ && ctx_->renderer && player_) {
        ctx_->renderer->spawn_particle_burst(
            player_->get_component<TransformComponent>()->position,
            Vec4{1.0f, 0.25f, 0.2f, 1.0f}, 28);
    }
    if (lives_ <= 0) {
        game_over_ = true;
    }
}

void ArenaDodgerSample::on_update(f32 dt) {
    time_ += dt;

    if (accretion_) {
        auto* tc = accretion_->get_component<TransformComponent>();
        tc->rotation.y = std::fmod(time_ * 75.0f, 360.0f);
        tc->rotation.x = 18.0f + std::sin(time_ * 1.5f) * 8.0f;
    }
    if (orb_) {
        auto* tc = orb_->get_component<TransformComponent>();
        tc->position.y = 1.15f + std::sin(time_ * 3.5f) * 0.28f;
        tc->rotation.y = std::fmod(time_ * 120.0f, 360.0f);
    }

    if (!ctx_ || game_over_ || !player_) return;

    auto* ptc = player_->get_component<TransformComponent>();
    auto* pmr = player_->get_component<MeshRendererComponent>();

    if (dash_cooldown_ > 0.0f) dash_cooldown_ = std::max(0.0f, dash_cooldown_ - dt);
    if (dash_timer_ > 0.0f) dash_timer_ = std::max(0.0f, dash_timer_ - dt);
    if (invuln_timer_ > 0.0f) {
        invuln_timer_ = std::max(0.0f, invuln_timer_ - dt);
        const bool blink = (static_cast<int>(time_ * 14.0f) & 1) != 0;
        pmr->material_name = blink ? "PlayerBlink" : "PlayerCyan";
    } else {
        pmr->material_name = "PlayerCyan";
    }

    // Movement input (disabled while holding RMB for free-fly camera)
    Vec3 move{0.0f};
    if (!ctx_->ui_captures_keyboard && ctx_->input && !ctx_->input->is_mouse_down(GLFW_MOUSE_BUTTON_RIGHT)) {
        if (ctx_->input->is_key_down(GLFW_KEY_W) || ctx_->input->is_key_down(GLFW_KEY_UP)) move.z -= 1.0f;
        if (ctx_->input->is_key_down(GLFW_KEY_S) || ctx_->input->is_key_down(GLFW_KEY_DOWN)) move.z += 1.0f;
        if (ctx_->input->is_key_down(GLFW_KEY_A) || ctx_->input->is_key_down(GLFW_KEY_LEFT)) move.x -= 1.0f;
        if (ctx_->input->is_key_down(GLFW_KEY_D) || ctx_->input->is_key_down(GLFW_KEY_RIGHT)) move.x += 1.0f;

        if (glm::length(move) > 1e-4f) {
            move = glm::normalize(move);
            dash_dir_ = move;
        }
        if (ctx_->input->is_key_triggered(GLFW_KEY_SPACE) && dash_cooldown_ <= 0.0f) {
            dash_timer_ = 0.22f;
            dash_cooldown_ = 1.1f;
            if (ctx_->renderer) {
                ctx_->renderer->spawn_particle_burst(ptc->position, Vec4{0.25f, 0.95f, 1.0f, 1.0f}, 16);
            }
        }
    }

    Vec3 velocity = move * player_speed_;
    if (dash_timer_ > 0.0f) {
        velocity = dash_dir_ * (player_speed_ * 2.5f);
    }

    // Subtle radial gravity pull toward the vortex center
    const Vec2 to_center{-ptc->position.x, -ptc->position.z};
    const f32 dist_center = glm::length(to_center);
    if (dist_center > 0.2f) {
        const f32 pull = std::min(6.5f, 22.0f / (dist_center + 1.5f));
        velocity.x += (to_center.x / dist_center) * pull;
        velocity.z += (to_center.y / dist_center) * pull;
    }

    ptc->position += velocity * dt;
    ptc->position.x = std::clamp(ptc->position.x, -arena_radius_, arena_radius_);
    ptc->position.z = std::clamp(ptc->position.z, -arena_radius_, arena_radius_);
    ptc->position.y = 0.9f;

    // Push out of central vortex core (damage if sucked in)
    const Vec2 rel_center{ptc->position.x, ptc->position.z};
    const f32 center_dist = glm::length(rel_center);
    if (center_dist < 2.2f) {
        handle_player_hit();
        const Vec2 dir = (center_dist > 0.01f) ? (rel_center / center_dist) : Vec2{0.0f, 1.0f};
        ptc->position.x = dir.x * 4.2f;
        ptc->position.z = dir.y * 4.2f;
    }

    // Pillar collision push-out
    for (Entity* pillar : pillars_) {
        const Vec3 pp = pillar->get_component<TransformComponent>()->position;
        const Vec2 diff{ptc->position.x - pp.x, ptc->position.z - pp.z};
        const f32 d = glm::length(diff);
        const f32 min_d = 1.65f;
        if (d < min_d && d > 1e-4f) {
            const Vec2 n = diff / d;
            ptc->position.x = pp.x + n.x * min_d;
            ptc->position.z = pp.z + n.y * min_d;
        }
    }

    // Update hazards
    for (auto& h : hazards_) {
        auto* htc = h.entity->get_component<TransformComponent>();
        htc->rotation += Vec3{50.0f, 80.0f, 35.0f} * dt;

        if (h.chaser) {
            const Vec2 to_p{ptc->position.x - htc->position.x, ptc->position.z - htc->position.z};
            const f32 d = glm::length(to_p);
            if (d > 0.1f) {
                const f32 speed = 4.2f + std::min(3.5f, static_cast<f32>(score_) * 0.002f);
                htc->position.x += (to_p.x / d) * speed * dt;
                htc->position.z += (to_p.y / d) * speed * dt;
            }
        } else {
            h.angle += h.orbit_speed * dt;
            htc->position.x = std::cos(h.angle) * h.orbit_radius;
            htc->position.z = std::sin(h.angle) * h.orbit_radius;
        }

        if (glm::length(Vec2{ptc->position.x - htc->position.x, ptc->position.z - htc->position.z}) < 1.35f) {
            handle_player_hit();
        }
    }

    // Collect orb
    if (orb_) {
        const Vec3 op = orb_->get_component<TransformComponent>()->position;
        if (glm::length(Vec2{ptc->position.x - op.x, ptc->position.z - op.z}) < 1.45f) {
            ++streak_;
            const i32 gained = 100 * streak_;
            score_ += gained;
            if (ctx_->renderer) {
                ctx_->renderer->spawn_particle_burst(op, Vec4{1.0f, 0.85f, 0.25f, 1.0f}, 24);
            }
            if (ctx_->events) {
                ctx_->events->publish(SampleScoreEvent{id(), gained, score_});
            }
            spawn_orb();
        }
    }
}

void ArenaDodgerSample::on_draw_hud() {
    ImGui::Text("Score: %d  |  Streak: x%d  |  Lives: %d", score_, std::max(1, streak_), lives_);
    ImGui::Text("Dash: %s", dash_cooldown_ <= 0.0f ? "READY (Space)" : "Recharging...");
    if (game_over_) {
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "GAME OVER - Press R to Restart");
    }
}

void ArenaDodgerSample::on_exit() {
    pillars_.clear();
    hazards_.clear();
    player_ = vortex_core_ = accretion_ = orb_ = nullptr;
    ctx_ = nullptr;
}

} // namespace tessel

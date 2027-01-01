#include "tessel/samples/lua_sample_game.hpp"
#include "tessel/core/ecs.hpp"
#include "tessel/render/camera.hpp"
#include "tessel/render/deferred_renderer.hpp"
#include "tessel/script/script_component.hpp"
#include "tessel/script/script_manager.hpp"

#include <imgui.h>

namespace tessel {

void LuaSampleGame::reset_camera() {
    if (!ctx_ || !ctx_->camera) return;
    ctx_->camera->set_position(Vec3{0.0f, 22.0f, 21.0f});
    ctx_->camera->set_target(Vec3{0.0f, 1.0f, 0.0f});
    ctx_->camera->set_up(Vec3{0.0f, 1.0f, 0.0f});
    ctx_->camera->update_view();
}

void LuaSampleGame::on_enter(SampleContext& ctx) {
    ctx_ = &ctx;

    if (ctx_->script_state) {
        ctx_->script_state->clear();
        ctx_->script_state->set_number("lua.score", 0);
        ctx_->script_state->set_number("lua.lives", 3);
        ctx_->script_state->set_number("lua.streak", 0);
        ctx_->script_state->set_string("lua.status", "Collect gold orbs and dodge orbiting sentinels!");
    }

    if (ctx_->renderer) {
        auto& s = ctx_->renderer->settings();
        s.sun.direction = glm::normalize(Vec3{-0.35f, -0.88f, -0.32f});
        s.sun.color = Vec4{0.92f, 0.96f, 1.0f, 2.0f};
        s.ambient = Vec4{0.48f, 0.58f, 0.78f, 1.0f};
    }

    // Bridge generic ScriptEvent("lua_score", total, "") -> typed SampleScoreEvent
    if (ctx_->events) {
        score_sub_ = ctx_->events->subscribe<ScriptEvent>([this](const ScriptEvent& ev) {
            if (ev.name == "lua_score" && ctx_ && ctx_->events) {
                const i32 total = static_cast<i32>(ev.number_value);
                ctx_->events->publish(SampleScoreEvent{"lua", 100, total});
            }
        });
    }

    if (ctx_->world && ctx_->script_manager) {
        Entity* controller = ctx_->world->create_entity("LuaGameController", "Controller");
        auto* sc = controller->add_component<ScriptComponent>(ctx_->script_manager);
        sc->script_path = "lua/game_controller.lua";
        sc->language = ScriptLanguage::Lua;
        ctx_->world->init_all();
    }

    reset_camera();
}

void LuaSampleGame::on_update(f32 /*dt*/) {
    // Gameplay runs inside Lua scripts via world.update_all(dt)!
}

void LuaSampleGame::on_draw_hud() {
    if (!ctx_ || !ctx_->script_state) return;
    ImGui::Text("Score: %d  |  Lives: %d  |  Streak: %d", score(), lives(), streak());
    const std::string status = ctx_->script_state->get_string("lua.status");
    if (!status.empty()) {
        ImGui::TextWrapped("%s", status.c_str());
    }
    if (ctx_->script_manager) {
        if (auto err = ctx_->script_manager->last_error(ScriptLanguage::Lua)) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "Lua Error: %s", err->message.c_str());
        }
    }
}

void LuaSampleGame::on_exit() {
    score_sub_.reset();
    ctx_ = nullptr;
}

i32 LuaSampleGame::score() const {
    return (ctx_ && ctx_->script_state) ? static_cast<i32>(ctx_->script_state->get_number("lua.score", 0)) : 0;
}

i32 LuaSampleGame::lives() const {
    return (ctx_ && ctx_->script_state) ? static_cast<i32>(ctx_->script_state->get_number("lua.lives", 3)) : 3;
}

i32 LuaSampleGame::streak() const {
    return (ctx_ && ctx_->script_state) ? static_cast<i32>(ctx_->script_state->get_number("lua.streak", 0)) : 0;
}

} // namespace tessel

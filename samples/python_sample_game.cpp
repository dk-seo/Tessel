#include "tessel/samples/python_sample_game.hpp"
#include "tessel/core/ecs.hpp"
#include "tessel/render/camera.hpp"
#include "tessel/render/deferred_renderer.hpp"
#include "tessel/script/script_component.hpp"
#include "tessel/script/script_manager.hpp"

#include <imgui.h>

namespace tessel {

void PythonSampleGame::reset_camera() {
    if (!ctx_ || !ctx_->camera) return;
    ctx_->camera->set_position(Vec3{0.0f, 23.0f, 22.0f});
    ctx_->camera->set_target(Vec3{0.0f, 1.0f, 0.0f});
    ctx_->camera->set_up(Vec3{0.0f, 1.0f, 0.0f});
    ctx_->camera->update_view();
}

void PythonSampleGame::on_enter(SampleContext& ctx) {
    ctx_ = &ctx;

    if (ctx_->script_state) {
        ctx_->script_state->clear();
        ctx_->script_state->set_number("py.score", 0);
        ctx_->script_state->set_number("py.lives", 3);
        ctx_->script_state->set_number("py.wave", 1);
        ctx_->script_state->set_string(
            "py.status",
            ctx_->script_manager && ctx_->script_manager->has_backend(ScriptLanguage::Python)
                ? "Collect golden data crystals and dodge sweeping patrol drones!"
                : "Python 3 backend is disabled in this build (TESSEL_ENABLE_PYTHON=OFF).");
    }

    if (ctx_->renderer) {
        auto& s = ctx_->renderer->settings();
        s.sun.direction = glm::normalize(Vec3{0.3f, -0.88f, -0.35f});
        s.sun.color = Vec4{0.85f, 0.94f, 1.0f, 2.0f};
        s.ambient = Vec4{0.42f, 0.50f, 0.72f, 1.0f};
    }

    if (ctx_->events) {
        score_sub_ = ctx_->events->subscribe<ScriptEvent>([this](const ScriptEvent& ev) {
            if (ev.name == "py_score" && ctx_ && ctx_->events) {
                const i32 total = static_cast<i32>(ev.number_value);
                ctx_->events->publish(SampleScoreEvent{"python", 150, total});
            }
        });
    }

    if (ctx_->world && ctx_->script_manager && ctx_->script_manager->has_backend(ScriptLanguage::Python)) {
        Entity* controller = ctx_->world->create_entity("PyGameController", "Controller");
        auto* sc = controller->add_component<ScriptComponent>(ctx_->script_manager);
        sc->script_path = "python/game_controller.py";
        sc->language = ScriptLanguage::Python;
        ctx_->world->init_all();
    }

    reset_camera();
}

void PythonSampleGame::on_update(f32 /*dt*/) {
    // Gameplay executes inside Python scripts via world.update_all(dt)!
}

void PythonSampleGame::on_draw_hud() {
    if (!ctx_ || !ctx_->script_state) return;
    ImGui::Text("Score: %d  |  Lives: %d  |  Wave: %d", score(), lives(), wave());
    const std::string status = ctx_->script_state->get_string("py.status");
    if (!status.empty()) {
        ImGui::TextWrapped("%s", status.c_str());
    }
    if (ctx_->script_manager) {
        if (auto err = ctx_->script_manager->last_error(ScriptLanguage::Python)) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "Python Error: %s", err->message.c_str());
        }
    }
}

void PythonSampleGame::on_exit() {
    score_sub_.reset();
    ctx_ = nullptr;
}

i32 PythonSampleGame::score() const {
    return (ctx_ && ctx_->script_state) ? static_cast<i32>(ctx_->script_state->get_number("py.score", 0)) : 0;
}

i32 PythonSampleGame::lives() const {
    return (ctx_ && ctx_->script_state) ? static_cast<i32>(ctx_->script_state->get_number("py.lives", 3)) : 3;
}

i32 PythonSampleGame::wave() const {
    return (ctx_ && ctx_->script_state) ? static_cast<i32>(ctx_->script_state->get_number("py.wave", 1)) : 1;
}

} // namespace tessel

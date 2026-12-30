#include "tessel/editor/editor_ui.hpp"
#include "tessel/core/profiler.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/platform/window.hpp"
#include "tessel/render/camera.hpp"
#include "tessel/render/deferred_renderer.hpp"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <cstring>

namespace tessel {

bool EditorUI::init(Window& window) {
    if (initialized_) return true;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();

    ImGui_ImplGlfw_InitForOpenGL(window.native_handle(), true);
    ImGui_ImplOpenGL3_Init("#version 410");

    initialized_ = true;
    return true;
}

void EditorUI::shutdown() {
    if (!initialized_) return;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    initialized_ = false;
}

void EditorUI::begin_frame() {
    if (!initialized_) return;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void EditorUI::end_frame() {
    if (!initialized_) return;
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool EditorUI::wants_mouse_capture() const {
    if (!initialized_) return false;
    return ImGui::GetIO().WantCaptureMouse;
}

bool EditorUI::wants_keyboard_capture() const {
    if (!initialized_) return false;
    return ImGui::GetIO().WantCaptureKeyboard;
}

void EditorUI::draw_inspector(Entity* entity) {
    if (!entity) {
        ImGui::TextDisabled("Select an entity from the hierarchy.");
        return;
    }

    ImGui::Text("Entity #%u: %s", entity->id(), entity->name().c_str());
    ImGui::Text("Tag: %s", entity->tag().c_str());
    bool active = entity->active();
    if (ImGui::Checkbox("Active", &active)) {
        entity->set_active(active);
    }
    ImGui::Separator();

    const auto& registry = TypeRegistry::instance();
    for (const auto& comp : entity->components()) {
        const std::string cname = comp->type_name();
        if (ImGui::CollapsingHeader(cname.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::PushID(comp.get());
            const TypeInfo* info = registry.find_type(cname);
            if (!info) {
                ImGui::TextDisabled("(No reflected fields)");
            } else {
                for (const auto& field : info->fields) {
                    FieldValue val = field.getter(comp.get());
                    switch (field.type) {
                        case FieldType::Bool: {
                            bool b = std::get<bool>(val);
                            if (ImGui::Checkbox(field.name.c_str(), &b)) field.setter(comp.get(), b);
                            break;
                        }
                        case FieldType::Int: {
                            i32 v = std::get<i32>(val);
                            if (ImGui::DragInt(field.name.c_str(), &v)) field.setter(comp.get(), v);
                            break;
                        }
                        case FieldType::Float: {
                            f32 v = std::get<f32>(val);
                            if (ImGui::DragFloat(field.name.c_str(), &v, 0.05f)) field.setter(comp.get(), v);
                            break;
                        }
                        case FieldType::String: {
                            std::string s = std::get<std::string>(val);
                            char buf[256]{};
                            std::strncpy(buf, s.c_str(), sizeof(buf) - 1);
                            if (ImGui::InputText(field.name.c_str(), buf, sizeof(buf))) {
                                field.setter(comp.get(), std::string(buf));
                            }
                            break;
                        }
                        case FieldType::Vec2: {
                            Vec2 v = std::get<Vec2>(val);
                            if (ImGui::DragFloat2(field.name.c_str(), &v.x, 0.1f)) field.setter(comp.get(), v);
                            break;
                        }
                        case FieldType::Vec3: {
                            Vec3 v = std::get<Vec3>(val);
                            if (ImGui::DragFloat3(field.name.c_str(), &v.x, 0.1f)) field.setter(comp.get(), v);
                            break;
                        }
                        case FieldType::Vec4: {
                            Vec4 v = std::get<Vec4>(val);
                            bool changed = ImGui::ColorEdit3(field.name.c_str(), &v.x);
                            std::string intensity_label = field.name + " Intensity";
                            changed |= ImGui::DragFloat(intensity_label.c_str(), &v.w, 0.1f, 0.0f, 100.0f);
                            if (changed) field.setter(comp.get(), v);
                            break;
                        }
                    }
                }
            }
            ImGui::PopID();
        }
    }
}

void EditorUI::draw(World& world,
                    DeferredRenderer& renderer,
                    Camera& camera,
                    f32 fps,
                    const EditorSampleInfo& sample_info,
                    const EditorCallbacks& callbacks) {
    if (!initialized_) return;

    // Compact always-on sample game HUD
    ImGui::SetNextWindowPos(ImVec2(14.0f, 32.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.78f);
    if (ImGui::Begin("Sample HUD", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) {
        ImGui::Text("%s  |  %.1f FPS", sample_info.active_name.c_str(), fps);
        if (!sample_info.description.empty()) {
            ImGui::TextDisabled("%s", sample_info.description.c_str());
        }
        ImGui::Separator();
        if (callbacks.on_draw_game_hud) {
            callbacks.on_draw_game_hud();
        }
        ImGui::Separator();
        ImGui::TextDisabled("%s", sample_info.controls_hint.c_str());
        ImGui::TextDisabled("1/2/3: Switch Game | R: Restart | F1: Editor | F6-F8: Debug | F9: Shaders");
    }
    ImGui::End();

    if (!visible_) return;

    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("Samples")) {
            for (std::size_t i = 0; i < sample_info.sample_names.size(); ++i) {
                const bool selected = (i == sample_info.active_index);
                std::string shortcut = std::to_string(i + 1);
                if (ImGui::MenuItem(sample_info.sample_names[i].c_str(), shortcut.c_str(), selected) &&
                    callbacks.on_select_sample) {
                    callbacks.on_select_sample(i);
                }
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Game")) {
            if (ImGui::MenuItem("Restart Sample", "R") && callbacks.on_restart_sample) {
                callbacks.on_restart_sample();
            }
            if (ImGui::MenuItem("Reset Camera") && callbacks.on_reset_camera) {
                callbacks.on_reset_camera();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Engine")) {
            if (ImGui::MenuItem("Reload Shaders", "F9") && callbacks.on_reload_shaders) {
                callbacks.on_reload_shaders();
            }
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }

    // Scene Hierarchy
    ImGui::SetNextWindowPos(ImVec2(14.0f, 210.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(260.0f, 340.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Scene Hierarchy")) {
        ImGui::InputText("Filter", filter_buf_, sizeof(filter_buf_));
        const std::string filter = to_lower(filter_buf_);

        if (ImGui::BeginChild("EntityList", ImVec2(0, 0), true)) {
            for (const auto& entity : world.entities()) {
                if (!filter.empty() && to_lower(entity->name()).find(filter) == std::string::npos) {
                    continue;
                }
                const bool selected = (entity->id() == selected_entity_id_);
                std::string label = entity->name() + "##" + std::to_string(entity->id());
                if (ImGui::Selectable(label.c_str(), selected)) {
                    selected_entity_id_ = entity->id();
                }
            }
        }
        ImGui::EndChild();
    }
    ImGui::End();

    // Reflection Inspector
    ImGui::SetNextWindowPos(ImVec2(980.0f, 32.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(285.0f, 320.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Inspector")) {
        draw_inspector(world.find_by_id(selected_entity_id_));
    }
    ImGui::End();

    // Deferred Renderer & Profiler
    ImGui::SetNextWindowPos(ImVec2(980.0f, 362.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(285.0f, 340.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Deferred Renderer & Profiler")) {
        auto& s = renderer.settings();
        int mode = static_cast<int>(s.debug_view);
        ImGui::Text("Debug View");
        ImGui::RadioButton("Final", &mode, 0); ImGui::SameLine();
        ImGui::RadioButton("G-Buffer", &mode, 1); ImGui::SameLine();
        ImGui::RadioButton("ESM", &mode, 2);
        ImGui::RadioButton("ESM Blur", &mode, 3); ImGui::SameLine();
        ImGui::RadioButton("SSAO", &mode, 4);
        s.debug_view = static_cast<DebugView>(mode);

        ImGui::Separator();
        ImGui::Checkbox("SSAO + Bilateral Blur", &s.ssao_enabled);
        ImGui::Checkbox("ESM Shadows + Blur", &s.shadows_enabled);
        ImGui::Checkbox("Procedural SkyDome", &s.skydome_enabled);
        ImGui::SliderFloat("ESM Exponent", &s.esm_exponent, 5.0f, 80.0f);
        ImGui::SliderFloat("AO Range", &s.ao_range, 0.2f, 8.0f);
        ImGui::SliderFloat("AO Scale", &s.ao_scale, 0.2f, 6.0f);
        ImGui::SliderFloat("AO Contrast", &s.ao_contrast, 0.5f, 4.0f);
        ImGui::ColorEdit3("Ambient", &s.ambient.x);
        Vec3 sun_dir = s.sun.direction;
        if (ImGui::DragFloat3("Sun Dir", &sun_dir.x, 0.05f, -1.0f, 1.0f) && glm::length(sun_dir) > 1e-4f) {
            s.sun.direction = sun_dir;
        }
        ImGui::ColorEdit3("Sun Color", &s.sun.color.x);

        if (ImGui::Button("Reload Shaders (F9)") && callbacks.on_reload_shaders) {
            callbacks.on_reload_shaders();
        }

        ImGui::Separator();
        ImGui::Text("Meshes: %u | Particles: %u",
                    renderer.draw_calls_meshes(), renderer.active_particles());
        ImGui::Text("Cam: (%.1f, %.1f, %.1f)",
                    camera.position().x, camera.position().y, camera.position().z);

        ImGui::Separator();
        for (const auto& entry : Profiler::instance().entries()) {
            ImGui::Text("%s: %.2f ms (avg %.2f)", entry.name.c_str(), entry.last_ms, entry.avg_ms);
        }
    }
    ImGui::End();
}

} // namespace tessel

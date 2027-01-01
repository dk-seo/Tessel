#include "tessel/editor/editor_ui.hpp"
#include "tessel/core/profiler.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/platform/window.hpp"
#include "tessel/render/camera.hpp"
#include "tessel/render/deferred_renderer.hpp"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cstring>
#include <limits>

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

void EditorUI::draw_inspector(Entity* entity, const ComponentContext* comp_ctx) {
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
    std::string pending_remove_type;

    for (const auto& comp : entity->components()) {
        const std::string cname = comp->type_name();
        ImGui::PushID(comp.get());
        const bool open = ImGui::CollapsingHeader(cname.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        const TypeInfo* info = registry.find_type(cname);

        if (open) {
            if (info && info->factory.remove_from_entity) {
                if (ImGui::SmallButton("Remove Component")) {
                    pending_remove_type = cname;
                }
            }
            if (!info) {
                ImGui::TextDisabled("(No reflected fields)");
            } else {
                for (const auto& field : info->fields) {
                    const FieldValue val = field.getter(comp.get());
                    const bool ro = field.attrs.read_only;
                    const f32 step = field.attrs.step > 0.0f ? field.attrs.step : 0.1f;

                    if (ro) ImGui::BeginDisabled();

                    switch (field.type) {
                        case FieldType::Void:
                            ImGui::TextDisabled("%s: (void)", field.name.c_str());
                            break;
                        case FieldType::Bool: {
                            if (const auto* bp = std::get_if<bool>(&val)) {
                                bool b = *bp;
                                if (ImGui::Checkbox(field.name.c_str(), &b) && !ro) field.setter(comp.get(), b);
                            }
                            break;
                        }
                        case FieldType::Int: {
                            if (const auto* ip = std::get_if<i32>(&val)) {
                                i32 v = *ip;
                                const bool changed = field.attrs.has_range
                                    ? ImGui::SliderInt(field.name.c_str(), &v,
                                                       static_cast<int>(field.attrs.min_val),
                                                       static_cast<int>(field.attrs.max_val))
                                    : ImGui::DragInt(field.name.c_str(), &v, step);
                                if (changed && !ro) field.setter(comp.get(), v);
                            }
                            break;
                        }
                        case FieldType::UInt: {
                            if (const auto* up = std::get_if<u32>(&val)) {
                                int v = static_cast<int>(std::min<u64>(
                                    *up, static_cast<u64>(std::numeric_limits<int>::max())));
                                if (ImGui::DragInt(field.name.c_str(), &v, 1.0f, 0, std::numeric_limits<int>::max()) && !ro) {
                                    field.setter(comp.get(), static_cast<u32>(std::max(0, v)));
                                }
                            }
                            break;
                        }
                        case FieldType::Float: {
                            if (const auto* fp = std::get_if<f32>(&val)) {
                                f32 v = *fp;
                                const bool changed = field.attrs.has_range
                                    ? ImGui::SliderFloat(field.name.c_str(), &v, field.attrs.min_val, field.attrs.max_val)
                                    : ImGui::DragFloat(field.name.c_str(), &v, step);
                                if (changed && !ro) field.setter(comp.get(), v);
                            }
                            break;
                        }
                        case FieldType::Double: {
                            if (const auto* dp = std::get_if<f64>(&val)) {
                                f32 v = static_cast<f32>(*dp);
                                if (ImGui::DragFloat(field.name.c_str(), &v, step) && !ro) {
                                    field.setter(comp.get(), static_cast<f64>(v));
                                }
                            }
                            break;
                        }
                        case FieldType::String: {
                            if (const auto* sp = std::get_if<std::string>(&val)) {
                                char buf[256]{};
                                std::strncpy(buf, sp->c_str(), sizeof(buf) - 1);
                                if (ImGui::InputText(field.name.c_str(), buf, sizeof(buf)) && !ro) {
                                    field.setter(comp.get(), std::string(buf));
                                }
                            }
                            break;
                        }
                        case FieldType::Vec2: {
                            if (const auto* v2 = std::get_if<Vec2>(&val)) {
                                Vec2 v = *v2;
                                if (ImGui::DragFloat2(field.name.c_str(), &v.x, step) && !ro) field.setter(comp.get(), v);
                            }
                            break;
                        }
                        case FieldType::Vec3: {
                            if (const auto* v3 = std::get_if<Vec3>(&val)) {
                                Vec3 v = *v3;
                                if (ImGui::DragFloat3(field.name.c_str(), &v.x, step) && !ro) field.setter(comp.get(), v);
                            }
                            break;
                        }
                        case FieldType::Vec4: {
                            if (const auto* v4 = std::get_if<Vec4>(&val)) {
                                Vec4 v = *v4;
                                if (field.attrs.hint == FieldHint::ColorHDR) {
                                    bool changed = ImGui::ColorEdit3(field.name.c_str(), &v.x);
                                    std::string intensity_label = field.name + " Intensity";
                                    changed |= ImGui::DragFloat(intensity_label.c_str(), &v.w, 0.1f, 0.0f, 100.0f);
                                    if (changed && !ro) field.setter(comp.get(), v);
                                } else if (field.attrs.hint == FieldHint::ColorRGB) {
                                    if (ImGui::ColorEdit3(field.name.c_str(), &v.x) && !ro) field.setter(comp.get(), v);
                                } else {
                                    if (ImGui::DragFloat4(field.name.c_str(), &v.x, step) && !ro) field.setter(comp.get(), v);
                                }
                            }
                            break;
                        }
                        case FieldType::Quat: {
                            if (const auto* qp = std::get_if<Quat>(&val)) {
                                Quat q = *qp;
                                f32 vals[4]{q.x, q.y, q.z, q.w};
                                if (ImGui::DragFloat4(field.name.c_str(), vals, 0.01f) && !ro) {
                                    const Quat raw(vals[3], vals[0], vals[1], vals[2]);
                                    if (glm::length(raw) > 1e-6f) {
                                        field.setter(comp.get(), glm::normalize(raw));
                                    }
                                }
                            }
                            break;
                        }
                        case FieldType::Mat4:
                            ImGui::TextDisabled("%s: (Mat4)", field.name.c_str());
                            break;
                        case FieldType::StringId: {
                            if (const auto* sid = std::get_if<StringId>(&val)) {
                                ImGui::Text("%s: %s", field.name.c_str(), StringInterner::instance().resolve(*sid).c_str());
                            }
                            break;
                        }
                        case FieldType::EntityId: {
                            if (const auto* eid = std::get_if<EntityId>(&val)) {
                                int v = static_cast<int>(std::min<u64>(
                                    eid->value, static_cast<u64>(std::numeric_limits<int>::max())));
                                if (ImGui::DragInt(field.name.c_str(), &v, 1.0f, 0, std::numeric_limits<int>::max()) && !ro) {
                                    field.setter(comp.get(), EntityId{static_cast<u32>(std::max(0, v))});
                                }
                            }
                            break;
                        }
                        case FieldType::Enum: {
                            if (const auto* ip = std::get_if<i32>(&val)) {
                                const i32 cur = *ip;
                                const EnumInfo* einfo = registry.find_enum(field.attrs.enum_type);
                                if (!einfo || einfo->entries.empty()) {
                                    int v = cur;
                                    if (ImGui::DragInt(field.name.c_str(), &v) && !ro) field.setter(comp.get(), v);
                                } else {
                                    const std::string* preview = einfo->name_of(cur);
                                    if (ImGui::BeginCombo(field.name.c_str(), preview ? preview->c_str() : "?")) {
                                        for (const auto& entry : einfo->entries) {
                                            const bool is_sel = (entry.value == cur);
                                            if (ImGui::Selectable(entry.name.c_str(), is_sel) && !ro) {
                                                field.setter(comp.get(), entry.value);
                                            }
                                            if (is_sel) ImGui::SetItemDefaultFocus();
                                        }
                                        ImGui::EndCombo();
                                    }
                                }
                            }
                            break;
                        }
                    }

                    if (!field.attrs.tooltip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                        ImGui::SetTooltip("%s", field.attrs.tooltip.c_str());
                    }

                    if (ro) ImGui::EndDisabled();
                }
            }
        }
        ImGui::PopID();
    }

    if (!pending_remove_type.empty()) {
        if (const TypeInfo* rinfo = registry.find_type(pending_remove_type); rinfo && rinfo->factory.remove_from_entity) {
            rinfo->factory.remove_from_entity(*entity);
        }
    }

    if (comp_ctx) {
        ImGui::Separator();
        if (ImGui::BeginCombo("+ Add Component", "Select type...")) {
            auto comp_types = registry.component_types();
            std::sort(comp_types.begin(), comp_types.end(),
                      [](const TypeInfo* a, const TypeInfo* b) { return a->name < b->name; });
            for (const TypeInfo* tinfo : comp_types) {
                if (tinfo->factory.get_from_entity && tinfo->factory.get_from_entity(*entity) != nullptr) {
                    continue;
                }
                if (ImGui::Selectable(tinfo->name.c_str())) {
                    if (Component* created = tinfo->factory.add_to_entity(*entity, *comp_ctx)) {
                        created->on_init();
                    }
                }
            }
            ImGui::EndCombo();
        }
    }
}

void EditorUI::draw(World& world,
                    DeferredRenderer& renderer,
                    Camera& camera,
                    f32 fps,
                    const EditorSampleInfo& sample_info,
                    const EditorCallbacks& callbacks,
                    const ComponentContext* comp_ctx) {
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
        ImGui::TextDisabled("1-5: Switch Game | R: Restart | F1: Editor | F6-F8: Debug | F9: Shaders | F10: Scripts");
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
            if (callbacks.on_reload_scripts && ImGui::MenuItem("Reload Scripts", "F10")) {
                callbacks.on_reload_scripts();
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
        draw_inspector(world.find_by_id(selected_entity_id_), comp_ctx);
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

    // Live Script Console (Lua 5.4 / Python 3)
    if (callbacks.on_eval_script) {
        ImGui::SetNextWindowPos(ImVec2(14.0f, 560.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(520.0f, 146.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Script Console")) {
            ImGui::RadioButton("Lua", &console_lang_, 0);
            ImGui::SameLine();
            ImGui::RadioButton("Python", &console_lang_, 1);
            ImGui::SameLine();
            if (ImGui::Button("Reload Scripts (F10)") && callbacks.on_reload_scripts) {
                callbacks.on_reload_scripts();
                console_log_.push_back("[info] Reloaded watched script files.");
            }
            ImGui::SameLine();
            if (ImGui::Button("Clear")) {
                console_log_.clear();
            }

            const bool run_enter = ImGui::InputText(
                "##cmd", console_input_, sizeof(console_input_),
                ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::SameLine();
            const bool run_btn = ImGui::Button("Run");
            if ((run_enter || run_btn) && console_input_[0] != '\0') {
                const std::string code(console_input_);
                const char* tag = (console_lang_ == 1) ? "Py" : "Lua";
                auto [ok, result] = callbacks.on_eval_script(console_lang_, code);
                console_log_.push_back(std::string("> [") + tag + "] " + code);
                if (!result.empty()) {
                    console_log_.push_back(std::string(ok ? "  " : "  [ERR] ") + result);
                } else if (!ok) {
                    console_log_.push_back("  [ERR] Execution failed");
                }
                console_input_[0] = '\0';
            }

            if (ImGui::BeginChild("ConsoleOutput", ImVec2(0, 0), true)) {
                for (const auto& line : console_log_) {
                    if (line.find("[ERR]") != std::string::npos) {
                        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", line.c_str());
                    } else {
                        ImGui::TextUnformatted(line.c_str());
                    }
                }
                if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
                    ImGui::SetScrollHereY(1.0f);
                }
            }
            ImGui::EndChild();
        }
        ImGui::End();
    }
}

} // namespace tessel

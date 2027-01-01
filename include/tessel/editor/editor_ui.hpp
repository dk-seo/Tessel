#pragma once

#include "tessel/core/ecs.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/core/types.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace tessel {

class Camera;
class DeferredRenderer;
class Window;

struct EditorSampleInfo {
    std::vector<std::string> sample_names;
    std::size_t active_index = 0;
    std::string active_name;
    std::string description;
    std::string controls_hint;
};

struct EditorCallbacks {
    std::function<void(std::size_t)> on_select_sample;
    std::function<void()> on_restart_sample;
    std::function<void()> on_reload_shaders;
    std::function<void()> on_reload_scripts;
    std::function<std::pair<bool, std::string>(int lang_idx, const std::string& code)> on_eval_script;
    std::function<void()> on_reset_camera;
    std::function<void()> on_draw_game_hud;
};

class EditorUI {
public:
    bool init(Window& window);
    void shutdown();

    void begin_frame();
    void draw(World& world,
              DeferredRenderer& renderer,
              Camera& camera,
              f32 fps,
              const EditorSampleInfo& sample_info,
              const EditorCallbacks& callbacks,
              const ComponentContext* comp_ctx = nullptr);
    void end_frame();

    bool visible() const { return visible_; }
    void set_visible(bool v) { visible_ = v; }
    void toggle_visible() { visible_ = !visible_; }

    bool wants_mouse_capture() const;
    bool wants_keyboard_capture() const;

private:
    void draw_inspector(Entity* entity, const ComponentContext* comp_ctx);

    bool initialized_ = false;
    bool visible_ = true;
    u32 selected_entity_id_ = 0;
    char filter_buf_[128]{};
    int console_lang_ = 0; // 0 = Lua, 1 = Python
    char console_input_[1024]{};
    std::vector<std::string> console_log_;
};

} // namespace tessel

#pragma once

#include "tessel/core/event_bus.hpp"
#include "tessel/core/types.hpp"

#include <unordered_map>

struct GLFWwindow;

namespace tessel {

class Window;

struct KeyTriggeredEvent {
    i32 key = 0;
};

struct KeyReleasedEvent {
    i32 key = 0;
};

struct WindowFocusEvent {
    bool focused = true;
};

class Input {
public:
    Input() = default;
    ~Input();

    void attach(Window& window, EventBus* bus = nullptr);
    void detach();
    void begin_frame();
    void clear_triggers();

    bool is_key_down(i32 key) const;
    bool is_key_triggered(i32 key) const;
    bool is_key_released(i32 key) const;
    bool consume_key_trigger(i32 key);

    bool is_mouse_down(i32 button) const;
    bool is_mouse_triggered(i32 button) const;
    bool is_mouse_released(i32 button) const;
    bool consume_mouse_trigger(i32 button);

    Vec2 mouse_pos() const { return mouse_pos_; }
    Vec2 mouse_delta() const { return mouse_delta_; }
    f32 scroll_delta() const { return scroll_delta_; }

    // Called from GLFW callbacks
    void handle_key(i32 key, i32 action);
    void handle_mouse_button(i32 button, i32 action);
    void handle_cursor_pos(f64 x, f64 y);
    void handle_scroll(f64 yoffset);

private:
    struct ButtonState {
        bool down = false;
        bool triggered = false;
        bool released = false;
    };

    Window* attached_window_ = nullptr;
    EventBus* event_bus_ = nullptr;
    std::unordered_map<i32, ButtonState> keys_;
    std::unordered_map<i32, ButtonState> mouse_buttons_;
    Vec2 mouse_pos_{0.0f};
    Vec2 last_mouse_pos_{0.0f};
    Vec2 mouse_delta_{0.0f};
    bool first_mouse_ = true;
    f32 scroll_delta_ = 0.0f;
};

} // namespace tessel

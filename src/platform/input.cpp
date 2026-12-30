#include "tessel/platform/input.hpp"
#include "tessel/platform/window.hpp"

#include <GLFW/glfw3.h>

namespace tessel {

namespace {
Input* g_active_input = nullptr;
}

Input::~Input() {
    detach();
}

void Input::detach() {
    if (attached_window_) {
        attached_window_->on_focus_changed = nullptr;
        attached_window_ = nullptr;
    }
    if (g_active_input == this) {
        g_active_input = nullptr;
    }
    event_bus_ = nullptr;
}

void Input::attach(Window& window, EventBus* bus) {
    detach();
    attached_window_ = &window;
    event_bus_ = bus;
    g_active_input = this;

    GLFWwindow* handle = window.native_handle();
    if (!handle) return;

    glfwSetKeyCallback(handle, [](GLFWwindow* /*w*/, int key, int /*scancode*/, int action, int /*mods*/) {
        if (g_active_input) {
            g_active_input->handle_key(key, action);
        }
    });

    glfwSetMouseButtonCallback(handle, [](GLFWwindow* /*w*/, int button, int action, int /*mods*/) {
        if (g_active_input) {
            g_active_input->handle_mouse_button(button, action);
        }
    });

    glfwSetCursorPosCallback(handle, [](GLFWwindow* /*w*/, double x, double y) {
        if (g_active_input) {
            g_active_input->handle_cursor_pos(x, y);
        }
    });

    glfwSetScrollCallback(handle, [](GLFWwindow* /*w*/, double /*xoff*/, double yoff) {
        if (g_active_input) {
            g_active_input->handle_scroll(yoff);
        }
    });

    window.on_focus_changed = [](bool focused) {
        if (g_active_input && g_active_input->event_bus_) {
            g_active_input->event_bus_->publish(WindowFocusEvent{focused});
        }
    };
}

void Input::begin_frame() {
    mouse_delta_ = Vec2{0.0f};
    scroll_delta_ = 0.0f;
}

void Input::clear_triggers() {
    for (auto& [_, state] : keys_) {
        state.triggered = false;
        state.released = false;
    }
    for (auto& [_, state] : mouse_buttons_) {
        state.triggered = false;
        state.released = false;
    }
}

bool Input::consume_key_trigger(i32 key) {
    auto it = keys_.find(key);
    if (it != keys_.end() && it->second.triggered) {
        it->second.triggered = false;
        return true;
    }
    return false;
}

bool Input::consume_mouse_trigger(i32 button) {
    auto it = mouse_buttons_.find(button);
    if (it != mouse_buttons_.end() && it->second.triggered) {
        it->second.triggered = false;
        return true;
    }
    return false;
}

void Input::handle_key(i32 key, i32 action) {
    auto& state = keys_[key];
    if (action == GLFW_PRESS) {
        state.down = true;
        state.triggered = true;
        if (event_bus_) {
            event_bus_->publish(KeyTriggeredEvent{key});
        }
    } else if (action == GLFW_RELEASE) {
        state.down = false;
        state.released = true;
        if (event_bus_) {
            event_bus_->publish(KeyReleasedEvent{key});
        }
    }
}

void Input::handle_mouse_button(i32 button, i32 action) {
    auto& state = mouse_buttons_[button];
    if (action == GLFW_PRESS) {
        state.down = true;
        state.triggered = true;
    } else if (action == GLFW_RELEASE) {
        state.down = false;
        state.released = true;
    }
}

void Input::handle_cursor_pos(f64 x, f64 y) {
    const Vec2 pos{static_cast<f32>(x), static_cast<f32>(y)};
    if (first_mouse_) {
        last_mouse_pos_ = pos;
        first_mouse_ = false;
    }
    mouse_delta_ += (pos - last_mouse_pos_);
    last_mouse_pos_ = pos;
    mouse_pos_ = pos;
}

void Input::handle_scroll(f64 yoffset) {
    scroll_delta_ += static_cast<f32>(yoffset);
}

bool Input::is_key_down(i32 key) const {
    auto it = keys_.find(key);
    return it != keys_.end() && it->second.down;
}

bool Input::is_key_triggered(i32 key) const {
    auto it = keys_.find(key);
    return it != keys_.end() && it->second.triggered;
}

bool Input::is_key_released(i32 key) const {
    auto it = keys_.find(key);
    return it != keys_.end() && it->second.released;
}

bool Input::is_mouse_down(i32 button) const {
    auto it = mouse_buttons_.find(button);
    return it != mouse_buttons_.end() && it->second.down;
}

bool Input::is_mouse_triggered(i32 button) const {
    auto it = mouse_buttons_.find(button);
    return it != mouse_buttons_.end() && it->second.triggered;
}

bool Input::is_mouse_released(i32 button) const {
    auto it = mouse_buttons_.find(button);
    return it != mouse_buttons_.end() && it->second.released;
}

} // namespace tessel

#pragma once

#include "tessel/core/types.hpp"

#include <functional>
#include <string>

struct GLFWwindow;

namespace tessel {

struct WindowConfig {
    i32 width = 1280;
    i32 height = 720;
    std::string title = "Tessel (C++20 / OpenGL 4.1)";
    bool visible = true;
    bool vsync = true;
    bool fullscreen = false;
};

class Window {
public:
    Window() = default;
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool init(const WindowConfig& config);
    void shutdown();

    bool should_close() const;
    void request_close();
    void poll_events();
    void swap_buffers();
    void set_title(const std::string& title);
    void set_vsync(bool enabled);

    i32 width() const { return width_; }
    i32 height() const { return height_; }
    i32 framebuffer_width() const { return fb_width_; }
    i32 framebuffer_height() const { return fb_height_; }
    f32 aspect_ratio() const { return (fb_height_ > 0) ? static_cast<f32>(fb_width_) / static_cast<f32>(fb_height_) : 16.0f / 9.0f; }
    bool focused() const { return focused_; }

    GLFWwindow* native_handle() const { return window_; }

    std::function<void(i32, i32)> on_framebuffer_resize;
    std::function<void(bool)> on_focus_changed;
    std::function<void()> on_close_requested;

private:
    GLFWwindow* window_ = nullptr;
    i32 width_ = 1280;
    i32 height_ = 720;
    i32 fb_width_ = 1280;
    i32 fb_height_ = 720;
    bool focused_ = true;
};

} // namespace tessel

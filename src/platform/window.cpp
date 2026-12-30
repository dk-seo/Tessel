#include "tessel/platform/window.hpp"
#include "tessel/platform/gl.hpp"

#include <GLFW/glfw3.h>

namespace tessel {

namespace {

void glfw_error_callback(int code, const char* desc) {
    log_msg(LogLevel::Error, "GLFW error " + std::to_string(code) + ": " + (desc ? desc : ""));
}

} // namespace

Window::~Window() {
    shutdown();
}

bool Window::init(const WindowConfig& config) {
    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit()) {
        log_msg(LogLevel::Error, "Failed to initialize GLFW");
        return false;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#if defined(__APPLE__)
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
    glfwWindowHint(GLFW_VISIBLE, config.visible ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

    GLFWmonitor* monitor = config.fullscreen ? glfwGetPrimaryMonitor() : nullptr;
    window_ = glfwCreateWindow(config.width, config.height, config.title.c_str(), monitor, nullptr);
    if (!window_) {
        log_msg(LogLevel::Error, "Failed to create GLFW OpenGL 4.1 Core window");
        glfwTerminate();
        return false;
    }

    glfwMakeContextCurrent(window_);
    if (!init_gl_loader()) {
        log_msg(LogLevel::Error, "Failed to initialize OpenGL loader");
        shutdown();
        return false;
    }

    set_vsync(config.vsync);
    width_ = config.width;
    height_ = config.height;
    glfwGetFramebufferSize(window_, &fb_width_, &fb_height_);

    glfwSetWindowUserPointer(window_, this);

    glfwSetFramebufferSizeCallback(window_, [](GLFWwindow* w, int fbw, int fbh) {
        auto* self = static_cast<Window*>(glfwGetWindowUserPointer(w));
        if (!self) return;
        self->fb_width_ = fbw;
        self->fb_height_ = fbh;
        glfwGetWindowSize(w, &self->width_, &self->height_);
        if (self->on_framebuffer_resize) {
            self->on_framebuffer_resize(fbw, fbh);
        }
    });

    glfwSetWindowFocusCallback(window_, [](GLFWwindow* w, int focused) {
        auto* self = static_cast<Window*>(glfwGetWindowUserPointer(w));
        if (!self) return;
        self->focused_ = (focused == GLFW_TRUE);
        if (self->on_focus_changed) {
            self->on_focus_changed(self->focused_);
        }
    });

    glfwSetWindowCloseCallback(window_, [](GLFWwindow* w) {
        auto* self = static_cast<Window*>(glfwGetWindowUserPointer(w));
        if (!self) return;
        if (self->on_close_requested) {
            self->on_close_requested();
        }
    });

    const char* gl_vendor = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const char* gl_renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const char* gl_version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    log_msg(LogLevel::Info, std::string("OpenGL ready: ") +
                                (gl_vendor ? gl_vendor : "?") + " | " +
                                (gl_renderer ? gl_renderer : "?") + " | " +
                                (gl_version ? gl_version : "?"));
    return true;
}

void Window::shutdown() {
    if (window_) {
        glfwDestroyWindow(window_);
        window_ = nullptr;
        glfwTerminate();
    }
}

bool Window::should_close() const {
    return window_ ? (glfwWindowShouldClose(window_) == GLFW_TRUE) : true;
}

void Window::request_close() {
    if (window_) {
        glfwSetWindowShouldClose(window_, GLFW_TRUE);
    }
}

void Window::poll_events() {
    glfwPollEvents();
}

void Window::swap_buffers() {
    if (window_) {
        glfwSwapBuffers(window_);
    }
}

void Window::set_title(const std::string& title) {
    if (window_) {
        glfwSetWindowTitle(window_, title.c_str());
    }
}

void Window::set_vsync(bool enabled) {
    glfwSwapInterval(enabled ? 1 : 0);
}

} // namespace tessel

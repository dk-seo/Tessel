#include "tessel/render/camera.hpp"
#include "tessel/platform/input.hpp"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>

namespace tessel {

namespace {

Vec3 safe_normalize(const Vec3& v, const Vec3& fallback) {
    const f32 len_sq = glm::dot(v, v);
    if (!std::isfinite(len_sq) || len_sq < 1e-8f) {
        return fallback;
    }
    return v / std::sqrt(len_sq);
}

} // namespace

void Camera::set_perspective(f32 fov_deg, f32 aspect, f32 near_z, f32 far_z) {
    fov_deg_ = fov_deg;
    aspect_ = std::max(aspect, 0.01f);
    near_z_ = near_z;
    far_z_ = far_z;
    projection_ = glm::perspective(glm::radians(fov_deg_), aspect_, near_z_, far_z_);
}

void Camera::set_position(const Vec3& pos) {
    position_ = pos;
}

void Camera::set_target(const Vec3& target) {
    target_ = target;
}

void Camera::set_up(const Vec3& up) {
    up_ = safe_normalize(up, Vec3{0.0f, 1.0f, 0.0f});
}

Vec3 Camera::forward() const {
    return safe_normalize(target_ - position_, Vec3{0.0f, 0.0f, -1.0f});
}

Vec3 Camera::right() const {
    const Vec3 fwd = forward();
    Vec3 r = glm::cross(fwd, up_);
    if (glm::dot(r, r) < 1e-8f) {
        const Vec3 alt_up = (std::abs(fwd.y) > 0.9f) ? Vec3{0.0f, 0.0f, -1.0f} : Vec3{0.0f, 1.0f, 0.0f};
        r = glm::cross(fwd, alt_up);
    }
    return safe_normalize(r, Vec3{1.0f, 0.0f, 0.0f});
}

void Camera::update_view() {
    const Vec3 fwd = forward();
    const Vec3 r = right();
    const Vec3 safe_up = safe_normalize(glm::cross(r, fwd), Vec3{0.0f, 1.0f, 0.0f});
    view_ = glm::lookAt(position_, position_ + fwd, safe_up);
}

void DebugCamera::set_gameplay_preset(Camera& camera) {
    camera.set_position(Vec3{22.0f, 8.5f, 0.0f});
    camera.set_target(Vec3{0.0f, 8.0f, 0.0f});
    camera.set_up(Vec3{0.0f, 1.0f, 0.0f});
    camera.update_view();
}

void DebugCamera::set_orbit_preset(Camera& camera) {
    camera.set_position(Vec3{38.0f, 16.0f, 24.0f});
    camera.set_target(Vec3{0.0f, 6.0f, 0.0f});
    camera.set_up(Vec3{0.0f, 1.0f, 0.0f});
    camera.update_view();
}

void DebugCamera::update(Camera& camera, const Input& input, f32 dt, bool allow_mouse_controls, bool allow_keyboard) {
    Vec3 offset = camera.position() - camera.target();
    f32 radius = glm::length(offset);
    if (!std::isfinite(radius) || radius < 0.01f) radius = 1.0f;

    Vec3 fwd = camera.forward();
    Vec3 right = camera.right();
    Vec3 cam_up = safe_normalize(glm::cross(right, fwd), Vec3{0.0f, 1.0f, 0.0f});

    if (allow_mouse_controls) {
        const Vec2 delta = input.mouse_delta();

        // Unity-style Right Mouse Button orbit around target
        if (input.is_mouse_down(GLFW_MOUSE_BUTTON_RIGHT) && (std::abs(delta.x) > 0.0f || std::abs(delta.y) > 0.0f)) {
            f32 yaw = std::atan2(offset.z, offset.x) + glm::radians(delta.x * orbit_sensitivity);
            f32 pitch = std::asin(std::clamp(offset.y / radius, -0.99f, 0.99f)) + glm::radians(delta.y * orbit_sensitivity);
            pitch = std::clamp(pitch, -1.45f, 1.45f);

            Vec3 new_offset{
                radius * std::cos(pitch) * std::cos(yaw),
                radius * std::sin(pitch),
                radius * std::cos(pitch) * std::sin(yaw)
            };
            camera.set_position(camera.target() + new_offset);
        }

        // Middle Mouse Button pan
        if (input.is_mouse_down(GLFW_MOUSE_BUTTON_MIDDLE) && (std::abs(delta.x) > 0.0f || std::abs(delta.y) > 0.0f)) {
            Vec3 shift = (-right * delta.x + cam_up * delta.y) * pan_sensitivity * (radius * 0.06f);
            camera.set_position(camera.position() + shift);
            camera.set_target(camera.target() + shift);
        }

        // Scroll zoom
        const f32 scroll = input.scroll_delta();
        if (std::abs(scroll) > 1e-4f) {
            offset = camera.position() - camera.target();
            radius = std::max(1.5f, glm::length(offset) - scroll * zoom_sensitivity);
            camera.set_position(camera.target() + safe_normalize(offset, Vec3{0.0f, 0.0f, 1.0f}) * radius);
        }

        // Free-fly WASD when holding RMB
        if (allow_keyboard && input.is_mouse_down(GLFW_MOUSE_BUTTON_RIGHT)) {
            Vec3 move{0.0f};
            if (input.is_key_down(GLFW_KEY_W)) move += fwd;
            if (input.is_key_down(GLFW_KEY_S)) move -= fwd;
            if (input.is_key_down(GLFW_KEY_D)) move += right;
            if (input.is_key_down(GLFW_KEY_A)) move -= right;
            if (input.is_key_down(GLFW_KEY_E)) move += Vec3{0.0f, 1.0f, 0.0f};
            if (input.is_key_down(GLFW_KEY_Q)) move -= Vec3{0.0f, 1.0f, 0.0f};
            if (glm::length(move) > 1e-4f) {
                move = glm::normalize(move) * move_speed * dt;
                camera.set_position(camera.position() + move);
                camera.set_target(camera.target() + move);
            }
        }
    }

    camera.update_view();
}

} // namespace tessel

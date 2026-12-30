#pragma once

#include "tessel/core/types.hpp"

namespace tessel {

class Input;

class Camera {
public:
    Camera() = default;

    void set_perspective(f32 fov_deg, f32 aspect, f32 near_z, f32 far_z);
    void set_position(const Vec3& pos);
    void set_target(const Vec3& target);
    void set_up(const Vec3& up);
    void update_view();

    const Vec3& position() const { return position_; }
    const Vec3& target() const { return target_; }
    const Vec3& up() const { return up_; }
    f32 near_z() const { return near_z_; }
    f32 far_z() const { return far_z_; }
    f32 fov_deg() const { return fov_deg_; }

    Vec3 forward() const;
    Vec3 right() const;

    const Mat4& view() const { return view_; }
    const Mat4& projection() const { return projection_; }

private:
    Vec3 position_{35.0f, 10.0f, 0.0f};
    Vec3 target_{0.0f, 8.0f, 0.0f};
    Vec3 up_{0.0f, 1.0f, 0.0f};

    f32 fov_deg_ = 45.0f;
    f32 aspect_ = 16.0f / 9.0f;
    f32 near_z_ = 0.5f;
    f32 far_z_ = 1000.0f;

    Mat4 view_{1.0f};
    Mat4 projection_{1.0f};
};

class DebugCamera {
public:
    void set_gameplay_preset(Camera& camera);
    void set_orbit_preset(Camera& camera);
    void update(Camera& camera, const Input& input, f32 dt, bool allow_mouse_controls, bool allow_keyboard = true);

    f32 move_speed = 25.0f;
    f32 orbit_sensitivity = 0.25f;
    f32 pan_sensitivity = 0.05f;
    f32 zoom_sensitivity = 3.0f;
};

} // namespace tessel

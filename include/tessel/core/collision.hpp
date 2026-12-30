#pragma once

#include "tessel/core/types.hpp"

#include <array>
#include <optional>
#include <vector>

namespace tessel {

struct AABB {
    Vec3 min{0.0f};
    Vec3 max{0.0f};

    static AABB from_points(const std::vector<Vec3>& points);
    AABB transformed(const Mat4& matrix) const;
    Vec3 center() const { return (min + max) * 0.5f; }
    Vec3 half_extents() const { return (max - min) * 0.5f; }
    bool intersects(const AABB& other) const;
};

struct OBB {
    Vec3 center{0.0f};
    std::array<Vec3, 3> axes{Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}};
    Vec3 half_extents{0.5f};

    static OBB from_aabb(const AABB& local_aabb, const Mat4& world_transform);
    bool intersects(const OBB& other) const;
};

struct Sphere {
    Vec3 center{0.0f};
    f32 radius = 0.5f;

    bool intersects(const Sphere& other) const;
    bool intersects(const AABB& box) const;
};

struct Ray {
    Vec3 origin{0.0f};
    Vec3 direction{0.0f, 0.0f, -1.0f};

    static Ray from_screen(const Vec2& screen_pos, const Vec2& viewport_size,
                           const Mat4& view, const Mat4& projection);

    std::optional<f32> intersect_aabb(const AABB& box) const;
    std::optional<f32> intersect_obb(const OBB& box) const;
    std::optional<f32> intersect_sphere(const Sphere& sphere) const;
};

} // namespace tessel

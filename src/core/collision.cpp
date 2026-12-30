#include "tessel/core/collision.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace tessel {

AABB AABB::from_points(const std::vector<Vec3>& points) {
    if (points.empty()) {
        return AABB{Vec3{-0.5f}, Vec3{0.5f}};
    }
    AABB box;
    box.min = points[0];
    box.max = points[0];
    for (const auto& p : points) {
        box.min = glm::min(box.min, p);
        box.max = glm::max(box.max, p);
    }
    return box;
}

AABB AABB::transformed(const Mat4& matrix) const {
    const Vec3 corners[8] = {
        {min.x, min.y, min.z}, {max.x, min.y, min.z},
        {min.x, max.y, min.z}, {max.x, max.y, min.z},
        {min.x, min.y, max.z}, {max.x, min.y, max.z},
        {min.x, max.y, max.z}, {max.x, max.y, max.z}
    };
    AABB out;
    out.min = Vec3{std::numeric_limits<f32>::max()};
    out.max = Vec3{-std::numeric_limits<f32>::max()};
    for (const auto& c : corners) {
        const Vec3 wc = Vec3(matrix * Vec4(c, 1.0f));
        out.min = glm::min(out.min, wc);
        out.max = glm::max(out.max, wc);
    }
    return out;
}

bool AABB::intersects(const AABB& other) const {
    return (min.x <= other.max.x && max.x >= other.min.x) &&
           (min.y <= other.max.y && max.y >= other.min.y) &&
           (min.z <= other.max.z && max.z >= other.min.z);
}

OBB OBB::from_aabb(const AABB& local_aabb, const Mat4& world_transform) {
    OBB obb;
    const Vec3 local_center = local_aabb.center();
    const Vec3 local_extents = local_aabb.half_extents();
    obb.center = Vec3(world_transform * Vec4(local_center, 1.0f));

    for (int i = 0; i < 3; ++i) {
        Vec3 col = Vec3(world_transform[i]);
        const f32 scale = glm::length(col);
        obb.axes[i] = (scale > 1e-6f) ? (col / scale) : Vec3(i == 0, i == 1, i == 2);
        obb.half_extents[i] = local_extents[i] * scale;
    }
    return obb;
}

bool OBB::intersects(const OBB& other) const {
    constexpr f32 EPS = 1e-5f;
    f32 R[3][3];
    f32 absR[3][3];

    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            R[i][j] = glm::dot(axes[i], other.axes[j]);
            absR[i][j] = std::abs(R[i][j]) + EPS;
        }
    }

    const Vec3 t_world = other.center - center;
    const f32 t[3] = {
        glm::dot(t_world, axes[0]),
        glm::dot(t_world, axes[1]),
        glm::dot(t_world, axes[2])
    };
    const f32 a[3] = {half_extents.x, half_extents.y, half_extents.z};
    const f32 b[3] = {other.half_extents.x, other.half_extents.y, other.half_extents.z};

    // Test axes L = A0, A1, A2
    for (int i = 0; i < 3; ++i) {
        const f32 ra = a[i];
        const f32 rb = b[0] * absR[i][0] + b[1] * absR[i][1] + b[2] * absR[i][2];
        if (std::abs(t[i]) > ra + rb) return false;
    }

    // Test axes L = B0, B1, B2
    for (int j = 0; j < 3; ++j) {
        const f32 ra = a[0] * absR[0][j] + a[1] * absR[1][j] + a[2] * absR[2][j];
        const f32 rb = b[j];
        const f32 proj = std::abs(t[0] * R[0][j] + t[1] * R[1][j] + t[2] * R[2][j]);
        if (proj > ra + rb) return false;
    }

    // Test 9 cross-product axes L = Ai x Bj
    f32 ra = a[1] * absR[2][0] + a[2] * absR[1][0];
    f32 rb = b[1] * absR[0][2] + b[2] * absR[0][1];
    if (std::abs(t[2] * R[1][0] - t[1] * R[2][0]) > ra + rb) return false;

    ra = a[1] * absR[2][1] + a[2] * absR[1][1];
    rb = b[0] * absR[0][2] + b[2] * absR[0][0];
    if (std::abs(t[2] * R[1][1] - t[1] * R[2][1]) > ra + rb) return false;

    ra = a[1] * absR[2][2] + a[2] * absR[1][2];
    rb = b[0] * absR[0][1] + b[1] * absR[0][0];
    if (std::abs(t[2] * R[1][2] - t[1] * R[2][2]) > ra + rb) return false;

    ra = a[0] * absR[2][0] + a[2] * absR[0][0];
    rb = b[1] * absR[1][2] + b[2] * absR[1][1];
    if (std::abs(t[0] * R[2][0] - t[2] * R[0][0]) > ra + rb) return false;

    ra = a[0] * absR[2][1] + a[2] * absR[0][1];
    rb = b[0] * absR[1][2] + b[2] * absR[1][0];
    if (std::abs(t[0] * R[2][1] - t[2] * R[0][1]) > ra + rb) return false;

    ra = a[0] * absR[2][2] + a[2] * absR[0][2];
    rb = b[0] * absR[1][1] + b[1] * absR[1][0];
    if (std::abs(t[0] * R[2][2] - t[2] * R[0][2]) > ra + rb) return false;

    ra = a[0] * absR[1][0] + a[1] * absR[0][0];
    rb = b[1] * absR[2][2] + b[2] * absR[2][1];
    if (std::abs(t[1] * R[0][0] - t[0] * R[1][0]) > ra + rb) return false;

    ra = a[0] * absR[1][1] + a[1] * absR[0][1];
    rb = b[0] * absR[2][2] + b[2] * absR[2][0];
    if (std::abs(t[1] * R[0][1] - t[0] * R[1][1]) > ra + rb) return false;

    ra = a[0] * absR[1][2] + a[1] * absR[0][2];
    rb = b[0] * absR[2][1] + b[1] * absR[2][0];
    if (std::abs(t[1] * R[0][2] - t[0] * R[1][2]) > ra + rb) return false;

    return true;
}

Ray Ray::from_screen(const Vec2& screen_pos, const Vec2& viewport_size,
                     const Mat4& view, const Mat4& projection) {
    const f32 x = (2.0f * screen_pos.x) / std::max(viewport_size.x, 1.0f) - 1.0f;
    const f32 y = 1.0f - (2.0f * screen_pos.y) / std::max(viewport_size.y, 1.0f);

    const Mat4 inv_vp = glm::inverse(projection * view);
    Vec4 near_pt = inv_vp * Vec4(x, y, -1.0f, 1.0f);
    Vec4 far_pt = inv_vp * Vec4(x, y, 1.0f, 1.0f);
    near_pt /= near_pt.w;
    far_pt /= far_pt.w;

    Ray ray;
    ray.origin = Vec3(near_pt);
    ray.direction = glm::normalize(Vec3(far_pt - near_pt));
    return ray;
}

std::optional<f32> Ray::intersect_aabb(const AABB& box) const {
    f32 tmin = 0.0f;
    f32 tmax = std::numeric_limits<f32>::max();

    for (int i = 0; i < 3; ++i) {
        if (std::abs(direction[i]) < 1e-6f) {
            if (origin[i] < box.min[i] || origin[i] > box.max[i]) {
                return std::nullopt;
            }
        } else {
            const f32 inv_d = 1.0f / direction[i];
            f32 t1 = (box.min[i] - origin[i]) * inv_d;
            f32 t2 = (box.max[i] - origin[i]) * inv_d;
            if (t1 > t2) std::swap(t1, t2);
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            if (tmin > tmax) {
                return std::nullopt;
            }
        }
    }
    return tmin;
}

std::optional<f32> Ray::intersect_obb(const OBB& box) const {
    f32 tmin = 0.0f;
    f32 tmax = std::numeric_limits<f32>::max();
    const Vec3 delta = box.center - origin;

    for (int i = 0; i < 3; ++i) {
        const f32 e = glm::dot(box.axes[i], delta);
        const f32 f = glm::dot(direction, box.axes[i]);

        if (std::abs(f) > 1e-6f) {
            f32 t1 = (e - box.half_extents[i]) / f;
            f32 t2 = (e + box.half_extents[i]) / f;
            if (t1 > t2) std::swap(t1, t2);
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            if (tmin > tmax) {
                return std::nullopt;
            }
        } else if (-e - box.half_extents[i] > 0.0f || -e + box.half_extents[i] < 0.0f) {
            return std::nullopt;
        }
    }
    return tmin;
}

bool Sphere::intersects(const Sphere& other) const {
    const f32 r = std::max(0.0f, radius) + std::max(0.0f, other.radius);
    const Vec3 d = other.center - center;
    return glm::dot(d, d) <= r * r;
}

bool Sphere::intersects(const AABB& box) const {
    const Vec3 closest = glm::clamp(center, box.min, box.max);
    const Vec3 d = center - closest;
    const f32 r = std::max(0.0f, radius);
    return glm::dot(d, d) <= r * r;
}

std::optional<f32> Ray::intersect_sphere(const Sphere& sphere) const {
    const f32 a = glm::dot(direction, direction);
    if (a < 1e-8f) {
        return std::nullopt;
    }
    const f32 r = std::max(0.0f, sphere.radius);
    const Vec3 oc = origin - sphere.center;
    const f32 b = glm::dot(oc, direction);
    const f32 c = glm::dot(oc, oc) - r * r;

    // Origin starts inside or on the surface of the sphere.
    if (c <= 0.0f) {
        return 0.0f;
    }

    const f32 disc = b * b - a * c;
    if (disc < 0.0f) {
        return std::nullopt;
    }
    const f32 t = (-b - std::sqrt(disc)) / a;
    if (t < 0.0f) {
        return std::nullopt;
    }
    return t;
}

} // namespace tessel

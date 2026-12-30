#include "tessel/core/collision.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/platform/mesh.hpp"
#include "tessel/render/camera.hpp"

#include <GLFW/glfw3.h>
#include <cmath>
#include <iostream>

namespace {

int g_failures = 0;
int g_test_failures = 0;

#define EXPECT_TRUE(cond) \
    do { if (!(cond)) { std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << ": " << #cond << '\n'; ++g_failures; ++g_test_failures; } } while (0)
#define EXPECT_EQ(a, b) \
    do { if (!((a) == (b))) { std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << ": " << #a << " != " << #b << '\n'; ++g_failures; ++g_test_failures; } } while (0)

void run_test(const char* name, void (*fn)()) {
    g_test_failures = 0;
    fn();
    std::cout << (g_test_failures == 0 ? "[PASS] " : "[FAIL] ") << name << '\n';
}

bool is_finite_mat4(const tessel::Mat4& m) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (!std::isfinite(m[c][r])) return false;
    return true;
}

void test_camera_degenerate_axes() {
    tessel::Camera cam;
    cam.set_perspective(45.0f, 16.0f / 9.0f, 0.5f, 100.0f);
    tessel::Input input;
    tessel::DebugCamera dbg;

    cam.set_position({0, 10, 0});
    cam.set_target({0, 0, 0});
    cam.update_view();
    dbg.update(cam, input, 1.0f / 60.0f, false);
    EXPECT_TRUE(is_finite_mat4(cam.view()));

    cam.set_position({3, 3, 3});
    cam.set_target({3, 3, 3});
    cam.update_view();
    dbg.update(cam, input, 1.0f / 60.0f, false);
    EXPECT_TRUE(is_finite_mat4(cam.view()));
}

void test_mesh_winding_and_bounds() {
    auto check = [](const tessel::MeshCpuData& m) {
        EXPECT_TRUE(!m.vertices.empty() && !m.indices.empty() && (m.indices.size() % 3 == 0));
        int wrong = 0;
        for (std::size_t i = 0; i < m.indices.size(); i += 3) {
            const auto& v0 = m.vertices[m.indices[i + 0]];
            const auto& v1 = m.vertices[m.indices[i + 1]];
            const auto& v2 = m.vertices[m.indices[i + 2]];
            const tessel::Vec3 fn = glm::cross(v1.position - v0.position, v2.position - v0.position);
            if (glm::length(fn) < 1e-7f) continue;
            if (glm::dot(fn, v0.normal + v1.normal + v2.normal) <= 0.0f) ++wrong;
        }
        EXPECT_EQ(wrong, 0);
    };
    check(tessel::Mesh::build_quad_cpu());
    check(tessel::Mesh::build_cube_cpu());
    check(tessel::Mesh::build_sphere_cpu(12, 16));
    check(tessel::Mesh::build_cylinder_cpu(16));
    check(tessel::Mesh::build_torus_cpu(0.5f, 0.14f, 20, 12));
    check(tessel::Mesh::build_sphere_cpu(0, 0));
    check(tessel::Mesh::build_cylinder_cpu(0));
    check(tessel::Mesh::build_torus_cpu(0.5f, 0.14f, 0, 0));
}

void test_input_edge_consumption() {
    tessel::Input input;
    input.handle_key(GLFW_KEY_SPACE, GLFW_PRESS);
    input.begin_frame();
    EXPECT_TRUE(input.is_key_triggered(GLFW_KEY_SPACE));
    EXPECT_TRUE(input.consume_key_trigger(GLFW_KEY_SPACE));
    EXPECT_TRUE(!input.is_key_triggered(GLFW_KEY_SPACE));
    input.clear_triggers();
    EXPECT_TRUE(input.is_key_down(GLFW_KEY_SPACE));
}

void test_ray_from_screen() {
    tessel::Camera cam;
    cam.set_perspective(60.0f, 16.0f / 9.0f, 0.5f, 100.0f);
    cam.set_position({0, 0, 10});
    cam.set_target({0, 0, 0});
    cam.update_view();
    tessel::OBB box = tessel::OBB::from_aabb({{-1, -1, -1}, {1, 1, 1}}, tessel::Mat4(1.0f));
    tessel::Ray r = tessel::Ray::from_screen({640, 360}, {1280, 720}, cam.view(), cam.projection());
    EXPECT_TRUE(r.intersect_obb(box).has_value());
}

} // namespace

int main() {
    run_test("camera_degenerate_axes", test_camera_degenerate_axes);
    run_test("mesh_winding_and_bounds", test_mesh_winding_and_bounds);
    run_test("input_edge_consumption", test_input_edge_consumption);
    run_test("ray_from_screen", test_ray_from_screen);
    if (g_failures == 0) {
        std::cout << "All Lesson 07 tests passed!\n";
        return 0;
    }
    return 1;
}

#include "test_harness.hpp"
#include "tessel/platform/mesh.hpp"

#include <cmath>
#include <iostream>

TESSEL_TEST("platform.mesh", MeshWindingBoundsAndZeroSegments) {
    auto check_mesh = [](const char* label, const tessel::MeshCpuData& m, bool check_winding) {
        REQUIRE_TRUE(!m.vertices.empty());
        REQUIRE_TRUE(!m.indices.empty());
        EXPECT_EQ(m.indices.size() % 3u, 0u);
        EXPECT_TRUE(m.local_aabb.max.x > m.local_aabb.min.x);
        EXPECT_TRUE(m.local_aabb.max.y > m.local_aabb.min.y);

        int wrong_winding = 0;
        int bad_normals = 0;
        for (std::size_t i = 0; i < m.indices.size(); i += 3) {
            const auto& v0 = m.vertices[m.indices[i + 0]];
            const auto& v1 = m.vertices[m.indices[i + 1]];
            const auto& v2 = m.vertices[m.indices[i + 2]];
            const tessel::Vec3 face_n = glm::cross(v1.position - v0.position, v2.position - v0.position);
            if (glm::length(face_n) < 1e-7f) continue;
            const tessel::Vec3 avg_n = v0.normal + v1.normal + v2.normal;
            if (check_winding && glm::dot(face_n, avg_n) <= 0.0f) {
                ++wrong_winding;
            }
        }
        for (const auto& v : m.vertices) {
            const tessel::f32 len = glm::length(v.normal);
            if (!std::isfinite(len) || std::abs(len - 1.0f) > 0.05f) {
                ++bad_normals;
            }
        }
        if (wrong_winding > 0) {
            std::cerr << "  [" << label << "] wrong_winding triangles: " << wrong_winding << '\n';
        }
        if (bad_normals > 0) {
            std::cerr << "  [" << label << "] bad_normals vertices: " << bad_normals << '\n';
        }
        EXPECT_EQ(wrong_winding, 0);
        EXPECT_EQ(bad_normals, 0);
    };

    check_mesh("quad", tessel::Mesh::build_quad_cpu(), true);
    check_mesh("cube", tessel::Mesh::build_cube_cpu(), true);
    check_mesh("sphere", tessel::Mesh::build_sphere_cpu(12, 16), true);
    check_mesh("cylinder", tessel::Mesh::build_cylinder_cpu(16), true);
    check_mesh("torus", tessel::Mesh::build_torus_cpu(0.5f, 0.14f, 20, 12), true);

    check_mesh("sphere(0,0)", tessel::Mesh::build_sphere_cpu(0, 0), true);
    check_mesh("cylinder(0)", tessel::Mesh::build_cylinder_cpu(0), true);
    check_mesh("torus(0,0)", tessel::Mesh::build_torus_cpu(0.5f, 0.14f, 0, 0), true);
}

#include "test_harness.hpp"
#include "tessel/core/collision.hpp"
#include "tessel/render/camera.hpp"

TESSEL_TEST("core.collision", AabbSphereObbAndRay) {
    tessel::AABB a{{-1, -1, -1}, {1, 1, 1}};
    tessel::AABB b{{0.5f, 0.5f, 0.5f}, {2, 2, 2}};
    tessel::AABB c{{3, 3, 3}, {4, 4, 4}};
    EXPECT_TRUE(a.intersects(b));
    EXPECT_FALSE(a.intersects(c));

    tessel::Mat4 t1 = glm::mat4(1.0f);
    tessel::Mat4 t2 = glm::translate(glm::mat4(1.0f), tessel::Vec3{1.5f, 0.0f, 0.0f});
    t2 = glm::rotate(t2, glm::radians(45.0f), tessel::Vec3{0, 1, 0});
    tessel::Mat4 t3 = glm::translate(glm::mat4(1.0f), tessel::Vec3{5.0f, 0.0f, 0.0f});

    auto obb1 = tessel::OBB::from_aabb(a, t1);
    auto obb2 = tessel::OBB::from_aabb(a, t2);
    auto obb3 = tessel::OBB::from_aabb(a, t3);
    EXPECT_TRUE(obb1.intersects(obb2));
    EXPECT_FALSE(obb1.intersects(obb3));

    tessel::Ray ray{{0, 0, 5}, {0, 0, -1}};
    EXPECT_TRUE(ray.intersect_aabb(a).has_value());
    EXPECT_TRUE(ray.intersect_obb(obb1).has_value());
    EXPECT_FALSE(ray.intersect_obb(obb3).has_value());

    tessel::Ray away{{0, 0, 5}, {0, 0, 1}};
    EXPECT_FALSE(away.intersect_aabb(a).has_value());
    EXPECT_FALSE(away.intersect_obb(obb1).has_value());

    tessel::Ray inside{{0, 0, 0}, {1, 0, 0}};
    auto ti = inside.intersect_aabb(a);
    REQUIRE_TRUE(ti.has_value());
    EXPECT_NEAR(*ti, 0.0f, 1e-4f);

    tessel::Camera cam;
    cam.set_perspective(60.0f, 16.0f / 9.0f, 0.5f, 100.0f);
    cam.set_position({0, 0, 10});
    cam.set_target({0, 0, 0});
    cam.update_view();
    tessel::Ray center_ray = tessel::Ray::from_screen({640, 360}, {1280, 720}, cam.view(), cam.projection());
    EXPECT_TRUE(center_ray.intersect_obb(obb1).has_value());

    tessel::Sphere s1{{0, 0, 0}, 1.0f};
    tessel::Sphere s2{{1.5f, 0, 0}, 1.0f};
    tessel::Sphere s3{{4.0f, 0, 0}, 0.5f};
    EXPECT_TRUE(s1.intersects(s2));
    EXPECT_FALSE(s1.intersects(s3));
    EXPECT_TRUE(s1.intersects(a));
    EXPECT_FALSE(s3.intersects(a));

    auto rs_hit = tessel::Ray{{0, 0, 5}, {0, 0, -1}}.intersect_sphere(s1);
    REQUIRE_TRUE(rs_hit.has_value());
    EXPECT_NEAR(*rs_hit, 4.0f, 1e-4f);
    EXPECT_FALSE((tessel::Ray{{0, 2, 5}, {0, 0, -1}}.intersect_sphere(s1).has_value()));
    EXPECT_FALSE((tessel::Ray{{0, 0, 5}, {0, 0, 1}}.intersect_sphere(s1).has_value()));
    auto rs_in = tessel::Ray{{0, 0, 0.25f}, {1, 0, 0}}.intersect_sphere(s1);
    REQUIRE_TRUE(rs_in.has_value());
    EXPECT_NEAR(*rs_in, 0.0f, 1e-4f);

    // Rotated OBB SAT separation test: AABBs overlap, SAT separates along rotated axis.
    tessel::AABB unit{{-1, -1, -1}, {1, 1, 1}};
    tessel::Mat4 r_edge_a = glm::rotate(glm::mat4(1.0f), glm::radians(45.0f), tessel::Vec3{0, 0, 1});
    tessel::Mat4 r_edge_b = glm::translate(glm::mat4(1.0f), tessel::Vec3{2.4f, 1.50f, 0.0f});
    r_edge_b = glm::rotate(r_edge_b, glm::radians(45.0f), tessel::Vec3{0, 1, 0});
    EXPECT_TRUE(unit.transformed(r_edge_a).intersects(unit.transformed(r_edge_b)));
    EXPECT_FALSE(tessel::OBB::from_aabb(unit, r_edge_a).intersects(
        tessel::OBB::from_aabb(unit, r_edge_b)));
}

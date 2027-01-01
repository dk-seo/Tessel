#include "test_harness.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/render/camera.hpp"

TESSEL_TEST("render.camera", CameraDegenerateAxes) {
    tessel::Camera cam;
    cam.set_perspective(45.0f, 16.0f / 9.0f, 0.5f, 100.0f);
    tessel::Input input;
    tessel::DebugCamera dbg;

    cam.set_position(tessel::Vec3{0.0f, 10.0f, 0.0f});
    cam.set_target(tessel::Vec3{0.0f, 0.0f, 0.0f});
    cam.update_view();
    dbg.update(cam, input, 1.0f / 60.0f, false);
    EXPECT_TRUE(tessel::test::is_finite_mat4(cam.view()));
    EXPECT_TRUE(tessel::test::is_finite_vec3(cam.right()));
    EXPECT_TRUE(tessel::test::is_finite_vec3(cam.forward()));

    cam.set_position(tessel::Vec3{3.0f, 3.0f, 3.0f});
    cam.set_target(tessel::Vec3{3.0f, 3.0f, 3.0f});
    cam.update_view();
    dbg.update(cam, input, 1.0f / 60.0f, false);
    EXPECT_TRUE(tessel::test::is_finite_mat4(cam.view()));
    EXPECT_TRUE(tessel::test::is_finite_vec3(cam.right()));
    EXPECT_TRUE(tessel::test::is_finite_vec3(cam.forward()));
}

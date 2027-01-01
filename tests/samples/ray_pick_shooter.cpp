#include "test_harness.hpp"
#include "tessel/core/ecs.hpp"
#include "tessel/core/event_bus.hpp"
#include "tessel/engine/components.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/render/camera.hpp"
#include "tessel/samples/ray_pick_shooter.hpp"

#include <GLFW/glfw3.h>

TESSEL_TEST("samples.gallery", RayPickShooterAimAndHit) {
    tessel::World world;
    tessel::Camera camera;
    tessel::Input input;
    tessel::EventBus events;

    const tessel::Vec2 vp{1280.0f, 720.0f};
    camera.set_perspective(45.0f, vp.x / vp.y, 0.5f, 1000.0f);

    tessel::SampleContext ctx;
    ctx.world = &world;
    ctx.camera = &camera;
    ctx.input = &input;
    ctx.events = &events;
    ctx.viewport_size = vp;

    tessel::RayPickShooterSample gallery;
    gallery.on_enter(ctx);

    for (int i = 0; i < 15; ++i) {
        gallery.on_update(1.0f / 60.0f);
    }

    tessel::Entity* t0 = world.find_by_name("Target_0");
    REQUIRE_NOT_NULL(t0);
    const tessel::Vec3 target_pos = t0->get_component<tessel::TransformComponent>()->position;

    tessel::Vec4 clip = camera.projection() * camera.view() * tessel::Vec4(target_pos, 1.0f);
    clip /= clip.w;
    const tessel::f64 sx = (clip.x * 0.5 + 0.5) * vp.x;
    const tessel::f64 sy = (1.0 - (clip.y * 0.5 + 0.5)) * vp.y;

    input.handle_cursor_pos(sx, sy);
    input.handle_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS);
    gallery.on_update(1.0f / 60.0f);
    input.clear_triggers();

    EXPECT_EQ(gallery.shots(), 1);
    EXPECT_EQ(gallery.hits(), 1);
    EXPECT_TRUE(gallery.score() > 0);
    EXPECT_EQ(gallery.active_flashes(), 1u);

    for (int i = 0; i < 20; ++i) {
        gallery.on_update(1.0f / 60.0f);
    }
    EXPECT_EQ(gallery.active_flashes(), 0u);

    gallery.on_exit();
}

TESSEL_TEST("samples.gallery", RayPickShooterHeadlessSmoke) {
    tessel::EventBus events;
    tessel::World world;
    tessel::SampleContext ctx;
    ctx.world = &world;
    ctx.events = &events;

    tessel::RayPickShooterSample gallery;
    gallery.on_enter(ctx);
    EXPECT_EQ(world.find_by_tag("Target").size(), 6u);
    EXPECT_FALSE(gallery.round_over());
    for (int i = 0; i < 60; ++i) {
        gallery.on_update(1.0f / 60.0f);
        world.update_all(1.0f / 60.0f);
    }
    gallery.on_exit();
    world.clear();
}

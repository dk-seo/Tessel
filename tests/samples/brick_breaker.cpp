#include "test_harness.hpp"
#include "tessel/core/ecs.hpp"
#include "tessel/core/event_bus.hpp"
#include "tessel/engine/components.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/samples/brick_breaker.hpp"

#include <GLFW/glfw3.h>
#include <cmath>

TESSEL_TEST("samples.breakout", BrickBreaker2HpSeparation) {
    tessel::World world;
    tessel::Input input;
    tessel::EventBus events;
    tessel::SampleContext ctx;
    ctx.world = &world;
    ctx.input = &input;
    ctx.events = &events;

    tessel::BrickBreakerSample breakout;
    breakout.on_enter(ctx);
    EXPECT_EQ(breakout.bricks_remaining(), 32u);

    input.handle_key(GLFW_KEY_SPACE, GLFW_PRESS);
    breakout.on_update(1.0f / 60.0f);
    input.clear_triggers();

    tessel::Entity* brick = world.find_by_name("Brick_0_0");
    tessel::Entity* ball = world.find_by_name("EnergyBall");
    REQUIRE_NOT_NULL(brick);
    REQUIRE_NOT_NULL(ball);

    const auto* btc_brick = brick->get_component<tessel::TransformComponent>();
    auto* btc_ball = ball->get_component<tessel::TransformComponent>();
    btc_ball->position = btc_brick->position + tessel::Vec3{0.0f, 0.0f, -0.50f};

    for (int i = 0; i < 3; ++i) {
        breakout.on_update(1.0f / 60.0f);
        world.update_all(1.0f / 60.0f);
    }

    EXPECT_EQ(breakout.bricks_remaining(), 32u);
    auto* after = world.find_by_name("Brick_0_0");
    REQUIRE_NOT_NULL(after);
    EXPECT_EQ(after->get_component<tessel::MeshRendererComponent>()->material_name, "BrickAmber");
    EXPECT_TRUE(std::abs(btc_ball->position.z - btc_brick->position.z) > 0.77f);

    breakout.on_exit();
}

TESSEL_TEST("samples.breakout", BrickBreakerHeadlessSmoke) {
    tessel::EventBus events;
    tessel::World world;
    tessel::SampleContext ctx;
    ctx.world = &world;
    ctx.events = &events;

    tessel::BrickBreakerSample breakout;
    breakout.on_enter(ctx);
    EXPECT_EQ(breakout.bricks_remaining(), 32u);
    EXPECT_EQ(breakout.balls_left(), 3);
    for (int i = 0; i < 60; ++i) {
        breakout.on_update(1.0f / 60.0f);
        world.update_all(1.0f / 60.0f);
    }
    breakout.on_exit();
    world.clear();
}

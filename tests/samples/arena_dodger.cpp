#include "test_harness.hpp"
#include "tessel/core/ecs.hpp"
#include "tessel/core/event_bus.hpp"
#include "tessel/engine/components.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/samples/arena_dodger.hpp"

TESSEL_TEST("samples.arena", ArenaDodgerGameplay) {
    tessel::World world;
    tessel::Input input;
    tessel::EventBus events;
    int score_events = 0;
    auto sub = events.subscribe<tessel::SampleScoreEvent>([&](const tessel::SampleScoreEvent& e) {
        if (e.sample_id == "arena") ++score_events;
    });

    tessel::SampleContext ctx;
    ctx.world = &world;
    ctx.input = &input;
    ctx.events = &events;

    tessel::ArenaDodgerSample arena;
    arena.on_enter(ctx);

    tessel::Entity* player = world.find_by_name("PlayerCore");
    tessel::Entity* orb = world.find_by_name("EnergyOrb");
    REQUIRE_NOT_NULL(player);
    REQUIRE_NOT_NULL(orb);

    const tessel::f32 start_dist = glm::length(tessel::Vec2{
        player->get_component<tessel::TransformComponent>()->position.x,
        player->get_component<tessel::TransformComponent>()->position.z
    });
    arena.on_update(1.0f / 60.0f);
    const tessel::f32 after_dist = glm::length(tessel::Vec2{
        player->get_component<tessel::TransformComponent>()->position.x,
        player->get_component<tessel::TransformComponent>()->position.z
    });
    EXPECT_TRUE(after_dist < start_dist);

    player->get_component<tessel::TransformComponent>()->position =
        orb->get_component<tessel::TransformComponent>()->position;
    arena.on_update(1.0f / 60.0f);
    EXPECT_TRUE(arena.score() >= 100);
    EXPECT_EQ(score_events, 1);

    player->get_component<tessel::TransformComponent>()->position = tessel::Vec3{0.0f, 0.9f, 0.5f};
    arena.on_update(1.0f / 60.0f);
    EXPECT_EQ(arena.lives(), 2);

    arena.on_exit();
}

TESSEL_TEST("samples.arena", ArenaDodgerHeadlessSmoke) {
    tessel::EventBus events;
    tessel::World world;
    tessel::SampleContext ctx;
    ctx.world = &world;
    ctx.events = &events;

    tessel::ArenaDodgerSample arena;
    arena.on_enter(ctx);
    EXPECT_TRUE(world.entities().size() >= 18u);
    EXPECT_EQ(arena.lives(), 3);
    EXPECT_FALSE(arena.game_over());
    for (int i = 0; i < 60; ++i) {
        arena.on_update(1.0f / 60.0f);
        world.update_all(1.0f / 60.0f);
    }
    arena.on_exit();
    world.clear();
}

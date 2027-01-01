#include "test_harness.hpp"
#include "script/script_fixture.hpp"
#include "tessel/samples/lua_sample_game.hpp"

TESSEL_TEST("samples.lua", LuaOrbitalCollectorSpawnsTicksAndScores) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    int score_events = 0;
    auto sub = f.events.subscribe<tessel::SampleScoreEvent>([&](const tessel::SampleScoreEvent& ev) {
        if (ev.sample_id == "lua") ++score_events;
    });

    tessel::SampleContext ctx;
    ctx.world = &f.world;
    ctx.events = &f.events;
    ctx.input = &f.input;
    ctx.script_manager = &f.mgr;
    ctx.script_state = &f.state;

    tessel::LuaSampleGame game;
    game.on_enter(ctx);

    REQUIRE_NOT_NULL(f.world.find_by_name("LuaPlayer"));
    REQUIRE_NOT_NULL(f.world.find_by_name("LuaOrb"));
    EXPECT_EQ(f.world.find_by_tag("Hazard").size(), 4u);

    for (int i = 0; i < 60; ++i) {
        game.on_update(1.0f / 60.0f);
        f.world.update_all(1.0f / 60.0f);
    }
    EXPECT_FALSE(f.mgr.last_error(tessel::ScriptLanguage::Lua).has_value());

    tessel::Entity* player = f.world.find_by_name("LuaPlayer");
    tessel::Entity* orb = f.world.find_by_name("LuaOrb");
    player->get_component<tessel::TransformComponent>()->position =
        orb->get_component<tessel::TransformComponent>()->position;
    f.world.update_all(1.0f / 60.0f);
    EXPECT_TRUE(game.score() >= 100);
    EXPECT_EQ(score_events, 1);

    game.on_exit();
}

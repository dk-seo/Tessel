#ifdef TESSEL_HAS_PYTHON

#include "test_harness.hpp"
#include "script/script_fixture.hpp"
#include "tessel/samples/python_sample_game.hpp"

TESSEL_TEST("samples.python", PythonCyberGridSpawnsTicksAndScores) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    int score_events = 0;
    auto sub = f.events.subscribe<tessel::SampleScoreEvent>([&](const tessel::SampleScoreEvent& ev) {
        if (ev.sample_id == "python") ++score_events;
    });

    tessel::SampleContext ctx;
    ctx.world = &f.world;
    ctx.events = &f.events;
    ctx.input = &f.input;
    ctx.script_manager = &f.mgr;
    ctx.script_state = &f.state;

    tessel::PythonSampleGame game;
    game.on_enter(ctx);

    REQUIRE_NOT_NULL(f.world.find_by_name("PyPlayer"));
    REQUIRE_NOT_NULL(f.world.find_by_name("PyCrystal"));
    EXPECT_EQ(f.world.find_by_tag("Hazard").size(), 4u);

    for (int i = 0; i < 60; ++i) {
        game.on_update(1.0f / 60.0f);
        f.world.update_all(1.0f / 60.0f);
    }
    EXPECT_FALSE(f.mgr.last_error(tessel::ScriptLanguage::Python).has_value());

    tessel::Entity* player = f.world.find_by_name("PyPlayer");
    tessel::Entity* crystal = f.world.find_by_name("PyCrystal");
    player->get_component<tessel::TransformComponent>()->position =
        crystal->get_component<tessel::TransformComponent>()->position;
    f.world.update_all(1.0f / 60.0f);
    EXPECT_TRUE(game.score() >= 150);
    EXPECT_EQ(score_events, 1);

    game.on_exit();
}

#endif // TESSEL_HAS_PYTHON

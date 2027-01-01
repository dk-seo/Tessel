#include "test_harness.hpp"
#include "script/script_fixture.hpp"

#include <GLFW/glfw3.h>
#include <chrono>
#include <string>
#include <thread>

namespace {

struct LuaNumericTarget : tessel::Component {
    std::string type_name() const override { return "LuaNumericTarget"; }
    tessel::i32 i = 0;
    tessel::u32 u = 0;
    tessel::EntityId eid{};
};

void ensure_lua_numeric_target() {
    auto& reg = tessel::TypeRegistry::instance();
    if (auto& t = reg.register_type<LuaNumericTarget>("LuaNumericTarget"); t.fields.empty()) {
        t.fields.push_back(tessel::TypeRegistry::make_field("I", &LuaNumericTarget::i));
        t.fields.push_back(tessel::TypeRegistry::make_field("U", &LuaNumericTarget::u));
        t.fields.push_back(tessel::TypeRegistry::make_field("E", &LuaNumericTarget::eid));
        t.factory = tessel::TypeRegistry::make_default_component_factory<LuaNumericTarget>();
    }
}

} // namespace

TESSEL_TEST("script.lua", ReflectedFieldsAndMethods) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    tessel::Entity* e = f.world.create_entity("LuaHero", "Hero");
    e->add_component<tessel::TransformComponent>();
    e->add_component<tessel::PointLightComponent>(nullptr);

    auto* sc = e->add_component<tessel::ScriptComponent>(&f.mgr);
    sc->language = tessel::ScriptLanguage::Lua;
    sc->inline_source = R"(
        function on_init(ent)
            local tc = ent:get_component("TransformComponent")
            tc.Position = Vec3(1.0, 2.0, 3.0)
            tc:translate(Vec3(4.0, 5.0, 6.0))
            local pl = ent:get_component("PointLightComponent")
            pl.Color = Vec4(0.2, 0.4, 0.8, 6.5)
            pl.Radius = 19.5
            local m = tc:world_matrix()
            tessel.state.set_number("m30", m[13])
            tessel.state.set_number("m32", m[15])
        end
    )";
    f.world.init_all();

    EXPECT_TRUE(sc->last_error_msg.empty());
    EXPECT_EQ(e->get_component<tessel::TransformComponent>()->position, (tessel::Vec3{5.0f, 7.0f, 9.0f}));
    EXPECT_EQ(e->get_component<tessel::PointLightComponent>()->color, (tessel::Vec4{0.2f, 0.4f, 0.8f, 6.5f}));
    EXPECT_NEAR(e->get_component<tessel::PointLightComponent>()->radius, 19.5f, 1e-4f);
    EXPECT_NEAR(f.state.get_number("m30"), 5.0, 1e-4);
    EXPECT_NEAR(f.state.get_number("m32"), 9.0, 1e-4);
}

TESSEL_TEST("script.lua", ReadOnlyFieldWriteFailsCleanly) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    tessel::Entity* e = f.world.create_entity("RoEnt");
    e->add_component<tessel::ScriptComponent>(&f.mgr);
    auto h = f.mgr.create_from_string(
        "function on_init(ent) local c = ent:get_component('ScriptComponent'); c.LastError = 'nope' end",
        "ro_test", e->id(), tessel::ScriptLanguage::Lua);
    REQUIRE_TRUE(h.valid());
    EXPECT_FALSE(f.mgr.call_init(h));
    EXPECT_TRUE(f.mgr.last_error(tessel::ScriptLanguage::Lua).has_value());
    f.mgr.destroy_instance(h);
}

TESSEL_TEST("script.lua", LifecycleHooksIncludingOnDrawAndShutdown) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    tessel::Entity* e = f.world.create_entity("LifecycleLua");
    auto* sc = e->add_component<tessel::ScriptComponent>(&f.mgr);
    sc->language = tessel::ScriptLanguage::Lua;
    sc->inline_source = R"(
        function on_init(ent) tessel.state.set_number("init", 1) end
        function on_update(ent, dt) tessel.state.set_number("upd", tessel.state.get_number("upd", 0) + 1) end
        function on_draw(ent, dt) tessel.state.set_number("drw", tessel.state.get_number("drw", 0) + dt) end
        function on_shutdown(ent) tessel.state.set_number("shut", 1) end
    )";
    f.world.init_all();
    f.world.update_all(1.0f / 60.0f);
    f.world.draw_all(0.25f);
    EXPECT_EQ(f.state.get_number("init"), 1.0);
    EXPECT_EQ(f.state.get_number("upd"), 1.0);
    EXPECT_NEAR(f.state.get_number("drw"), 0.25, 1e-4);

    f.world.clear();
    EXPECT_EQ(f.state.get_number("shut"), 1.0);
}

TESSEL_TEST("script.lua", HotReloadReplacesBehavior) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    tessel::Entity* e = f.world.create_entity("ReloadTarget");
    auto* sc = e->add_component<tessel::ScriptComponent>(&f.mgr);
    sc->language = tessel::ScriptLanguage::Lua;
    sc->inline_source = R"(
        function on_init(ent) tessel.state.set_number("ver", 1) end
        function on_update(ent, dt) tessel.state.set_number("acc", tessel.state.get_number("acc", 0) + 1) end
    )";
    f.world.init_all();
    f.world.update_all(1.0f / 60.0f);
    EXPECT_EQ(f.state.get_number("ver"), 1.0);
    EXPECT_EQ(f.state.get_number("acc"), 1.0);

    sc->inline_source = R"(
        function on_init(ent) tessel.state.set_number("ver", 2) end
        function on_update(ent, dt) tessel.state.set_number("acc", tessel.state.get_number("acc", 0) + 10) end
    )";
    EXPECT_TRUE(sc->reload());
    f.world.update_all(1.0f / 60.0f);
    EXPECT_EQ(f.state.get_number("ver"), 2.0);
    EXPECT_EQ(f.state.get_number("acc"), 11.0);
}

TESSEL_TEST("script.lua", FailedHotReloadRollbackPreservesUpdateAndEvents) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    tessel::Entity* rb = f.world.create_entity("RollbackEnt");
    auto* sc = rb->add_component<tessel::ScriptComponent>(&f.mgr);
    sc->language = tessel::ScriptLanguage::Lua;
    sc->inline_source = R"(
        function on_init(ent)
            tessel.events.on("rb_evt", function(n, s)
                tessel.state.set_number("rb_evt_cnt", tessel.state.get_number("rb_evt_cnt", 0) + n)
            end)
        end
        function on_update(ent, dt)
            tessel.state.set_number("rb_ticks", tessel.state.get_number("rb_ticks", 0) + 1)
        end
    )";
    f.world.init_all();
    f.world.update_all(1.0f / 60.0f);
    f.events.publish(tessel::ScriptEvent{"rb_evt", 1.0, ""});
    EXPECT_EQ(f.state.get_number("rb_ticks"), 1.0);
    EXPECT_EQ(f.state.get_number("rb_evt_cnt"), 1.0);

    sc->inline_source = "function broken( syntax error";
    EXPECT_FALSE(sc->reload());
    f.world.update_all(1.0f / 60.0f);
    f.events.publish(tessel::ScriptEvent{"rb_evt", 2.0, ""});
    EXPECT_EQ(f.state.get_number("rb_ticks"), 2.0);
    EXPECT_EQ(f.state.get_number("rb_evt_cnt"), 3.0);
}

TESSEL_TEST("script.lua", DanglingEntityHandleRaisesSafeError) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    tessel::Entity* temp = f.world.create_entity("Temp");
    temp->add_component<tessel::TransformComponent>();
    auto handle = f.mgr.create_from_string(
        "local saved; function on_init(ent) saved = ent end function on_update(ent, dt) local _ = saved:name() end",
        "dangling_test", temp->id(), tessel::ScriptLanguage::Lua);
    REQUIRE_TRUE(handle.valid());
    EXPECT_TRUE(f.mgr.call_init(handle));

    f.world.destroy_entity(temp->id());
    f.world.flush_destroyed();
    EXPECT_FALSE(f.mgr.call_update(handle, 1.0f / 60.0f));
    REQUIRE_TRUE(f.mgr.last_error(tessel::ScriptLanguage::Lua).has_value());
    EXPECT_CONTAINS(f.mgr.last_error(tessel::ScriptLanguage::Lua)->message, "destroyed entity");
    f.mgr.destroy_instance(handle);
}

TESSEL_TEST("script.lua", SelfRemovalDuringUpdate) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    tessel::Entity* sr = f.world.create_entity("SelfRemover");
    auto* sc = sr->add_component<tessel::ScriptComponent>(&f.mgr);
    sc->language = tessel::ScriptLanguage::Lua;
    sc->inline_source = R"(
        function on_update(ent, dt)
            ent:remove_component("ScriptComponent")
            tessel.state.set_number("self_rm_ok", 1)
        end
    )";
    sc->on_init();
    f.world.update_all(1.0f / 60.0f);
    EXPECT_EQ(f.state.get_number("self_rm_ok"), 1.0);
    EXPECT_FALSE(sr->has_component<tessel::ScriptComponent>());
}

TESSEL_TEST("script.lua", SelfRemovalInsideEventCallback) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    tessel::Entity* sr = f.world.create_entity("EvtSelfRemover");
    auto* sc = sr->add_component<tessel::ScriptComponent>(&f.mgr);
    sc->language = tessel::ScriptLanguage::Lua;
    sc->inline_source = R"(
        function on_init(ent)
            tessel.events.on("self_rm", function(n, s)
                ent:remove_component("ScriptComponent")
                tessel.state.set_number("evt_rm_ok", n)
            end)
        end
    )";
    sc->on_init();
    f.events.publish(tessel::ScriptEvent{"self_rm", 7.0, ""});
    EXPECT_EQ(f.state.get_number("evt_rm_ok"), 7.0);
    EXPECT_FALSE(sr->has_component<tessel::ScriptComponent>());
}

TESSEL_TEST("script.lua", SandboxStripsUnsafeGlobalsAndEvalEnvIsolation) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    std::string out;
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Lua,
        "tostring(os)..','..tostring(io)..','..tostring(package)..','..tostring(debug)..','.."
        "tostring(dofile)..','..tostring(loadfile)..','..tostring(load)..','..tostring(collectgarbage)..','..tostring(_G)",
        &out));
    EXPECT_EQ(out, "nil,nil,nil,nil,nil,nil,nil,nil,nil");

    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Lua, "math = nil; repl_secret = 42", &out));
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Lua, "repl_secret", &out));
    EXPECT_EQ(out, "42");
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Lua, "math ~= nil", &out));
    EXPECT_EQ(out, "true");

    tessel::Entity* e = f.world.create_entity("MathCheck");
    auto h = f.mgr.create_from_string(
        "function on_init(ent) tessel.state.set_number('sin0', math.sin(0) + 1) end",
        "math_intact", e->id(), tessel::ScriptLanguage::Lua);
    REQUIRE_TRUE(h.valid());
    EXPECT_TRUE(f.mgr.call_init(h));
    EXPECT_EQ(f.state.get_number("sin0"), 1.0);
    f.mgr.destroy_instance(h);
}

TESSEL_TEST("script.lua", InstructionLimitAbortsInfiniteLoop) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua(10000));

    std::string out;
    EXPECT_FALSE(f.mgr.eval(tessel::ScriptLanguage::Lua, "while true do end", &out));
    EXPECT_CONTAINS(out, "instruction limit");
}

TESSEL_TEST("script.lua", NestedEventEmitPreservesOuterInstructionLimit) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua(15000));

    tessel::Entity* e = f.world.create_entity("NestedHook");
    auto h = f.mgr.create_from_string(R"(
        function on_init(ent)
            tessel.events.on("noop", function(n, s) end)
        end
        function on_update(ent, dt)
            tessel.events.emit("noop", 1, "x")
            while true do end
        end
    )", "nested_hook", e->id(), tessel::ScriptLanguage::Lua);
    REQUIRE_TRUE(h.valid() && f.mgr.call_init(h));
    EXPECT_FALSE(f.mgr.call_update(h, 1.0f / 60.0f));
    REQUIRE_TRUE(f.mgr.last_error(tessel::ScriptLanguage::Lua).has_value());
    EXPECT_CONTAINS(f.mgr.last_error(tessel::ScriptLanguage::Lua)->message, "instruction limit");
    f.mgr.destroy_instance(h);
}

TESSEL_TEST("script.lua", Vec2Vec3Vec4ArithmeticAndDivideByZero) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    std::string out;
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Lua, "Vec3(3, 4, 0):length()", &out));
    EXPECT_NEAR(std::stod(out), 5.0, 1e-4);

    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Lua, "(Vec4(1,2,3,4) / 2):dot(Vec4(2,0,0,0))", &out));
    EXPECT_NEAR(std::stod(out), 1.0, 1e-4);

    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Lua, "(-Vec4(1,2,3,4)).w", &out));
    EXPECT_NEAR(std::stod(out), -4.0, 1e-4);

    EXPECT_FALSE(f.mgr.eval(tessel::ScriptLanguage::Lua, "Vec2(1, 2) / 0", &out));
    EXPECT_FALSE(f.mgr.eval(tessel::ScriptLanguage::Lua, "Vec3(1, 2, 3) / 0", &out));
    EXPECT_FALSE(f.mgr.eval(tessel::ScriptLanguage::Lua, "Vec4(1, 2, 3, 4) / 0", &out));
}

TESSEL_TEST("script.lua", NumericBoundsAndInvalidEntityIdRejection) {
    ensure_lua_numeric_target();
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    std::string out;
    EXPECT_FALSE(f.mgr.eval(tessel::ScriptLanguage::Lua, "tessel.world.find_by_id(-5)", &out));
    EXPECT_FALSE(f.mgr.eval(tessel::ScriptLanguage::Lua, "tessel.world.destroy_entity(-1)", &out));

    tessel::Entity* e = f.world.create_entity("NumE");
    auto* c = e->add_component<LuaNumericTarget>();
    c->i = 7;
    c->u = 8u;
    c->eid = tessel::EntityId{9u};

    auto h = f.mgr.create_from_string(R"(
        function fails(ent, fn)
            local comp = ent:get_component("LuaNumericTarget")
            return not pcall(function() fn(comp) end)
        end
        function on_init(ent)
            local n = 0
            if fails(ent, function(comp) comp.U = -1 end) then n = n + 1 end
            if fails(ent, function(comp) comp.I = 1e30 end) then n = n + 1 end
            if fails(ent, function(comp) comp.I = 0/0 end) then n = n + 1 end
            if fails(ent, function(comp) comp.E = -3 end) then n = n + 1 end
            if fails(ent, function(comp) comp.Missing = 1 end) then n = n + 1 end
            if fails(ent, function(comp) ent:add_component("NoSuchComp") end) then n = n + 1 end
            tessel.state.set_number("lua_num_fails", n)
        end
    )", "num_bounds", e->id(), tessel::ScriptLanguage::Lua);
    REQUIRE_TRUE(h.valid() && f.mgr.call_init(h));
    EXPECT_EQ(f.state.get_number("lua_num_fails"), 6.0);
    EXPECT_EQ(c->i, 7);
    EXPECT_EQ(c->u, 8u);
    EXPECT_EQ(c->eid.value, 9u);
    f.mgr.destroy_instance(h);
}

TESSEL_TEST("script.lua", InputPollingAndUiKeyboardCapture) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    f.input.handle_key(GLFW_KEY_W, GLFW_PRESS);
    f.input.handle_cursor_pos(320.0, 240.0);
    f.ui_captures_keyboard = true;

    std::string out;
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Lua, "tessel.input.is_key_down(tessel.Key.W)", &out));
    EXPECT_EQ(out, "true");
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Lua, "tessel.input.is_key_triggered(tessel.Key.W)", &out));
    EXPECT_EQ(out, "true");
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Lua, "tessel.input.ui_captures_keyboard()", &out));
    EXPECT_EQ(out, "true");
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Lua, "tessel.input.mouse_pos().x", &out));
    EXPECT_NEAR(std::stod(out), 320.0, 1e-4);
}

TESSEL_TEST("script.lua", EventsPubSubAndAutoUnsubscribeOnDestroy) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    tessel::Entity* e = f.world.create_entity("Listener");
    auto h = f.mgr.create_from_string(R"(
        function on_init(ent)
            tessel.events.on("ping", function(num, str)
                local cur = tessel.state.get_number("pings", 0)
                tessel.state.set_number("pings", cur + num)
                tessel.state.set_string("last_str", str)
            end)
        end
    )", "event_test", e->id(), tessel::ScriptLanguage::Lua);
    REQUIRE_TRUE(h.valid() && f.mgr.call_init(h));

    f.events.publish(tessel::ScriptEvent{"ping", 4.0, "hello"});
    EXPECT_EQ(f.state.get_number("pings"), 4.0);
    EXPECT_EQ(f.state.get_string("last_str"), "hello");

    f.mgr.destroy_instance(h);
    f.events.publish(tessel::ScriptEvent{"ping", 10.0, "ignored"});
    EXPECT_EQ(f.state.get_number("pings"), 4.0);
}

TESSEL_TEST("script.lua", DiskHotReloadAndMissingFileRecovery) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    tessel::test::TempFileGuard tmp("tessel_hot_lua.lua");
    tessel::Entity* e = f.world.create_entity("FileEnt");
    auto* sc = e->add_component<tessel::ScriptComponent>(&f.mgr);
    sc->script_path = tmp.path();
    sc->on_init();
    EXPECT_FALSE(sc->is_loaded());
    EXPECT_FALSE(sc->last_error_msg.empty());

    tmp.write("function on_init(e) tessel.state.set_number('disk_lua', 1) end\n");
    EXPECT_TRUE(sc->reload());
    EXPECT_EQ(f.state.get_number("disk_lua"), 1.0);

    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    tmp.write("function on_init(e) tessel.state.set_number('disk_lua', 2) end\n");
    f.mgr.poll_hot_reload();
    EXPECT_EQ(f.state.get_number("disk_lua"), 2.0);
}

TESSEL_TEST("script.lua", MultiEntityIsolationAndErrorStress) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    for (int i = 0; i < 50; ++i) {
        tessel::Entity* se = f.world.create_entity("LuaStress_" + std::to_string(i));
        auto* ssc = se->add_component<tessel::ScriptComponent>(&f.mgr);
        ssc->inline_source =
            "local c = 0\nfunction on_update(e, dt) c = c + 1; "
            "tessel.state.set_number('stress_sum', tessel.state.get_number('stress_sum', 0) + 1) end";
        ssc->on_init();
    }
    f.world.update_all(1.0f / 60.0f);
    EXPECT_EQ(f.state.get_number("stress_sum"), 50.0);

    std::string out;
    for (int i = 0; i < 200; ++i) {
        EXPECT_FALSE(f.mgr.eval(tessel::ScriptLanguage::Lua, "local bad = (", &out));
    }
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Lua, "2 + 3", &out));
    EXPECT_EQ(out, "5");
}

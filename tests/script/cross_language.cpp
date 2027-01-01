#ifdef TESSEL_HAS_PYTHON

#include "test_harness.hpp"
#include "script/script_fixture.hpp"

TESSEL_TEST("script.interop", LuaAndPythonEventBusInterop) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_both());

    tessel::Entity* lua_ent = f.world.create_entity("LuaSender");
    auto* ltc = lua_ent->add_component<tessel::TransformComponent>();
    auto* lsc = lua_ent->add_component<tessel::ScriptComponent>(&f.mgr);
    lsc->language = tessel::ScriptLanguage::Lua;
    lsc->inline_source = R"(
        function on_update(ent, dt)
            ent:get_component("TransformComponent"):translate(Vec3(1.0, 0.0, 0.0))
            tessel.events.emit("boost", 2.5, "from_lua")
        end
    )";

    tessel::Entity* py_ent = f.world.create_entity("PyReceiver");
    auto* ptc = py_ent->add_component<tessel::TransformComponent>();
    auto* psc = py_ent->add_component<tessel::ScriptComponent>(&f.mgr);
    psc->language = tessel::ScriptLanguage::Python;
    psc->inline_source = R"(
import tessel
def on_init(ent):
    def handle(num, text):
        tc = ent.get_component("TransformComponent")
        tc.translate(tessel.Vec3(0.0, num, 0.0))
        tessel.state.set_string("interop_msg", text)
    tessel.events.on("boost", handle)
)";

    f.world.init_all();
    f.world.update_all(1.0f / 60.0f);
    f.world.update_all(1.0f / 60.0f);

    EXPECT_NEAR(ltc->position.x, 2.0f, 1e-4f);
    EXPECT_NEAR(ptc->position.y, 5.0f, 1e-4f);
    EXPECT_EQ(f.state.get_string("interop_msg"), "from_lua");
}

TESSEL_TEST("script.interop", SharedNumericHandleIdDoesNotCollideAcrossBackends) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_both());

    tessel::test::TempFileGuard lua_file("tessel_col_test.lua");
    tessel::test::TempFileGuard py_file("tessel_col_test.py");
    lua_file.write(
        "function on_init(e) tessel.state.set_number('col_lua', tessel.state.get_number('col_lua', 0) + 1) end\n");
    py_file.write(
        "import tessel\ndef on_init(e):\n    tessel.state.set_number('col_py', tessel.state.get_number('col_py', 0) + 1)\n");

    tessel::Entity* e_lua = f.world.create_entity("ColLua");
    tessel::Entity* e_py = f.world.create_entity("ColPy");
    auto h_lua = f.mgr.create_from_file(lua_file.path(), e_lua->id(), tessel::ScriptLanguage::Lua);
    auto h_py = f.mgr.create_from_file(py_file.path(), e_py->id(), tessel::ScriptLanguage::Python);
    REQUIRE_TRUE(h_lua.valid() && h_py.valid());
    EXPECT_EQ(h_lua.id, h_py.id);

    EXPECT_TRUE(f.mgr.call_init(h_lua));
    EXPECT_TRUE(f.mgr.call_init(h_py));
    EXPECT_EQ(f.state.get_number("col_lua"), 1.0);
    EXPECT_EQ(f.state.get_number("col_py"), 1.0);

    // Destroying Python {1, Python} MUST NOT evict Lua {1, Lua} from watch table!
    f.mgr.destroy_instance(h_py);
    EXPECT_EQ(f.mgr.reload_all_files(), 1u);
    EXPECT_EQ(f.state.get_number("col_lua"), 2.0);
    EXPECT_EQ(f.state.get_number("col_py"), 1.0);

    f.mgr.destroy_instance(h_lua);
}

TESSEL_TEST("script.interop", RuntimeErrorIsolationBetweenLuaAndPython) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_both());

    tessel::Entity* bad_lua = f.world.create_entity("BadLua");
    auto* bl_sc = bad_lua->add_component<tessel::ScriptComponent>(&f.mgr);
    bl_sc->language = tessel::ScriptLanguage::Lua;
    bl_sc->inline_source = "function on_update(e, dt) error('boom_lua') end";
    bl_sc->on_init();

    tessel::Entity* ok_py = f.world.create_entity("OkPy");
    auto* op_sc = ok_py->add_component<tessel::ScriptComponent>(&f.mgr);
    op_sc->language = tessel::ScriptLanguage::Python;
    op_sc->inline_source =
        "import tessel\n"
        "def on_update(e, dt):\n"
        "    tessel.state.set_number('ok_py_ticks', tessel.state.get_number('ok_py_ticks', 0) + 1)\n";
    op_sc->on_init();

    f.world.update_all(1.0f / 60.0f);
    EXPECT_EQ(f.state.get_number("ok_py_ticks"), 1.0);
    EXPECT_FALSE(bl_sc->last_error_msg.empty());
}

TESSEL_TEST("script.interop", LuaAttachesPythonScriptOnSpawnedEntity) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_both());

    tessel::test::TempFileGuard py_file("tessel_attach_py.py");
    py_file.write(
        "import tessel\ndef on_init(e):\n    tessel.state.set_number('attached_py', tessel.state.get_number('attached_py', 0) + 1)\n");

    tessel::Entity* host = f.world.create_entity("LuaSpawner");
    auto h_attach = f.mgr.create_from_string(
        "function on_init(e)\n"
        "  local child = tessel.world.create_entity('FromLua')\n"
        "  child:attach_script('" + py_file.path() + "')\n"
        "end\n",
        "lua_attach_py", host->id(), tessel::ScriptLanguage::Lua);
    REQUIRE_TRUE(h_attach.valid() && f.mgr.call_init(h_attach));
    EXPECT_EQ(f.state.get_number("attached_py"), 1.0);
    f.mgr.destroy_instance(h_attach);
}

#endif // TESSEL_HAS_PYTHON

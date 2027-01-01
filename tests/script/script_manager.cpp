#include "test_harness.hpp"
#include "script/script_fixture.hpp"
#include "tessel/core/xml_loader.hpp"

#include <filesystem>

TESSEL_TEST("script.manager", DetectLanguageCaseInsensitiveAndFallback) {
    EXPECT_EQ(tessel::ScriptManager::detect_language("game.lua"), tessel::ScriptLanguage::Lua);
    EXPECT_EQ(tessel::ScriptManager::detect_language("GAME.LUA"), tessel::ScriptLanguage::Lua);
    EXPECT_EQ(tessel::ScriptManager::detect_language("enemy.py"), tessel::ScriptLanguage::Python);
    EXPECT_EQ(tessel::ScriptManager::detect_language("ENEMY.PY"), tessel::ScriptLanguage::Python);
    EXPECT_EQ(tessel::ScriptManager::detect_language("unknown.txt"), tessel::ScriptLanguage::Lua);
}

TESSEL_TEST("script.manager", ResolveScriptPathRelativeAndAbsolute) {
    tessel::test::TempFileGuard tmp("tessel_resolve_test.lua", "function on_init(e) end\n");
    tessel::ScriptManager mgr;

    EXPECT_EQ(mgr.resolve_script_path(""), "");
    EXPECT_EQ(mgr.resolve_script_path(tmp.path()), tmp.path());

    mgr.set_scripts_dir(std::filesystem::temp_directory_path().string());
    EXPECT_EQ(mgr.resolve_script_path("tessel_resolve_test.lua"), tmp.path());
    EXPECT_EQ(mgr.resolve_script_path("does_not_exist_12345.lua"), "does_not_exist_12345.lua");
}

TESSEL_TEST("script.manager", ScriptComponentXmlRoundtripPreservesEnumAndSkipsLastError) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    tessel::Entity* e = f.world.create_entity("ScriptedProp");
    auto* sc = e->add_component<tessel::ScriptComponent>(&f.mgr);
    sc->script_path = "lua/orbit_sentinel.lua";
    sc->language = tessel::ScriptLanguage::Python;
    sc->auto_reload = false;
    sc->last_error_msg = "transient error that must not serialize";

    const tessel::SceneData scene = tessel::xml_loader::serialize_world(f.world);
    REQUIRE_EQ(scene.entities.size(), 1u);
    REQUIRE_EQ(scene.entities[0].components.size(), 1u);
    const auto& cd = scene.entities[0].components[0];
    EXPECT_EQ(cd.get_string("Language"), "Python");
    EXPECT_FALSE(cd.get_bool("AutoReload", true));
    EXPECT_TRUE(cd.params.find("LastError") == cd.params.end());

    tessel::test::TempFileGuard tmp("tessel_script_comp.xml");
    REQUIRE_TRUE(tessel::xml_loader::save_scene_xml(tmp.path(), scene));

    tessel::World dst;
    tessel::xml_loader::deserialize_world(tessel::xml_loader::load_scene_xml(tmp.path()), dst, f.comp_ctx);
    tessel::Entity* loaded = dst.find_by_name("ScriptedProp");
    REQUIRE_NOT_NULL(loaded);
    auto* lsc = loaded->get_component<tessel::ScriptComponent>();
    REQUIRE_NOT_NULL(lsc);
    EXPECT_EQ(lsc->script_path, "lua/orbit_sentinel.lua");
    EXPECT_EQ(static_cast<tessel::i32>(lsc->language), static_cast<tessel::i32>(tessel::ScriptLanguage::Python));
    EXPECT_FALSE(lsc->auto_reload);
    EXPECT_TRUE(lsc->last_error_msg.empty());
}

TESSEL_TEST("script.manager", InvalidAndWrongLanguageHandlesRejectedCleanly) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_lua());

    EXPECT_FALSE(f.mgr.call_init(tessel::ScriptInstanceHandle{}));
    EXPECT_FALSE(f.mgr.call_update(tessel::ScriptInstanceHandle{999, tessel::ScriptLanguage::Lua}, 0.016f));
    EXPECT_FALSE(f.mgr.call_update(tessel::ScriptInstanceHandle{1, tessel::ScriptLanguage::Python}, 0.016f));
    EXPECT_FALSE(f.mgr.reload_instance(tessel::ScriptInstanceHandle{}));
}

#include "test_harness.hpp"
#include "tessel/core/xml_loader.hpp"

TESSEL_TEST("core.xml", SceneXmlRoundtrip) {
    tessel::test::TempFileGuard tmp("tessel_test_scene.xml");
    tessel::SceneData out;
    tessel::EntityData ed;
    ed.name = "TestEntity";
    ed.type_tag = "Prop";

    tessel::ComponentData tc;
    tc.type = "TransformComponent";
    tc.params["mPosition"] = tessel::Vec3{1.5f, 2.5f, -3.5f};
    tc.params["mScale"] = tessel::Vec3{2.0f, 3.0f, 4.0f};
    tc.params["mRotation"] = tessel::Vec3{15.0f, 45.0f, 0.0f};
    ed.components.push_back(tc);

    tessel::ComponentData custom;
    custom.type = "CustomComponent";
    custom.params["mMesh"] = std::string("Cube");
    custom.params["mMaterial"] = std::string("FloorGrid");
    custom.params["mSprite"] = std::string("Spark");
    custom.params["Offset"] = tessel::Vec3{7.0f, 8.0f, 9.0f};
    custom.params["Speed"] = 3.25f;
    custom.params["Count"] = 12;
    custom.params["Enabled"] = true;
    custom.params["Label"] = std::string("Hello");
    ed.components.push_back(custom);
    out.entities.push_back(ed);

    REQUIRE_TRUE(tessel::xml_loader::save_scene_xml(tmp.path(), out));
    const tessel::SceneData in = tessel::xml_loader::load_scene_xml(tmp.path());

    REQUIRE_EQ(in.entities.size(), 1u);
    REQUIRE_EQ(in.entities[0].components.size(), 2u);

    const auto& inc = in.entities[0].components[1];
    EXPECT_EQ(inc.get_string("mMesh"), "Cube");
    EXPECT_EQ(inc.get_string("mMaterial"), "FloorGrid");
    EXPECT_EQ(inc.get_string("mSprite"), "Spark");
    EXPECT_EQ(inc.get_vec3("Offset"), (tessel::Vec3{7.0f, 8.0f, 9.0f}));
    EXPECT_NEAR(inc.get_float("Speed"), 3.25f, 1e-4f);
    EXPECT_EQ(inc.get_int("Count"), 12);
    EXPECT_TRUE(inc.get_bool("Enabled"));
    EXPECT_EQ(inc.get_string("Label"), "Hello");
}

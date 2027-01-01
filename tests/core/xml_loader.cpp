#include "test_harness.hpp"
#include "tessel/core/ecs.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/core/xml_loader.hpp"
#include "tessel/engine/components.hpp"

#include <limits>
#include <string>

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

TESSEL_TEST("core.xml", ReflectedWorldXmlRoundtrip) {
    tessel::register_engine_components();
    tessel::ComponentContext ctx;
    tessel::World src;

    tessel::Entity* lamp = src.create_entity("HeroLamp", "Light");
    auto* tc = lamp->add_component<tessel::TransformComponent>();
    tc->position = tessel::Vec3{4.5f, 6.0f, -2.25f};
    tc->scale = tessel::Vec3{1.5f, 2.0f, 1.5f};
    tc->rotation = tessel::Vec3{10.0f, 35.0f, -5.0f};
    auto* pl = lamp->add_component<tessel::PointLightComponent>(nullptr);
    pl->color = tessel::Vec4{1.0f, 0.6f, 0.2f, 7.5f};
    pl->radius = 18.5f;
    pl->offset = tessel::Vec3{0.0f, 1.25f, 0.0f};
    auto* bc = lamp->add_component<tessel::BoxColliderComponent>();
    bc->tag = "LampBox";
    bc->local_aabb.min = tessel::Vec3{-1.0f, -2.0f, -1.0f};
    bc->local_aabb.max = tessel::Vec3{1.0f, 2.0f, 1.0f};

    tessel::test::TempFileGuard tmp("tessel_reflected_world.xml");
    REQUIRE_TRUE(tessel::xml_loader::save_scene_xml(tmp.path(), tessel::xml_loader::serialize_world(src)));

    tessel::World dst;
    tessel::xml_loader::deserialize_world(tessel::xml_loader::load_scene_xml(tmp.path()), dst, ctx);
    REQUIRE_EQ(dst.entities().size(), 1u);

    tessel::Entity* d_lamp = dst.find_by_name("HeroLamp");
    REQUIRE_NOT_NULL(d_lamp);
    EXPECT_EQ(d_lamp->tag(), "Light");

    auto* dtc = d_lamp->get_component<tessel::TransformComponent>();
    auto* dpl = d_lamp->get_component<tessel::PointLightComponent>();
    auto* dbc = d_lamp->get_component<tessel::BoxColliderComponent>();
    REQUIRE_NOT_NULL(dtc);
    REQUIRE_NOT_NULL(dpl);
    REQUIRE_NOT_NULL(dbc);
    EXPECT_EQ(dtc->position, tc->position);
    EXPECT_EQ(dtc->scale, tc->scale);
    EXPECT_EQ(dtc->rotation, tc->rotation);
    EXPECT_EQ(dpl->color, pl->color);
    EXPECT_NEAR(dpl->radius, pl->radius, 1e-4f);
    EXPECT_EQ(dpl->offset, pl->offset);
    EXPECT_EQ(dbc->tag, "LampBox");
    EXPECT_EQ(dbc->local_aabb.min, bc->local_aabb.min);
    EXPECT_EQ(dbc->local_aabb.max, bc->local_aabb.max);
}

TESSEL_TEST("core.xml", MissingMalformedAndEmptyXmlSafety) {
    EXPECT_TRUE(tessel::xml_loader::load_scene_xml(
        (std::filesystem::temp_directory_path() / "tessel_nonexistent_12345.xml").string()).entities.empty());

    tessel::test::TempFileGuard bad("tessel_malformed.xml", "<Object><Hash Name=\"Broken\"");
    EXPECT_TRUE(tessel::xml_loader::load_scene_xml(bad.path()).entities.empty());

    tessel::test::TempFileGuard empty("tessel_empty.xml", "");
    EXPECT_TRUE(tessel::xml_loader::load_scene_xml(empty.path()).entities.empty());

    tessel::SceneData empty_scene;
    EXPECT_FALSE(tessel::xml_loader::save_scene_xml("/nonexistent_dir_tessel/scene.xml", empty_scene));
}

TESSEL_TEST("core.xml", XmlInt32AndUInt32OverflowAndNegativeRejection) {
    tessel::test::TempFileGuard tmp("tessel_bounds.xml",
        "<Object><Hash Type=\"T\"/><Hash Name=\"Bounds\"/>"
        "<ObjectComponentVector Size=\"1\"><ScriptComponent>"
        "<ScriptType><String Type=\"CustomBounds\"/></ScriptType>"
        "<CustomBounds>"
        "<Int32 Huge=\"999999999999999\"/>"
        "<Int32 OkNeg=\"-42\"/>"
        "<UInt32 BadNeg=\"-10\"/>"
        "<UInt32 BadHuge=\"999999999999999\"/>"
        "<UInt32 OkMax=\"4294967295\"/>"
        "</CustomBounds></ScriptComponent></ObjectComponentVector></Object>");

    const auto scene = tessel::xml_loader::load_scene_xml(tmp.path());
    REQUIRE_EQ(scene.entities.size(), 1u);
    REQUIRE_EQ(scene.entities[0].components.size(), 1u);

    const auto& cd = scene.entities[0].components[0];
    EXPECT_TRUE(cd.params.find("Huge") == cd.params.end());
    EXPECT_EQ(cd.get_int("OkNeg"), -42);
    EXPECT_TRUE(cd.params.find("BadNeg") == cd.params.end());
    EXPECT_TRUE(cd.params.find("BadHuge") == cd.params.end());
    EXPECT_EQ(cd.get_uint("OkMax"), std::numeric_limits<tessel::u32>::max());
}

TESSEL_TEST("core.xml", ComponentDataNaNInfAndDoubleConversions) {
    tessel::ComponentData cd;
    cd.params["nan_d"] = std::numeric_limits<tessel::f64>::quiet_NaN();
    cd.params["inf_d"] = std::numeric_limits<tessel::f64>::infinity();
    cd.params["neg_f"] = -3.0f;
    cd.params["huge_d"] = 1e20;
    cd.params["ok_d"] = 12.7;

    EXPECT_EQ(cd.get_int("nan_d", -7), -7);
    EXPECT_EQ(cd.get_int("inf_d", -7), -7);
    EXPECT_EQ(cd.get_int("huge_d", -7), -7);
    EXPECT_EQ(cd.get_int("ok_d", -7), 12);
    EXPECT_EQ(cd.get_uint("neg_f", 99u), 99u);
    EXPECT_EQ(cd.get_uint("nan_d", 99u), 99u);
    EXPECT_EQ(cd.get_uint("huge_d", 99u), 99u);
    EXPECT_EQ(cd.get_uint("ok_d", 99u), 12u);
}

TESSEL_TEST("core.xml", TransformMixedLegacyAndReflectedKeysRoundtrip) {
    tessel::test::TempFileGuard tmp("tessel_mixed_tc.xml");
    tessel::SceneData mixed;
    tessel::EntityData med;
    med.name = "Mixed";
    tessel::ComponentData mtc;
    mtc.type = "TransformComponent";
    mtc.params["Position"] = tessel::Vec3{1.0f, 2.0f, 3.0f};
    mtc.params["mScale"] = tessel::Vec3{4.0f, 5.0f, 6.0f};
    med.components.push_back(mtc);
    mixed.entities.push_back(med);

    REQUIRE_TRUE(tessel::xml_loader::save_scene_xml(tmp.path(), mixed));
    const auto loaded = tessel::xml_loader::load_scene_xml(tmp.path());
    REQUIRE_EQ(loaded.entities.size(), 1u);
    EXPECT_EQ(loaded.entities[0].components[0].get_vec3("Position"), (tessel::Vec3{1.0f, 2.0f, 3.0f}));
    EXPECT_EQ(loaded.entities[0].components[0].get_vec3("Scale"), (tessel::Vec3{4.0f, 5.0f, 6.0f}));
}

TESSEL_TEST("core.xml", DeserializeUnknownComponentsAndDirtyParamsResilience) {
    tessel::register_engine_components();
    tessel::SceneData dirty;
    tessel::EntityData ded;
    ded.name = "Dirty<&>\"'Entity";
    tessel::ComponentData unk;
    unk.type = "DoesNotExistComponent";
    ded.components.push_back(unk);
    tessel::ComponentData bad_pl;
    bad_pl.type = "PointLightComponent";
    bad_pl.params["UnknownField"] = 123;
    bad_pl.params["Radius"] = std::string("not_a_float");
    ded.components.push_back(bad_pl);
    dirty.entities.push_back(ded);

    tessel::World dworld;
    tessel::ComponentContext ctx;
    tessel::xml_loader::deserialize_world(dirty, dworld, ctx);
    EXPECT_EQ(dworld.entities().size(), 1u);
    EXPECT_TRUE(dworld.find_by_name("Dirty<&>\"'Entity") != nullptr);
}

TESSEL_TEST("core.xml", HundredEntitySpecialCharStressRoundtrip) {
    tessel::register_engine_components();
    tessel::ComponentContext ctx;
    tessel::World src;
    for (int i = 0; i < 100; ++i) {
        tessel::Entity* e = src.create_entity("E_" + std::to_string(i), "Stress");
        auto* tc = e->add_component<tessel::TransformComponent>();
        tc->position = tessel::Vec3{static_cast<tessel::f32>(i), -static_cast<tessel::f32>(i) * 0.5f, 3.0f};
        auto* bc = e->add_component<tessel::BoxColliderComponent>();
        bc->tag = "Tag_<" + std::to_string(i) + ">&\"";
    }

    tessel::test::TempFileGuard tmp("tessel_stress_world.xml");
    REQUIRE_TRUE(tessel::xml_loader::save_scene_xml(tmp.path(), tessel::xml_loader::serialize_world(src)));
    tessel::World dst;
    tessel::xml_loader::deserialize_world(tessel::xml_loader::load_scene_xml(tmp.path()), dst, ctx);
    REQUIRE_EQ(dst.entities().size(), 100u);

    tessel::Entity* e99 = dst.find_by_name("E_99");
    REQUIRE_NOT_NULL(e99);
    EXPECT_EQ(e99->get_component<tessel::TransformComponent>()->position, (tessel::Vec3{99.0f, -49.5f, 3.0f}));
    EXPECT_EQ(e99->get_component<tessel::BoxColliderComponent>()->tag, "Tag_<99>&\"");
}

TESSEL_TEST("core.xml", EnumFieldXmlSerializationRoundtripAndInvalidNameSafety) {
    enum class AiState : tessel::i32 { Idle = 0, Alert = 1, Attack = 2 };
    struct AiComp : tessel::Component {
        std::string type_name() const override { return "AiXmlTestComp"; }
        AiState state = AiState::Idle;
    };

    auto& reg = tessel::TypeRegistry::instance();
    reg.register_enum("AiXmlState", {{"Idle", 0}, {"Alert", 1}, {"Attack", 2}});
    auto& t = reg.register_type<AiComp>("AiXmlTestComp");
    if (t.fields.empty()) {
        t.fields.push_back(tessel::TypeRegistry::make_enum_field("State", &AiComp::state, "AiXmlState"));
        t.factory = tessel::TypeRegistry::make_default_component_factory<AiComp>();
    }

    tessel::World src;
    tessel::Entity* e = src.create_entity("Guard");
    e->add_component<AiComp>()->state = AiState::Attack;

    const tessel::SceneData scene = tessel::xml_loader::serialize_world(src);
    REQUIRE_EQ(scene.entities.size(), 1u);
    EXPECT_EQ(scene.entities[0].components[0].get_string("State"), "Attack");

    tessel::test::TempFileGuard tmp("tessel_enum_roundtrip.xml");
    REQUIRE_TRUE(tessel::xml_loader::save_scene_xml(tmp.path(), scene));

    tessel::World dst;
    tessel::ComponentContext ctx;
    tessel::xml_loader::deserialize_world(tessel::xml_loader::load_scene_xml(tmp.path()), dst, ctx);
    REQUIRE_NOT_NULL(dst.find_by_name("Guard"));
    EXPECT_EQ(static_cast<tessel::i32>(dst.find_by_name("Guard")->get_component<AiComp>()->state), 2);

    // Invalid enum name leaves default intact
    tessel::SceneData invalid = scene;
    invalid.entities[0].components[0].params["State"] = std::string("NonExistentState");
    tessel::World dst_bad;
    tessel::xml_loader::deserialize_world(invalid, dst_bad, ctx);
    REQUIRE_NOT_NULL(dst_bad.find_by_name("Guard"));
    EXPECT_EQ(static_cast<tessel::i32>(dst_bad.find_by_name("Guard")->get_component<AiComp>()->state), 0);
}

#include "test_harness.hpp"
#include "tessel/core/ecs.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/engine/components.hpp"

TESSEL_TEST("engine.components", ComponentFactoriesAddInvokeAndRemove) {
    tessel::register_engine_components();
    auto& reg = tessel::TypeRegistry::instance();

    tessel::World world;
    tessel::ComponentContext ctx;
    ctx.set(&world);

    tessel::Entity* e = world.create_entity("FactoryTest", "Unit");
    const auto* tc_info = reg.find_type("TransformComponent");
    const auto* pl_info = reg.find_type("PointLightComponent");
    const auto* mr_info = reg.find_type("MeshRendererComponent");
    const auto* bc_info = reg.find_type("BoxColliderComponent");
    REQUIRE_TRUE(tc_info && tc_info->factory.is_valid());
    REQUIRE_TRUE(pl_info && pl_info->factory.is_valid());
    REQUIRE_TRUE(mr_info && mr_info->factory.is_valid());
    REQUIRE_TRUE(bc_info && bc_info->factory.is_valid());

    tessel::Component* tc = tc_info->factory.add_to_entity(*e, ctx);
    tessel::Component* pl = pl_info->factory.add_to_entity(*e, ctx);
    tessel::Component* mr = mr_info->factory.add_to_entity(*e, ctx);
    tessel::Component* bc = bc_info->factory.add_to_entity(*e, ctx);
    REQUIRE_TRUE(tc && pl && mr && bc);

    tessel::FieldValue delta[1]{tessel::Vec3{2.0f, 3.0f, 4.0f}};
    std::string err;
    auto res = tc_info->invoke_method(tc, "translate", delta, &err);
    REQUIRE_TRUE(res.has_value());
    EXPECT_EQ(e->get_component<tessel::TransformComponent>()->position, (tessel::Vec3{2.0f, 3.0f, 4.0f}));

    auto mat_res = tc_info->invoke_method(tc, "world_matrix", {}, &err);
    REQUIRE_TRUE(mat_res.has_value());
    const tessel::Mat4 wm = std::get<tessel::Mat4>(*mat_res);
    EXPECT_NEAR(wm[3][0], 2.0f, 1e-4f);
    EXPECT_NEAR(wm[3][2], 4.0f, 1e-4f);

    const auto* color_field = pl_info->find_field("Color");
    REQUIRE_NOT_NULL(color_field);
    EXPECT_EQ(color_field->attrs.hint, tessel::FieldHint::ColorHDR);
    const auto* radius_field = pl_info->find_field("Radius");
    REQUIRE_NOT_NULL(radius_field);
    EXPECT_TRUE(radius_field->attrs.has_range);

    const auto* lmin = bc_info->find_field("LocalMin");
    REQUIRE_NOT_NULL(lmin);
    lmin->setter(bc, tessel::Vec3{-2.0f, -1.0f, -2.0f});
    EXPECT_EQ(e->get_component<tessel::BoxColliderComponent>()->local_aabb.min, (tessel::Vec3{-2.0f, -1.0f, -2.0f}));

    EXPECT_TRUE(bc_info->factory.remove_from_entity(*e));
    EXPECT_EQ(bc_info->factory.get_from_entity(*e), nullptr);
}

TESSEL_TEST("engine.components", NullServiceFactoriesAndZeroScaleForwardFallback) {
    tessel::register_engine_components();
    auto& reg = tessel::TypeRegistry::instance();

    tessel::World world;
    tessel::ComponentContext empty_ctx;
    tessel::Entity* e = world.create_entity("NullSvc");
    auto* tc = static_cast<tessel::TransformComponent*>(
        reg.find_type("TransformComponent")->factory.add_to_entity(*e, empty_ctx));
    REQUIRE_NOT_NULL(tc);
    tc->scale = tessel::Vec3{0.0f};
    const tessel::Vec3 fwd = tc->forward();
    EXPECT_TRUE(tessel::test::is_finite_vec3(fwd));
    EXPECT_EQ(fwd, (tessel::Vec3{0.0f, 0.0f, -1.0f}));

    EXPECT_TRUE(reg.find_type("MeshRendererComponent")->factory.add_to_entity(*e, empty_ctx) != nullptr);
    EXPECT_TRUE(reg.find_type("PointLightComponent")->factory.add_to_entity(*e, empty_ctx) != nullptr);
    world.draw_all(1.0f / 60.0f);
}

TESSEL_TEST("engine.components", EntityReflectedPropertiesReadWriteAndReadOnlyId) {
    tessel::register_engine_components();
    const auto* info = tessel::TypeRegistry::instance().find_type("Entity");
    REQUIRE_NOT_NULL(info);

    tessel::World world;
    tessel::Entity* e = world.create_entity("Original", "TagA");
    const tessel::u32 orig_id = e->id();

    const auto* id_field = info->find_field("Id");
    const auto* name_field = info->find_field("Name");
    const auto* tag_field = info->find_field("Tag");
    const auto* active_field = info->find_field("Active");
    REQUIRE_NOT_NULL(id_field);
    REQUIRE_NOT_NULL(name_field);
    REQUIRE_NOT_NULL(tag_field);
    REQUIRE_NOT_NULL(active_field);

    EXPECT_TRUE(id_field->attrs.read_only);
    EXPECT_EQ(std::get<tessel::u32>(id_field->getter(e)), orig_id);
    id_field->setter(e, tessel::u32{9999u});
    EXPECT_EQ(e->id(), orig_id);

    name_field->setter(e, std::string("Renamed"));
    tag_field->setter(e, std::string("TagB"));
    active_field->setter(e, false);
    EXPECT_EQ(e->name(), "Renamed");
    EXPECT_EQ(e->tag(), "TagB");
    EXPECT_FALSE(e->active());
}

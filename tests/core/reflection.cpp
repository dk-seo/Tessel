#include "test_harness.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/engine/components.hpp"

TESSEL_TEST("core.reflection", BasicEngineComponentReflection) {
    tessel::register_engine_components();
    auto* info = tessel::TypeRegistry::instance().find_type("TransformComponent");
    REQUIRE_NOT_NULL(info);
    EXPECT_EQ(info->fields.size(), 3u);

    tessel::TransformComponent tc;
    tc.position = tessel::Vec3{1.0f, 2.0f, 3.0f};
    const auto val = info->fields[0].getter(&tc);
    EXPECT_EQ(std::get<tessel::Vec3>(val), tc.position);

    info->fields[0].setter(&tc, tessel::Vec3{9.0f, 8.0f, 7.0f});
    EXPECT_EQ(tc.position, (tessel::Vec3{9.0f, 8.0f, 7.0f}));

    EXPECT_TRUE(tessel::TypeRegistry::instance().find_type("MeshRendererComponent") != nullptr);
    EXPECT_TRUE(tessel::TypeRegistry::instance().find_type("BoxColliderComponent") != nullptr);
    EXPECT_TRUE(tessel::TypeRegistry::instance().find_type("PointLightComponent") != nullptr);
}

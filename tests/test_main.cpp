#include "tessel/core/reflection.hpp"
#include "tessel/engine/components.hpp"
#include "tessel/render/material.hpp"

#include <iostream>

namespace {
int g_failures = 0;
#define EXPECT_TRUE(cond) do { if (!(cond)) { std::cerr << "[FAIL] " << #cond << '\n'; ++g_failures; } } while (0)
}

int main() {
    tessel::register_engine_components();
    EXPECT_TRUE(tessel::TypeRegistry::instance().find_type("TransformComponent") != nullptr);
    EXPECT_TRUE(tessel::TypeRegistry::instance().find_type("MeshRendererComponent") != nullptr);
    EXPECT_TRUE(tessel::TypeRegistry::instance().find_type("BoxColliderComponent") != nullptr);
    EXPECT_TRUE(tessel::TypeRegistry::instance().find_type("PointLightComponent") != nullptr);

    tessel::MaterialLibrary lib;
    lib.add({"TestGold", {1.0f, 0.8f, 0.2f}, {1.0f, 0.9f, 0.5f}, 128.0f, "white"});
    EXPECT_TRUE(lib.get("testgold") != nullptr); // case-insensitive lookup
    if (g_failures == 0) std::cout << "All Lesson 12 tests passed!\n";
    return g_failures == 0 ? 0 : 1;
}

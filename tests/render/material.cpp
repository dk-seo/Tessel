#include "test_harness.hpp"
#include "tessel/render/material.hpp"

TESSEL_TEST("render.material", MaterialLibraryCaseInsensitiveLookupAndFallback) {
    tessel::MaterialLibrary lib;
    tessel::Material gold;
    gold.name = "TestGold";
    gold.albedo = tessel::Vec3{1.0f, 0.85f, 0.25f};
    gold.roughness = 64.0f;
    lib.add(gold);

    const tessel::Material* found = lib.get("testgold");
    REQUIRE_NOT_NULL(found);
    EXPECT_EQ(found->name, "TestGold");
    EXPECT_EQ(found->albedo, gold.albedo);
    EXPECT_NEAR(found->roughness, 64.0f, 1e-4f);

    EXPECT_EQ(lib.get("DoesNotExist"), nullptr);
    const tessel::Material& fallback = lib.get_or_default("DoesNotExist");
    EXPECT_EQ(fallback.name, "Default");
}

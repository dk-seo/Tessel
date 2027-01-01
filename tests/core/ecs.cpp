#include "test_harness.hpp"
#include "tessel/core/ecs.hpp"

#include <string>
#include <vector>

TESSEL_TEST("core.ecs", ComponentLifecycleAndRemoval) {
    static int shutdowns = 0;
    shutdowns = 0;

    struct MarkerComp : tessel::Component {
        int val = 0;
        explicit MarkerComp(int v) : val(v) {}
        std::string type_name() const override { return "MarkerComp"; }
        void on_shutdown() override { ++shutdowns; }
    };

    tessel::World world;
    auto* e = world.create_entity("Actor");
    EXPECT_FALSE(e->has_component<MarkerComp>());
    auto* c1 = e->add_component<MarkerComp>(10);
    EXPECT_TRUE(e->has_component<MarkerComp>());
    EXPECT_EQ(c1->val, 10);

    auto* c2 = e->add_component<MarkerComp>(20);
    EXPECT_EQ(shutdowns, 1);
    EXPECT_EQ(c2->val, 20);
    EXPECT_EQ(e->components().size(), 1u);

    EXPECT_TRUE(e->remove_component<MarkerComp>());
    EXPECT_EQ(shutdowns, 2);
    EXPECT_FALSE(e->has_component<MarkerComp>());
    EXPECT_FALSE(e->remove_component<MarkerComp>());
}

TESSEL_TEST("core.ecs", SpawnDuringUpdateAndReverseShutdown) {
    static std::vector<std::string> shutdown_order;
    shutdown_order.clear();

    struct Spawner : tessel::Component {
        tessel::World* world = nullptr;
        bool spawned = false;
        explicit Spawner(tessel::World* w) : world(w) {}
        std::string type_name() const override { return "Spawner"; }
        void on_update(tessel::f32) override {
            if (!spawned) {
                spawned = true;
                for (int i = 0; i < 20; ++i) {
                    world->create_entity("Child_" + std::to_string(i), "Child");
                }
            }
        }
        void on_shutdown() override { shutdown_order.push_back("Spawner"); }
    };
    struct CompB : tessel::Component {
        std::string type_name() const override { return "CompB"; }
        void on_shutdown() override { shutdown_order.push_back("CompB"); }
    };

    tessel::World world;
    auto* e = world.create_entity("Root");
    e->add_component<Spawner>(&world);
    e->add_component<CompB>();
    world.init_all();
    world.update_all(1.0f / 60.0f);
    EXPECT_EQ(world.entities().size(), 21u);

    world.clear();
    REQUIRE_TRUE(shutdown_order.size() >= 2u);
    EXPECT_EQ(shutdown_order[0], "CompB");
    EXPECT_EQ(shutdown_order[1], "Spawner");
}

TESSEL_TEST("core.ecs", QueriesAndPrefabs) {
    struct PosComp : tessel::Component {
        tessel::f32 x = 0.0f;
        explicit PosComp(tessel::f32 px) : x(px) {}
        std::string type_name() const override { return "PosComp"; }
    };
    struct VelComp : tessel::Component {
        tessel::f32 vx = 0.0f;
        explicit VelComp(tessel::f32 v) : vx(v) {}
        std::string type_name() const override { return "VelComp"; }
    };

    tessel::World world;
    tessel::PrefabRegistry prefabs;
    prefabs.register_prefab("Mover", [](tessel::Entity& e) {
        e.add_component<PosComp>(1.0f);
        e.add_component<VelComp>(2.0f);
    });
    EXPECT_TRUE(prefabs.has_prefab("Mover"));
    EXPECT_EQ(prefabs.instantiate(world, "Missing"), nullptr);

    auto* m1 = prefabs.instantiate(world, "Mover", "M1", "Dynamic");
    auto* m2 = prefabs.instantiate(world, "Mover", "M2", "Dynamic");
    REQUIRE_NOT_NULL(m1);
    REQUIRE_NOT_NULL(m2);
    m2->set_active(false);
    auto* static_e = world.create_entity("Static");
    static_e->add_component<PosComp>(5.0f);

    int visited = 0;
    world.each<PosComp, VelComp>([&](tessel::Entity&, PosComp& p, VelComp& v) {
        p.x += v.vx;
        ++visited;
    });
    EXPECT_EQ(visited, 1);
    EXPECT_NEAR(m1->get_component<PosComp>()->x, 3.0f, 1e-4f);
    EXPECT_NEAR(m2->get_component<PosComp>()->x, 1.0f, 1e-4f);
    EXPECT_NEAR(static_e->get_component<PosComp>()->x, 5.0f, 1e-4f);
}

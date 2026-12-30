#include "tessel/core/ecs.hpp"
#include "tessel/core/types.hpp"

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace {
int g_failures = 0;
int g_test_failures = 0;

#define EXPECT_TRUE(cond) \
    do { if (!(cond)) { std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << ": " << #cond << '\n'; ++g_failures; ++g_test_failures; } } while (0)
#define EXPECT_EQ(a, b) \
    do { if (!((a) == (b))) { std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << ": " << #a << " != " << #b << '\n'; ++g_failures; ++g_test_failures; } } while (0)

void run_test(const char* name, void (*fn)()) {
    g_test_failures = 0;
    fn();
    std::cout << (g_test_failures == 0 ? "[PASS] " : "[FAIL] ") << name << '\n';
}

void test_ecs_component_lifecycle_and_removal() {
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
    EXPECT_TRUE(!e->has_component<MarkerComp>());
    e->add_component<MarkerComp>(10);
    EXPECT_TRUE(e->has_component<MarkerComp>());
    auto* c2 = e->add_component<MarkerComp>(20);
    EXPECT_EQ(shutdowns, 1);
    EXPECT_EQ(c2->val, 20);
    EXPECT_EQ(e->components().size(), 1u);
    EXPECT_TRUE(e->remove_component<MarkerComp>());
    EXPECT_EQ(shutdowns, 2);
    EXPECT_TRUE(!e->has_component<MarkerComp>());
}

void test_ecs_spawn_during_update() {
    static std::vector<std::string> shutdown_order;
    shutdown_order.clear();
    struct Spawner : tessel::Component {
        tessel::World* world;
        bool spawned = false;
        explicit Spawner(tessel::World* w) : world(w) {}
        std::string type_name() const override { return "Spawner"; }
        void on_update(tessel::f32) override {
            if (!spawned) {
                spawned = true;
                for (int i = 0; i < 20; ++i) world->create_entity("Child_" + std::to_string(i), "Child");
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
    EXPECT_EQ(shutdown_order[0], "CompB");
    EXPECT_EQ(shutdown_order[1], "Spawner");
}

void test_ecs_queries_and_prefabs() {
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
    m2->set_active(false);
    int visited = 0;
    world.each<PosComp, VelComp>([&](tessel::Entity&, PosComp& p, VelComp& v) { p.x += v.vx; ++visited; });
    EXPECT_EQ(visited, 1);
    EXPECT_TRUE(std::abs(m1->get_component<PosComp>()->x - 3.0f) < 1e-4f);
}
} // namespace

int main() {
    run_test("ecs_component_lifecycle_and_removal", test_ecs_component_lifecycle_and_removal);
    run_test("ecs_spawn_during_update", test_ecs_spawn_during_update);
    run_test("ecs_queries_and_prefabs", test_ecs_queries_and_prefabs);
    if (g_failures == 0) { std::cout << "Lesson 04 tests passed!\n"; return 0; }
    return 1;
}

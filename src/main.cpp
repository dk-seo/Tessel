#include "tessel/core/ecs.hpp"
#include "tessel/core/types.hpp"

#include <iostream>

struct PosComp : tessel::Component {
    tessel::Vec3 value{0.0f};
    explicit PosComp(tessel::Vec3 p) : value(p) {}
    std::string type_name() const override { return "PosComp"; }
};

struct VelComp : tessel::Component {
    tessel::Vec3 value{0.0f};
    explicit VelComp(tessel::Vec3 v) : value(v) {}
    std::string type_name() const override { return "VelComp"; }
};

int main() {
    tessel::log_msg(tessel::LogLevel::Info, "Lesson 04: Components, ECS Queries, & Prefabs");
    tessel::World world;
    tessel::PrefabRegistry prefabs;
    prefabs.register_prefab("Drone", [](tessel::Entity& e) {
        e.add_component<PosComp>(tessel::Vec3{0.0f, 1.0f, 0.0f});
        e.add_component<VelComp>(tessel::Vec3{2.0f, 0.0f, 0.0f});
    });

    prefabs.instantiate(world, "Drone", "Drone_A", "Agent");
    prefabs.instantiate(world, "Drone", "Drone_B", "Agent");
    world.init_all();
    world.each<PosComp, VelComp>([](tessel::Entity& e, PosComp& p, VelComp& v) {
        p.value += v.value * 0.5f;
        std::cout << "  " << e.name() << " x=" << p.value.x << '\n';
    });
    world.clear();
    return 0;
}

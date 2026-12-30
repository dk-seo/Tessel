#include "tessel/core/audio.hpp"
#include "tessel/core/clock.hpp"
#include "tessel/core/collision.hpp"
#include "tessel/core/ecs.hpp"
#include "tessel/core/event_bus.hpp"
#include "tessel/core/handle.hpp"
#include "tessel/core/job_system.hpp"
#include "tessel/core/memory.hpp"
#include "tessel/core/profiler.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/core/state_machine.hpp"
#include "tessel/core/string_id.hpp"
#include "tessel/core/system_manager.hpp"
#include "tessel/core/xml_loader.hpp"
#include "tessel/engine/components.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/platform/mesh.hpp"
#include "tessel/render/camera.hpp"
#include "tessel/samples/arena_dodger.hpp"
#include "tessel/samples/brick_breaker.hpp"
#include "tessel/samples/ray_pick_shooter.hpp"

#include <GLFW/glfw3.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <limits>
#include <new>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

int g_failures = 0;
int g_test_failures = 0;

#define EXPECT_TRUE(cond) \
    do { \
        if (!(cond)) { \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << ": " << #cond << '\n'; \
            ++g_failures; \
            ++g_test_failures; \
        } \
    } while (0)

#define EXPECT_EQ(a, b) \
    do { \
        if (!((a) == (b))) { \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << ": " << #a << " != " << #b << '\n'; \
            ++g_failures; \
            ++g_test_failures; \
        } \
    } while (0)

void run_test(const char* name, void (*fn)()) {
    g_test_failures = 0;
    fn();
    std::cout << (g_test_failures == 0 ? "[PASS] " : "[FAIL] ") << name << '\n';
}

bool is_finite_mat4(const tessel::Mat4& m) {
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            if (!std::isfinite(m[c][r])) return false;
        }
    }
    return true;
}

bool is_finite_vec3(const tessel::Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

void test_handle_pool() {
    tessel::HandlePool<int> pool;
    auto h1 = pool.create(42);
    auto h2 = pool.create(99);
    EXPECT_TRUE(pool.is_valid(h1));
    EXPECT_TRUE(pool.is_valid(h2));
    EXPECT_EQ(*pool.get(h1), 42);
    EXPECT_EQ(*pool.get(h2), 99);
    EXPECT_EQ(pool.size(), 2u);

    EXPECT_TRUE(pool.destroy(h1));
    EXPECT_TRUE(!pool.is_valid(h1));
    EXPECT_EQ(pool.get(h1), nullptr);
    EXPECT_EQ(pool.size(), 1u);

    auto h3 = pool.create(777);
    EXPECT_EQ(h3.index, h1.index);
    EXPECT_TRUE(h3.generation != h1.generation);
    EXPECT_TRUE(!pool.is_valid(h1));
    EXPECT_EQ(*pool.get(h3), 777);
}

void test_event_bus() {
    struct TestEvt { int value = 0; };
    tessel::EventBus bus;
    int sum = 0;
    {
        auto s1 = bus.subscribe<TestEvt>([&](const TestEvt& e) { sum += e.value; });
        auto s2 = bus.subscribe<TestEvt>([&](const TestEvt& e) { sum += e.value * 2; });
        bus.publish(TestEvt{5});
        EXPECT_EQ(sum, 15);
    }
    bus.publish(TestEvt{10});
    EXPECT_EQ(sum, 15);
}

void test_event_bus_lifetime() {
    struct Evt { int x = 0; };
    tessel::EventBus::Subscription sub;
    int count = 0;
    {
        tessel::EventBus bus;
        sub = bus.subscribe<Evt>([&](const Evt&) { ++count; });
        bus.publish(Evt{1});
        EXPECT_EQ(count, 1);
        // Safe unsubscribe during publish
        tessel::EventBus::Subscription self_sub;
        self_sub = bus.subscribe<Evt>([&](const Evt&) {
            ++count;
            self_sub.reset();
        });
        bus.publish(Evt{2});
        bus.publish(Evt{3});
        EXPECT_EQ(count, 4); // +2 on Evt{2}, +1 on Evt{3}
    }
    // bus is destroyed before sub!
    sub.reset();
    EXPECT_TRUE(true);
}

void test_reflection() {
    tessel::register_engine_components();
    auto* info = tessel::TypeRegistry::instance().find_type("TransformComponent");
    EXPECT_TRUE(info != nullptr);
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

void test_job_system() {
    tessel::JobSystem jobs(4);
    std::atomic<int> total{0};
    jobs.parallel_for(10000, [&](std::size_t i) {
        total.fetch_add(static_cast<int>(i % 7), std::memory_order_relaxed);
    });
    int expected = 0;
    for (std::size_t i = 0; i < 10000; ++i) expected += static_cast<int>(i % 7);
    EXPECT_EQ(total.load(), expected);
}

void test_system_manager() {
    static std::vector<std::string> log;
    log.clear();

    struct SysA : tessel::ISystem {
        std::string name() const override { return "A"; }
        void init() override { log.push_back("init_A"); }
        void shutdown() override { log.push_back("shut_A"); }
    };
    struct SysB : tessel::ISystem {
        std::string name() const override { return "B"; }
        void init() override { log.push_back("init_B"); }
        void shutdown() override { log.push_back("shut_B"); }
    };
    struct SysC : tessel::ISystem {
        std::string name() const override { return "C"; }
        void init() override { log.push_back("init_C"); }
        void shutdown() override { log.push_back("shut_C"); }
    };

    tessel::SystemManager sm;
    sm.add_system<SysA>();
    sm.add_system<SysB>();
    sm.add_system<SysC>();
    sm.add_dependency<SysA, SysB>();
    sm.add_dependency<SysB, SysC>();
    EXPECT_TRUE(sm.init_all());
    sm.shutdown_all();

    EXPECT_EQ(log.size(), 6u);
    EXPECT_EQ(log[0], "init_C");
    EXPECT_EQ(log[1], "init_B");
    EXPECT_EQ(log[2], "init_A");
    EXPECT_EQ(log[3], "shut_A");
    EXPECT_EQ(log[4], "shut_B");
    EXPECT_EQ(log[5], "shut_C");

    tessel::SystemManager cyclic;
    cyclic.add_system<SysA>();
    cyclic.add_system<SysB>();
    cyclic.add_dependency<SysA, SysB>();
    cyclic.add_dependency<SysB, SysA>();
    EXPECT_TRUE(!cyclic.resolve_order());
}

void test_system_manager_duplicate() {
    static int init_count = 0;
    init_count = 0;
    struct DupSys : tessel::ISystem {
        std::string name() const override { return "Dup"; }
        void init() override { ++init_count; }
    };
    tessel::SystemManager sm;
    sm.add_system<DupSys>();
    sm.add_system<DupSys>();
    EXPECT_TRUE(sm.resolve_order());
    EXPECT_TRUE(sm.init_all());
    EXPECT_EQ(init_count, 1);
    sm.shutdown_all();
}

void test_clock_clamping() {
    tessel::Clock clock(1.0 / 60.0);
    clock.set_time_scale(-2.0);
    EXPECT_EQ(clock.time_scale(), 0.0);

    clock.set_time_scale(1.5);
    EXPECT_EQ(clock.time_scale(), 1.5);

    const tessel::f64 inf = std::numeric_limits<tessel::f64>::infinity();
    const tessel::f64 nan = std::numeric_limits<tessel::f64>::quiet_NaN();
    clock.set_time_scale(inf);
    EXPECT_EQ(clock.time_scale(), 1.5);
    clock.set_time_scale(-inf);
    EXPECT_EQ(clock.time_scale(), 1.5);
    clock.set_time_scale(nan);
    EXPECT_EQ(clock.time_scale(), 1.5);

    const tessel::Clock bad_inputs[] = {
        tessel::Clock(0.0, -1.0),
        tessel::Clock(-0.5, inf),
        tessel::Clock(nan, nan)
    };
    for (tessel::Clock c : bad_inputs) {
        EXPECT_TRUE(std::isfinite(c.fixed_dt()) && c.fixed_dt() > 0.0f);
        const tessel::f32 dt = c.tick();
        EXPECT_TRUE(std::isfinite(dt) && dt >= 0.0f);
        int steps = 0;
        while (c.consume_fixed_step() && steps < 1000) ++steps;
        EXPECT_TRUE(steps < 1000);
    }
}

void test_ecs_spawn_during_update() {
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
    EXPECT_TRUE(shutdown_order.size() >= 2u);
    EXPECT_EQ(shutdown_order[0], "CompB");
    EXPECT_EQ(shutdown_order[1], "Spawner");
}

void test_camera_degenerate_axes() {
    tessel::Camera cam;
    cam.set_perspective(45.0f, 16.0f / 9.0f, 0.5f, 100.0f);
    tessel::Input input;
    tessel::DebugCamera dbg;

    // Straight down (collinear with world up)
    cam.set_position(tessel::Vec3{0.0f, 10.0f, 0.0f});
    cam.set_target(tessel::Vec3{0.0f, 0.0f, 0.0f});
    cam.update_view();
    dbg.update(cam, input, 1.0f / 60.0f, false);
    EXPECT_TRUE(is_finite_mat4(cam.view()));
    EXPECT_TRUE(is_finite_vec3(cam.right()));
    EXPECT_TRUE(is_finite_vec3(cam.forward()));

    // Zero-length look vector (position == target)
    cam.set_position(tessel::Vec3{3.0f, 3.0f, 3.0f});
    cam.set_target(tessel::Vec3{3.0f, 3.0f, 3.0f});
    cam.update_view();
    dbg.update(cam, input, 1.0f / 60.0f, false);
    EXPECT_TRUE(is_finite_mat4(cam.view()));
    EXPECT_TRUE(is_finite_vec3(cam.right()));
    EXPECT_TRUE(is_finite_vec3(cam.forward()));
}

void test_collision() {
    tessel::AABB a{{-1, -1, -1}, {1, 1, 1}};
    tessel::AABB b{{0.5f, 0.5f, 0.5f}, {2, 2, 2}};
    tessel::AABB c{{3, 3, 3}, {4, 4, 4}};
    EXPECT_TRUE(a.intersects(b));
    EXPECT_TRUE(!a.intersects(c));

    tessel::Mat4 t1 = glm::mat4(1.0f);
    tessel::Mat4 t2 = glm::translate(glm::mat4(1.0f), tessel::Vec3{1.5f, 0.0f, 0.0f});
    t2 = glm::rotate(t2, glm::radians(45.0f), tessel::Vec3{0, 1, 0});
    tessel::Mat4 t3 = glm::translate(glm::mat4(1.0f), tessel::Vec3{5.0f, 0.0f, 0.0f});

    auto obb1 = tessel::OBB::from_aabb(a, t1);
    auto obb2 = tessel::OBB::from_aabb(a, t2);
    auto obb3 = tessel::OBB::from_aabb(a, t3);
    EXPECT_TRUE(obb1.intersects(obb2));
    EXPECT_TRUE(!obb1.intersects(obb3));

    tessel::Ray ray{{0, 0, 5}, {0, 0, -1}};
    EXPECT_TRUE(ray.intersect_aabb(a).has_value());
    EXPECT_TRUE(ray.intersect_obb(obb1).has_value());
    EXPECT_TRUE(!ray.intersect_obb(obb3).has_value());

    // Ray pointing away
    tessel::Ray away{{0, 0, 5}, {0, 0, 1}};
    EXPECT_TRUE(!away.intersect_aabb(a).has_value());
    EXPECT_TRUE(!away.intersect_obb(obb1).has_value());

    // Ray starting inside box
    tessel::Ray inside{{0, 0, 0}, {1, 0, 0}};
    auto ti = inside.intersect_aabb(a);
    EXPECT_TRUE(ti.has_value() && std::abs(*ti) < 1e-4f);

    // Ray from screen center hits target in front of camera
    tessel::Camera cam;
    cam.set_perspective(60.0f, 16.0f / 9.0f, 0.5f, 100.0f);
    cam.set_position({0, 0, 10});
    cam.set_target({0, 0, 0});
    cam.update_view();
    tessel::Ray center_ray = tessel::Ray::from_screen({640, 360}, {1280, 720}, cam.view(), cam.projection());
    EXPECT_TRUE(center_ray.intersect_obb(obb1).has_value());

    // Sphere vs Sphere and Sphere vs AABB
    tessel::Sphere s1{{0, 0, 0}, 1.0f};
    tessel::Sphere s2{{1.5f, 0, 0}, 1.0f};
    tessel::Sphere s3{{4.0f, 0, 0}, 0.5f};
    EXPECT_TRUE(s1.intersects(s2));
    EXPECT_TRUE(!s1.intersects(s3));
    EXPECT_TRUE(s1.intersects(a));
    EXPECT_TRUE(!s3.intersects(a));

    // Ray vs Sphere (hit, miss, pointing away, origin inside)
    auto rs_hit = tessel::Ray{{0, 0, 5}, {0, 0, -1}}.intersect_sphere(s1);
    EXPECT_TRUE(rs_hit.has_value() && std::abs(*rs_hit - 4.0f) < 1e-4f);
    auto rs_miss = tessel::Ray{{0, 2, 5}, {0, 0, -1}}.intersect_sphere(s1);
    EXPECT_TRUE(!rs_miss.has_value());
    auto rs_away = tessel::Ray{{0, 0, 5}, {0, 0, 1}}.intersect_sphere(s1);
    EXPECT_TRUE(!rs_away.has_value());
    auto rs_in = tessel::Ray{{0, 0, 0.25f}, {1, 0, 0}}.intersect_sphere(s1);
    EXPECT_TRUE(rs_in.has_value() && std::abs(*rs_in) < 1e-4f);

    // Rotated OBB SAT separation test:
    // Both cubes overlap on world AABBs, while SAT detects separation along a rotated axis.
    tessel::AABB unit{{-1, -1, -1}, {1, 1, 1}};
    tessel::Mat4 r_edge_a = glm::rotate(glm::mat4(1.0f), glm::radians(45.0f), tessel::Vec3{0, 0, 1});
    tessel::Mat4 r_edge_b = glm::translate(glm::mat4(1.0f), tessel::Vec3{2.4f, 1.50f, 0.0f});
    r_edge_b = glm::rotate(r_edge_b, glm::radians(45.0f), tessel::Vec3{0, 1, 0});
    EXPECT_TRUE(unit.transformed(r_edge_a).intersects(unit.transformed(r_edge_b)));
    EXPECT_TRUE(!tessel::OBB::from_aabb(unit, r_edge_a).intersects(
        tessel::OBB::from_aabb(unit, r_edge_b)));
}

void test_linear_allocator_alignment_and_rewind() {
    tessel::LinearAllocator arena(1024);
    EXPECT_EQ(arena.used(), 0u);
    EXPECT_EQ(arena.capacity(), 1024u);

    void* p1 = arena.allocate(1, 16);
    EXPECT_TRUE(p1 != nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(p1) % 16u, 0u);

    auto mark = arena.mark();
    void* p2 = arena.allocate(7, 32);
    void* p3 = arena.allocate(12, 64);
    EXPECT_TRUE(p2 != nullptr && p3 != nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(p2) % 32u, 0u);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(p3) % 64u, 0u);
    const std::size_t peak = arena.peak_used();
    EXPECT_TRUE(peak >= arena.used() && peak > 64u);

    arena.rewind(mark);
    EXPECT_EQ(arena.used(), mark.offset);
    EXPECT_EQ(arena.peak_used(), peak);

    struct Pair { int a; float b; };
    Pair* pair = arena.make<Pair>(42, 3.5f);
    EXPECT_TRUE(pair != nullptr);
    EXPECT_EQ(pair->a, 42);
    EXPECT_TRUE(std::abs(pair->b - 3.5f) < 1e-5f);

    float* arr = arena.allocate_array<float>(16);
    EXPECT_TRUE(arr != nullptr);
    arr[0] = 1.0f;
    arr[15] = 2.0f;
    EXPECT_EQ(arr[15], 2.0f);
}

void test_linear_allocator_oom_and_reset() {
    tessel::LinearAllocator arena(128);
    EXPECT_EQ(arena.allocate(0, 16), nullptr);
    EXPECT_EQ(arena.allocate(16, 12), nullptr); // non-power-of-two alignment
    EXPECT_EQ(arena.allocate(256, 16), nullptr); // larger than capacity
    // Reject overflowing element count before multiplying by sizeof(T)
    const std::size_t wrap_count = (std::size_t{1} << (sizeof(std::size_t) * 8 - 3)) + 1;
    EXPECT_EQ(arena.allocate_array<tessel::u64>(wrap_count), nullptr);


    void* ok = arena.allocate(64, 16);
    EXPECT_TRUE(ok != nullptr);
    EXPECT_EQ(arena.allocate(100, 16), nullptr);
    EXPECT_EQ(arena.remaining(), 64u);

    arena.reset();
    EXPECT_EQ(arena.used(), 0u);
    EXPECT_EQ(arena.remaining(), 128u);
    EXPECT_TRUE(arena.allocate(128, 64) != nullptr);
}

void test_pool_allocator_reuse_and_paging() {
    tessel::PoolAllocator pool(24, 4, 16);
    EXPECT_EQ(pool.block_size(), 32u);
    EXPECT_EQ(pool.page_count(), 0u);

    std::vector<void*> ptrs;
    for (int i = 0; i < 10; ++i) {
        void* p = pool.allocate();
        EXPECT_TRUE(p != nullptr);
        EXPECT_EQ(reinterpret_cast<std::uintptr_t>(p) % 16u, 0u);
        EXPECT_TRUE(pool.owns(p));
        ptrs.push_back(p);
    }
    EXPECT_EQ(pool.page_count(), 3u);
    EXPECT_EQ(pool.capacity_blocks(), 12u);
    EXPECT_EQ(pool.active_allocations(), 10u);
    EXPECT_EQ(pool.peak_allocations(), 10u);

    int stack_var = 0;
    EXPECT_TRUE(!pool.owns(&stack_var));
    pool.deallocate(&stack_var); // must be safely ignored
    EXPECT_EQ(pool.active_allocations(), 10u);

    // Misaligned interior pointer must be rejected
    auto* interior = static_cast<tessel::u8*>(ptrs[0]) + 1;
    EXPECT_TRUE(!pool.owns(interior));
    pool.deallocate(interior);
    EXPECT_EQ(pool.active_allocations(), 10u);

    // Reject unrepresentable alignments, overflowing block rounding, and overflowing page sizes
    const std::size_t max_pow2 = std::size_t{1} << (sizeof(std::size_t) * 8 - 1);
    bool threw_align = false;
    try { tessel::PoolAllocator bad(16, 4, max_pow2 + 1); } catch (const std::bad_alloc&) { threw_align = true; }
    EXPECT_TRUE(threw_align);

    bool threw_round = false;
    try { tessel::PoolAllocator bad(std::numeric_limits<std::size_t>::max(), 4, 16); } catch (const std::bad_alloc&) { threw_round = true; }
    EXPECT_TRUE(threw_round);

    bool threw_page = false;
    try { tessel::PoolAllocator bad(max_pow2 + 16, 2, 16); } catch (const std::bad_alloc&) { threw_page = true; }
    EXPECT_TRUE(threw_page);

    // Free and immediately reallocate: should reuse the freed slot in O(1)
    void* recycled = ptrs[3];
    pool.deallocate(recycled);
    EXPECT_EQ(pool.active_allocations(), 9u);
    void* reacquired = pool.allocate();
    EXPECT_EQ(reacquired, recycled);
    EXPECT_EQ(pool.active_allocations(), 10u);

    for (void* p : ptrs) {
        pool.deallocate(p);
    }
    EXPECT_EQ(pool.active_allocations(), 0u);
}

void test_object_pool_lifecycle_and_leaks() {
    static int alive = 0;
    static int dtors = 0;
    alive = 0;
    dtors = 0;

    struct Tracked {
        int id;
        explicit Tracked(int i) : id(i) { ++alive; }
        ~Tracked() { --alive; ++dtors; }
    };

    tessel::ObjectPool<Tracked> pool(4);
    std::vector<Tracked*> objs;
    for (int i = 0; i < 9; ++i) {
        objs.push_back(pool.create(i));
    }
    EXPECT_EQ(alive, 9);
    EXPECT_EQ(pool.page_count(), 3u);
    EXPECT_EQ(pool.active_count(), 9u);
    EXPECT_EQ(pool.peak_count(), 9u);
    EXPECT_EQ(objs[5]->id, 5);

    for (Tracked* o : objs) {
        pool.destroy(o);
    }
    EXPECT_EQ(alive, 0);
    EXPECT_EQ(dtors, 9);
    EXPECT_EQ(pool.active_count(), 0u);
}

void test_string_id_constexpr_and_interning() {
    using namespace tessel::literals;
    constexpr tessel::StringId kPlayer = "Player"_sid;
    constexpr tessel::StringId kPlayer2("Player");
    constexpr tessel::StringId kEnemy = "Enemy"_sid;
    constexpr tessel::StringId kEmpty = ""_sid;

    static_assert(kPlayer == kPlayer2, "StringId must match at compile time");
    static_assert(kPlayer != kEnemy, "Distinct strings must hash differently");
    static_assert(kEmpty.empty(), "Empty string must produce empty StringId");
    static_assert(tessel::fnv1a_64("Tessel") != 0u, "fnv1a_64 must be constexpr");

    std::unordered_map<tessel::StringId, int> scores;
    scores[kPlayer] = 100;
    scores[kEnemy] = 25;
    EXPECT_EQ(scores[tessel::StringId("Player")], 100);
    EXPECT_EQ(scores["Enemy"_sid], 25);

    auto id = tessel::intern_string("GravityArena");
    EXPECT_TRUE(tessel::StringInterner::instance().contains(id));
    EXPECT_EQ(tessel::StringInterner::instance().resolve(id), "GravityArena");
    EXPECT_EQ(id, "GravityArena"_sid);
}

void test_profiler_scopes() {
    auto& prof = tessel::Profiler::instance();
    prof.reset();
    {
        TESSEL_PROFILE_SCOPE("TestUnitPass");
        volatile int sink = 0;
        for (int i = 0; i < 1000; ++i) sink += i;
    }
    const auto entry = prof.find("TestUnitPass");
    EXPECT_TRUE(entry.has_value());
    if (entry) {
        EXPECT_EQ(entry->samples, 1u);
        EXPECT_TRUE(entry->last_ms >= 0.0);
    }
    prof.begin_frame();
    EXPECT_TRUE(prof.find("TestUnitPass").has_value());
    prof.reset();
    EXPECT_EQ(prof.entries().size(), 0u);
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
    auto* c1 = e->add_component<MarkerComp>(10);
    EXPECT_TRUE(e->has_component<MarkerComp>());
    EXPECT_EQ(c1->val, 10);

    // Replacing existing component shuts down the old one cleanly
    auto* c2 = e->add_component<MarkerComp>(20);
    EXPECT_EQ(shutdowns, 1);
    EXPECT_EQ(c2->val, 20);
    EXPECT_EQ(e->components().size(), 1u);

    EXPECT_TRUE(e->remove_component<MarkerComp>());
    EXPECT_EQ(shutdowns, 2);
    EXPECT_TRUE(!e->has_component<MarkerComp>());
    EXPECT_TRUE(!e->remove_component<MarkerComp>());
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
    auto* static_e = world.create_entity("Static");
    static_e->add_component<PosComp>(5.0f);

    int visited = 0;
    world.each<PosComp, VelComp>([&](tessel::Entity&, PosComp& p, VelComp& v) {
        p.x += v.vx;
        ++visited;
    });
    EXPECT_EQ(visited, 1);
    EXPECT_TRUE(std::abs(m1->get_component<PosComp>()->x - 3.0f) < 1e-4f);
    EXPECT_TRUE(std::abs(m2->get_component<PosComp>()->x - 1.0f) < 1e-4f);
    EXPECT_TRUE(std::abs(static_e->get_component<PosComp>()->x - 5.0f) < 1e-4f);
}

void test_state_stack_lifecycle_and_transparency() {
    static std::vector<std::string> log;
    log.clear();

    struct LoggedState : tessel::IGameState {
        std::string label;
        bool trans_update = false;
        bool trans_draw = false;
        LoggedState(std::string l, bool tu = false, bool td = false)
            : label(std::move(l)), trans_update(tu), trans_draw(td) {}
        std::string name() const override { return label; }
        void on_enter() override { log.push_back("enter:" + label); }
        void on_exit() override { log.push_back("exit:" + label); }
        void on_pause() override { log.push_back("pause:" + label); }
        void on_resume() override { log.push_back("resume:" + label); }
        void on_update(tessel::f32) override { log.push_back("update:" + label); }
        void on_draw(tessel::f32) override { log.push_back("draw:" + label); }
        bool transparent_update() const override { return trans_update; }
        bool transparent_draw() const override { return trans_draw; }
    };

    tessel::StateStack stack;
    stack.push<LoggedState>("Menu");
    stack.push<LoggedState>("Overlay", false, true);
    stack.apply_pending();

    EXPECT_EQ(stack.size(), 2u);
    EXPECT_EQ(log[0], "enter:Menu");
    EXPECT_EQ(log[1], "pause:Menu");
    EXPECT_EQ(log[2], "enter:Overlay");

    log.clear();
    stack.update(1.0f / 60.0f);
    stack.draw(1.0f / 60.0f);
    // Overlay blocks update, but transparent_draw draws Menu then Overlay
    EXPECT_EQ(log.size(), 3u);
    EXPECT_EQ(log[0], "update:Overlay");
    EXPECT_EQ(log[1], "draw:Menu");
    EXPECT_EQ(log[2], "draw:Overlay");

    // Replace must exit Overlay and enter Game WITHOUT resuming Menu
    log.clear();
    stack.replace<LoggedState>("Game");
    stack.apply_pending();
    EXPECT_EQ(log.size(), 2u);
    EXPECT_EQ(log[0], "exit:Overlay");
    EXPECT_EQ(log[1], "enter:Game");

    // Pop Game resumes Menu
    log.clear();
    stack.pop();
    stack.apply_pending();
    EXPECT_EQ(log.size(), 2u);
    EXPECT_EQ(log[0], "exit:Game");
    EXPECT_EQ(log[1], "resume:Menu");
}

void test_state_stack_deferred_self_transition() {
    struct SelfPopState : tessel::IGameState {
        tessel::StateStack* stack;
        int ticks = 0;
        explicit SelfPopState(tessel::StateStack* s) : stack(s) {}
        std::string name() const override { return "SelfPop"; }
        void on_update(tessel::f32) override {
            ++ticks;
            stack->pop();
        }
    };
    struct BootState : tessel::IGameState {
        tessel::StateStack* stack;
        bool replaced = false;
        explicit BootState(tessel::StateStack* s) : stack(s) {}
        std::string name() const override { return "Boot"; }
        void on_update(tessel::f32) override {
            if (!replaced) {
                replaced = true;
                stack->replace<SelfPopState>(stack);
            }
        }
    };

    tessel::StateStack stack;
    stack.push<BootState>(&stack);
    stack.update(1.0f / 60.0f);
    EXPECT_EQ(stack.size(), 1u);
    EXPECT_EQ(stack.top()->name(), "SelfPop");

    stack.update(1.0f / 60.0f);
    EXPECT_TRUE(stack.empty());
}

void test_mesh_winding_and_bounds() {
    auto check_mesh = [](const char* label, const tessel::MeshCpuData& m, bool check_winding) {
        EXPECT_TRUE(!m.vertices.empty());
        EXPECT_TRUE(!m.indices.empty());
        EXPECT_EQ(m.indices.size() % 3u, 0u);
        EXPECT_TRUE(m.local_aabb.max.x > m.local_aabb.min.x);
        EXPECT_TRUE(m.local_aabb.max.y > m.local_aabb.min.y);

        int wrong_winding = 0;
        int bad_normals = 0;
        for (std::size_t i = 0; i < m.indices.size(); i += 3) {
            const auto& v0 = m.vertices[m.indices[i + 0]];
            const auto& v1 = m.vertices[m.indices[i + 1]];
            const auto& v2 = m.vertices[m.indices[i + 2]];
            const tessel::Vec3 face_n = glm::cross(v1.position - v0.position, v2.position - v0.position);
            if (glm::length(face_n) < 1e-7f) continue; // degenerate polar triangle
            const tessel::Vec3 avg_n = v0.normal + v1.normal + v2.normal;
            if (check_winding && glm::dot(face_n, avg_n) <= 0.0f) {
                ++wrong_winding;
            }
        }
        for (const auto& v : m.vertices) {
            const tessel::f32 len = glm::length(v.normal);
            if (!std::isfinite(len) || std::abs(len - 1.0f) > 0.05f) {
                ++bad_normals;
            }
        }
        if (wrong_winding > 0) {
            std::cerr << "  [" << label << "] wrong_winding triangles: " << wrong_winding << '\n';
        }
        if (bad_normals > 0) {
            std::cerr << "  [" << label << "] bad_normals vertices: " << bad_normals << '\n';
        }
        EXPECT_EQ(wrong_winding, 0);
        EXPECT_EQ(bad_normals, 0);
    };

    check_mesh("quad", tessel::Mesh::build_quad_cpu(), true);
    check_mesh("cube", tessel::Mesh::build_cube_cpu(), true);
    check_mesh("sphere", tessel::Mesh::build_sphere_cpu(12, 16), true);
    check_mesh("cylinder", tessel::Mesh::build_cylinder_cpu(16), true);
    check_mesh("torus", tessel::Mesh::build_torus_cpu(0.5f, 0.14f, 20, 12), true);

    // Zero-segment safety check
    check_mesh("sphere(0,0)", tessel::Mesh::build_sphere_cpu(0, 0), true);
    check_mesh("cylinder(0)", tessel::Mesh::build_cylinder_cpu(0), true);
    check_mesh("torus(0,0)", tessel::Mesh::build_torus_cpu(0.5f, 0.14f, 0, 0), true);
}

void test_xml_roundtrip() {
    const std::string tmp_path = (std::filesystem::temp_directory_path() / "tessel_test_scene.xml").string();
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

    EXPECT_TRUE(tessel::xml_loader::save_scene_xml(tmp_path, out));
    const tessel::SceneData in = tessel::xml_loader::load_scene_xml(tmp_path);
    std::remove(tmp_path.c_str());

    EXPECT_EQ(in.entities.size(), 1u);
    if (in.entities.size() == 1u) {
        EXPECT_EQ(in.entities[0].components.size(), 2u);
    }
    if (in.entities.size() == 1u && in.entities[0].components.size() == 2u) {
        const auto& inc = in.entities[0].components[1];
        EXPECT_EQ(inc.get_string("mMesh"), "Cube");
        EXPECT_EQ(inc.get_string("mMaterial"), "FloorGrid");
        EXPECT_EQ(inc.get_string("mSprite"), "Spark");
        EXPECT_EQ(inc.get_vec3("Offset"), (tessel::Vec3{7.0f, 8.0f, 9.0f}));
        EXPECT_TRUE(std::abs(inc.get_float("Speed") - 3.25f) < 1e-4f);
        EXPECT_EQ(inc.get_int("Count"), 12);
        EXPECT_TRUE(inc.get_bool("Enabled"));
        EXPECT_EQ(inc.get_string("Label"), "Hello");
    }
}

void test_brick_breaker_2hp_separation() {
    tessel::World world;
    tessel::Input input;
    tessel::EventBus events;
    tessel::SampleContext ctx;
    ctx.world = &world;
    ctx.input = &input;
    ctx.events = &events;

    tessel::BrickBreakerSample breakout;
    breakout.on_enter(ctx);
    EXPECT_EQ(breakout.bricks_remaining(), 32u);

    // Launch ball
    input.handle_key(GLFW_KEY_SPACE, GLFW_PRESS);
    breakout.on_update(1.0f / 60.0f);
    input.clear_triggers();

    // Place ball just above a 2-HP row-0 brick (open lane toward top wall)
    tessel::Entity* brick = world.find_by_name("Brick_0_0");
    tessel::Entity* ball = world.find_by_name("EnergyBall");
    EXPECT_TRUE(brick != nullptr && ball != nullptr);
    const auto* btc_brick = brick->get_component<tessel::TransformComponent>();
    auto* btc_ball = ball->get_component<tessel::TransformComponent>();
    btc_ball->position = btc_brick->position + tessel::Vec3{0.0f, 0.0f, -0.50f}; // overlapping top face

    // Tick 3 frames — the 2-HP brick MUST survive the single collision and turn BrickAmber!
    for (int i = 0; i < 3; ++i) {
        breakout.on_update(1.0f / 60.0f);
        world.update_all(1.0f / 60.0f);
    }

    EXPECT_EQ(breakout.bricks_remaining(), 32u);
    auto* after = world.find_by_name("Brick_0_0");
    EXPECT_TRUE(after != nullptr);
    if (after) {
        EXPECT_EQ(after->get_component<tessel::MeshRendererComponent>()->material_name, "BrickAmber");
        // Verify ball was separated cleanly outside the brick (not trapped inside)
        EXPECT_TRUE(std::abs(btc_ball->position.z - btc_brick->position.z) > 0.77f);
    }

    breakout.on_exit();
}

void test_input_edge_consumption() {
    tessel::Input input;
    input.handle_key(GLFW_KEY_SPACE, GLFW_PRESS);
    // begin_frame() must NOT drop edge triggers on 0-step frames (>60 FPS)
    input.begin_frame();
    EXPECT_TRUE(input.is_key_triggered(GLFW_KEY_SPACE));
    EXPECT_TRUE(input.consume_key_trigger(GLFW_KEY_SPACE));
    EXPECT_TRUE(!input.is_key_triggered(GLFW_KEY_SPACE));

    input.handle_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS);
    input.begin_frame();
    EXPECT_TRUE(input.is_mouse_triggered(GLFW_MOUSE_BUTTON_LEFT));
    input.clear_triggers();
    EXPECT_TRUE(!input.is_mouse_triggered(GLFW_MOUSE_BUTTON_LEFT));
    EXPECT_TRUE(input.is_mouse_down(GLFW_MOUSE_BUTTON_LEFT));

    // Scope-safe destruction
    {
        tessel::Input temp;
        temp.detach();
    }
    EXPECT_TRUE(true);
}

void test_ray_pick_shooter_aim_and_hit() {
    tessel::World world;
    tessel::Camera camera;
    tessel::Input input;
    tessel::EventBus events;

    const tessel::Vec2 vp{1280.0f, 720.0f};
    camera.set_perspective(45.0f, vp.x / vp.y, 0.5f, 1000.0f);

    tessel::SampleContext ctx;
    ctx.world = &world;
    ctx.camera = &camera;
    ctx.input = &input;
    ctx.events = &events;
    ctx.viewport_size = vp;

    tessel::RayPickShooterSample gallery;
    gallery.on_enter(ctx);

    // Advance several ticks so Target_0 animates away from its spawn position
    for (int i = 0; i < 15; ++i) {
        gallery.on_update(1.0f / 60.0f);
    }

    tessel::Entity* t0 = world.find_by_name("Target_0");
    EXPECT_TRUE(t0 != nullptr);
    const tessel::Vec3 target_pos = t0->get_component<tessel::TransformComponent>()->position;

    // Project target world position into screen pixel coordinates
    tessel::Vec4 clip = camera.projection() * camera.view() * tessel::Vec4(target_pos, 1.0f);
    clip /= clip.w;
    const tessel::f64 sx = (clip.x * 0.5 + 0.5) * vp.x;
    const tessel::f64 sy = (1.0 - (clip.y * 0.5 + 0.5)) * vp.y;

    input.handle_cursor_pos(sx, sy);
    input.handle_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS);
    gallery.on_update(1.0f / 60.0f);
    input.clear_triggers();

    EXPECT_EQ(gallery.shots(), 1);
    EXPECT_EQ(gallery.hits(), 1);
    EXPECT_TRUE(gallery.score() > 0);
    EXPECT_EQ(gallery.active_flashes(), 1u);

    // Flash light expires after 0.25s
    for (int i = 0; i < 20; ++i) {
        gallery.on_update(1.0f / 60.0f);
    }
    EXPECT_EQ(gallery.active_flashes(), 0u);

    gallery.on_exit();
}

void test_arena_dodger_gameplay() {
    tessel::World world;
    tessel::Input input;
    tessel::EventBus events;
    int score_events = 0;
    auto sub = events.subscribe<tessel::SampleScoreEvent>([&](const tessel::SampleScoreEvent& e) {
        if (e.sample_id == "arena") ++score_events;
    });

    tessel::SampleContext ctx;
    ctx.world = &world;
    ctx.input = &input;
    ctx.events = &events;

    tessel::ArenaDodgerSample arena;
    arena.on_enter(ctx);

    tessel::Entity* player = world.find_by_name("PlayerCore");
    tessel::Entity* orb = world.find_by_name("EnergyOrb");
    EXPECT_TRUE(player != nullptr && orb != nullptr);

    // Gravity pulls player toward center (0, 0)
    const tessel::f32 start_dist = glm::length(tessel::Vec2{
        player->get_component<tessel::TransformComponent>()->position.x,
        player->get_component<tessel::TransformComponent>()->position.z
    });
    arena.on_update(1.0f / 60.0f);
    const tessel::f32 after_dist = glm::length(tessel::Vec2{
        player->get_component<tessel::TransformComponent>()->position.x,
        player->get_component<tessel::TransformComponent>()->position.z
    });
    EXPECT_TRUE(after_dist < start_dist);

    // Collecting orb increments score & publishes SampleScoreEvent
    player->get_component<tessel::TransformComponent>()->position =
        orb->get_component<tessel::TransformComponent>()->position;
    arena.on_update(1.0f / 60.0f);
    EXPECT_TRUE(arena.score() >= 100);
    EXPECT_EQ(score_events, 1);

    // Getting pulled into vortex core damages player once with invulnerability
    player->get_component<tessel::TransformComponent>()->position = tessel::Vec3{0.0f, 0.9f, 0.5f};
    arena.on_update(1.0f / 60.0f);
    EXPECT_EQ(arena.lives(), 2);

    arena.on_exit();
}

void test_audio_headless_safety() {
    tessel::AudioSystem audio;
    audio.set_volume(tessel::AudioChannel::BGM, 0.3f);
    EXPECT_TRUE(std::abs(audio.get_volume(tessel::AudioChannel::BGM) - 0.3f) < 1e-4f);
    EXPECT_TRUE(!audio.is_playing(tessel::AudioChannel::BGM));
}

void test_sample_games_headless() {
    tessel::EventBus events;
    tessel::World world;
    tessel::SampleContext ctx;
    ctx.world = &world;
    ctx.events = &events;

    // 1. Gravity Arena
    {
        world.clear();
        tessel::ArenaDodgerSample arena;
        arena.on_enter(ctx);
        EXPECT_TRUE(world.entities().size() >= 18u);
        EXPECT_EQ(arena.lives(), 3);
        EXPECT_TRUE(!arena.game_over());
        for (int i = 0; i < 60; ++i) {
            arena.on_update(1.0f / 60.0f);
            world.update_all(1.0f / 60.0f);
        }
        arena.on_exit();
    }

    // 2. 3D Deferred Breakout
    {
        world.clear();
        tessel::BrickBreakerSample breakout;
        breakout.on_enter(ctx);
        EXPECT_EQ(breakout.bricks_remaining(), 32u);
        EXPECT_EQ(breakout.balls_left(), 3);
        for (int i = 0; i < 60; ++i) {
            breakout.on_update(1.0f / 60.0f);
            world.update_all(1.0f / 60.0f);
        }
        breakout.on_exit();
    }

    // 3. 3D Raycast Gallery
    {
        world.clear();
        tessel::RayPickShooterSample gallery;
        gallery.on_enter(ctx);
        EXPECT_EQ(world.find_by_tag("Target").size(), 6u);
        EXPECT_TRUE(!gallery.round_over());
        for (int i = 0; i < 60; ++i) {
            gallery.on_update(1.0f / 60.0f);
            world.update_all(1.0f / 60.0f);
        }
        gallery.on_exit();
    }

    world.clear();
}

} // namespace

int main() {
    run_test("linear_allocator_alignment_and_rewind", test_linear_allocator_alignment_and_rewind);
    run_test("linear_allocator_oom_and_reset", test_linear_allocator_oom_and_reset);
    run_test("pool_allocator_reuse_and_paging", test_pool_allocator_reuse_and_paging);
    run_test("object_pool_lifecycle_and_leaks", test_object_pool_lifecycle_and_leaks);
    run_test("string_id_constexpr_and_interning", test_string_id_constexpr_and_interning);
    run_test("handle_pool", test_handle_pool);
    run_test("event_bus", test_event_bus);
    run_test("event_bus_lifetime", test_event_bus_lifetime);
    run_test("reflection", test_reflection);
    run_test("job_system", test_job_system);
    run_test("profiler_scopes", test_profiler_scopes);
    run_test("system_manager", test_system_manager);
    run_test("system_manager_duplicate", test_system_manager_duplicate);
    run_test("clock_clamping", test_clock_clamping);
    run_test("ecs_component_lifecycle_and_removal", test_ecs_component_lifecycle_and_removal);
    run_test("ecs_spawn_during_update", test_ecs_spawn_during_update);
    run_test("ecs_queries_and_prefabs", test_ecs_queries_and_prefabs);
    run_test("state_stack_lifecycle_and_transparency", test_state_stack_lifecycle_and_transparency);
    run_test("state_stack_deferred_self_transition", test_state_stack_deferred_self_transition);
    run_test("camera_degenerate_axes", test_camera_degenerate_axes);
    run_test("collision", test_collision);
    run_test("mesh_winding_and_bounds", test_mesh_winding_and_bounds);
    run_test("xml_roundtrip", test_xml_roundtrip);
    run_test("brick_breaker_2hp_separation", test_brick_breaker_2hp_separation);
    run_test("input_edge_consumption", test_input_edge_consumption);
    run_test("ray_pick_shooter_aim_and_hit", test_ray_pick_shooter_aim_and_hit);
    run_test("arena_dodger_gameplay", test_arena_dodger_gameplay);
    run_test("audio_headless_safety", test_audio_headless_safety);
    run_test("sample_games_headless", test_sample_games_headless);

    if (g_failures == 0) {
        std::cout << "All Tessel standalone tests passed!\n";
        return 0;
    }
    std::cerr << g_failures << " test assertion(s) failed.\n";
    return 1;
}

#include "tessel/core/audio.hpp"
#include "tessel/core/collision.hpp"
#include "tessel/core/types.hpp"

#include <cmath>
#include <iostream>

namespace {
int g_failures = 0;
int g_test_failures = 0;

#define EXPECT_TRUE(cond) \
    do { if (!(cond)) { std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << ": " << #cond << '\n'; ++g_failures; ++g_test_failures; } } while (0)

void run_test(const char* name, void (*fn)()) {
    g_test_failures = 0;
    fn();
    std::cout << (g_test_failures == 0 ? "[PASS] " : "[FAIL] ") << name << '\n';
}

void test_collision() {
    tessel::AABB a{{-1, -1, -1}, {1, 1, 1}};
    tessel::AABB b{{0.5f, 0.5f, 0.5f}, {2, 2, 2}};
    tessel::AABB c{{3, 3, 3}, {4, 4, 4}};
    EXPECT_TRUE(a.intersects(b));
    EXPECT_TRUE(!a.intersects(c));

    tessel::Mat4 t2 = glm::rotate(glm::translate(glm::mat4(1.0f), tessel::Vec3{1.5f, 0.0f, 0.0f}),
                                  glm::radians(45.0f), tessel::Vec3{0, 1, 0});
    auto obb1 = tessel::OBB::from_aabb(a, glm::mat4(1.0f));
    auto obb2 = tessel::OBB::from_aabb(a, t2);
    EXPECT_TRUE(obb1.intersects(obb2));

    tessel::Sphere s1{{0, 0, 0}, 1.0f};
    tessel::Sphere s2{{1.5f, 0, 0}, 1.0f};
    tessel::Sphere s3{{4.0f, 0, 0}, 0.5f};
    EXPECT_TRUE(s1.intersects(s2));
    EXPECT_TRUE(!s1.intersects(s3));
    EXPECT_TRUE(s1.intersects(a));
    EXPECT_TRUE(!s3.intersects(a));

    auto rs_hit = tessel::Ray{{0, 0, 5}, {0, 0, -1}}.intersect_sphere(s1);
    EXPECT_TRUE(rs_hit.has_value() && std::abs(*rs_hit - 4.0f) < 1e-4f);
    auto rs_miss = tessel::Ray{{0, 2, 5}, {0, 0, -1}}.intersect_sphere(s1);
    EXPECT_TRUE(!rs_miss.has_value());
    auto rs_away = tessel::Ray{{0, 0, 5}, {0, 0, 1}}.intersect_sphere(s1);
    EXPECT_TRUE(!rs_away.has_value());
    auto rs_in = tessel::Ray{{0, 0, 0.25f}, {1, 0, 0}}.intersect_sphere(s1);
    EXPECT_TRUE(rs_in.has_value() && std::abs(*rs_in) < 1e-4f);

    tessel::Mat4 r_edge_a = glm::rotate(glm::mat4(1.0f), glm::radians(45.0f), tessel::Vec3{0, 0, 1});
    tessel::Mat4 r_edge_b = glm::rotate(glm::translate(glm::mat4(1.0f), tessel::Vec3{2.4f, 1.50f, 0.0f}),
                                        glm::radians(45.0f), tessel::Vec3{0, 1, 0});
    EXPECT_TRUE(a.transformed(r_edge_a).intersects(a.transformed(r_edge_b)));
    EXPECT_TRUE(!tessel::OBB::from_aabb(a, r_edge_a).intersects(tessel::OBB::from_aabb(a, r_edge_b)));
}

void test_audio_headless_safety() {
    tessel::AudioSystem audio;
    audio.set_volume(tessel::AudioChannel::BGM, 0.3f);
    EXPECT_TRUE(std::abs(audio.get_volume(tessel::AudioChannel::BGM) - 0.3f) < 1e-4f);
    EXPECT_TRUE(!audio.is_playing(tessel::AudioChannel::BGM));
}
} // namespace

int main() {
    run_test("collision", test_collision);
    run_test("audio_headless_safety", test_audio_headless_safety);
    if (g_failures == 0) { std::cout << "Lesson 06 tests passed!\n"; return 0; }
    return 1;
}

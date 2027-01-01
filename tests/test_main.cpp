#include "tessel/core/reflection.hpp"
#include "tessel/core/state_machine.hpp"
#include "tessel/core/types.hpp"
#include "tessel/core/xml_loader.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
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

void test_reflection() {
    struct Dummy { tessel::Vec3 pos{0.0f}; };
    auto& reg = tessel::TypeRegistry::instance().register_type("Dummy");
    reg.fields.push_back(tessel::TypeRegistry::make_field("pos", &Dummy::pos));
    auto* info = tessel::TypeRegistry::instance().find_type("Dummy");
    EXPECT_TRUE(info != nullptr);
    Dummy d;
    info->fields[0].setter(&d, tessel::Vec3{3.0f, 4.0f, 5.0f});
    EXPECT_EQ(std::get<tessel::Vec3>(info->fields[0].getter(&d)), (tessel::Vec3{3.0f, 4.0f, 5.0f}));
}

void test_xml_roundtrip() {
    const std::string tmp_path = (std::filesystem::temp_directory_path() / "tessel_lesson05.xml").string();
    tessel::SceneData out;
    tessel::EntityData ed;
    ed.name = "TestEntity";
    tessel::ComponentData custom;
    custom.type = "Custom";
    custom.params["mMesh"] = std::string("Cube");
    custom.params["Speed"] = 3.25f;
    ed.components.push_back(custom);
    out.entities.push_back(ed);
    EXPECT_TRUE(tessel::xml_loader::save_scene_xml(tmp_path, out));
    const auto in = tessel::xml_loader::load_scene_xml(tmp_path);
    std::remove(tmp_path.c_str());
    EXPECT_EQ(in.entities.size(), 1u);
    EXPECT_EQ(in.entities[0].components[0].get_string("mMesh"), "Cube");
}

void test_state_stack_lifecycle_and_transparency() {
    static std::vector<std::string> log;
    log.clear();
    struct LoggedState : tessel::IGameState {
        std::string label;
        bool td = false;
        LoggedState(std::string l, bool trans_draw = false) : label(std::move(l)), td(trans_draw) {}
        std::string name() const override { return label; }
        void on_enter() override { log.push_back("enter:" + label); }
        void on_exit() override { log.push_back("exit:" + label); }
        void on_pause() override { log.push_back("pause:" + label); }
        void on_resume() override { log.push_back("resume:" + label); }
        void on_update(tessel::f32) override { log.push_back("update:" + label); }
        void on_draw(tessel::f32) override { log.push_back("draw:" + label); }
        bool transparent_draw() const override { return td; }
    };
    tessel::StateStack stack;
    stack.push<LoggedState>("Menu");
    stack.push<LoggedState>("Overlay", true);
    stack.apply_pending();
    EXPECT_EQ(log[1], "pause:Menu");
    log.clear();
    stack.update(1.0f / 60.0f);
    stack.draw(1.0f / 60.0f);
    EXPECT_EQ(log.size(), 3u);
    EXPECT_EQ(log[1], "draw:Menu");
    EXPECT_EQ(log[2], "draw:Overlay");
    log.clear();
    stack.replace<LoggedState>("Game");
    stack.apply_pending();
    EXPECT_EQ(log.size(), 2u);
    EXPECT_EQ(log[0], "exit:Overlay");
    EXPECT_EQ(log[1], "enter:Game");
}

void test_state_stack_deferred_self_transition() {
    struct SelfPop : tessel::IGameState {
        tessel::StateStack* s;
        explicit SelfPop(tessel::StateStack* st) : s(st) {}
        std::string name() const override { return "SelfPop"; }
        void on_update(tessel::f32) override { s->pop(); }
    };
    struct Boot : tessel::IGameState {
        tessel::StateStack* s;
        explicit Boot(tessel::StateStack* st) : s(st) {}
        std::string name() const override { return "Boot"; }
        void on_update(tessel::f32) override { s->replace<SelfPop>(s); }
    };
    tessel::StateStack stack;
    stack.push<Boot>(&stack);
    stack.update(1.0f / 60.0f);
    EXPECT_EQ(stack.top()->name(), "SelfPop");
    stack.update(1.0f / 60.0f);
    EXPECT_TRUE(stack.empty());
}
} // namespace

int main() {
    run_test("reflection", test_reflection);
    run_test("xml_roundtrip", test_xml_roundtrip);
    run_test("state_stack_lifecycle_and_transparency", test_state_stack_lifecycle_and_transparency);
    run_test("state_stack_deferred_self_transition", test_state_stack_deferred_self_transition);
    if (g_failures == 0) { std::cout << "Lesson 05 tests passed!\n"; return 0; }
    return 1;
}

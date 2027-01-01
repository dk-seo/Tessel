#ifdef TESSEL_HAS_PYTHON

#include "test_harness.hpp"
#include "script/script_fixture.hpp"

#include <GLFW/glfw3.h>
#include <string>

namespace {

struct PyNumericTarget : tessel::Component {
    std::string type_name() const override { return "PyNumericTarget"; }
    tessel::i32 i = 0;
    tessel::u32 u = 0;
    tessel::f32 f = 0.0f;
    tessel::EntityId eid{};
};

void ensure_py_numeric_target() {
    auto& reg = tessel::TypeRegistry::instance();
    if (auto& t = reg.register_type<PyNumericTarget>("PyNumericTarget"); t.fields.empty()) {
        t.fields.push_back(tessel::TypeRegistry::make_field("I", &PyNumericTarget::i));
        t.fields.push_back(tessel::TypeRegistry::make_field("U", &PyNumericTarget::u));
        t.fields.push_back(tessel::TypeRegistry::make_field("F", &PyNumericTarget::f));
        t.fields.push_back(tessel::TypeRegistry::make_field("E", &PyNumericTarget::eid));
        t.factory = tessel::TypeRegistry::make_default_component_factory<PyNumericTarget>();
    }
}

} // namespace

TESSEL_TEST("script.python", ReflectedFieldsMethodsAndDirIntrospection) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    tessel::Entity* e = f.world.create_entity("PyHero", "Hero");
    e->add_component<tessel::TransformComponent>();
    e->add_component<tessel::PointLightComponent>(nullptr);

    auto* sc = e->add_component<tessel::ScriptComponent>(&f.mgr);
    sc->language = tessel::ScriptLanguage::Python;
    sc->inline_source = R"(
import tessel

def on_init(ent):
    tc = ent.get_component("TransformComponent")
    tc.Position = tessel.Vec3(1.0, 2.0, 3.0)
    tc.translate(tessel.Vec3(4.0, 5.0, 6.0))
    pl = ent.get_component("PointLightComponent")
    pl.Color = tessel.Vec4(0.3, 0.5, 0.9, 5.5)
    pl.Radius = 17.5
    m = tc.world_matrix()
    tessel.state.set_number("py_m30", m[12])
    tessel.state.set_number("py_m32", m[14])
    members = dir(tc)
    tessel.state.set_number("py_has_pos", 1.0 if "Position" in members and "translate" in members else 0.0)
)";
    f.world.init_all();

    EXPECT_TRUE(sc->last_error_msg.empty());
    EXPECT_EQ(e->get_component<tessel::TransformComponent>()->position, (tessel::Vec3{5.0f, 7.0f, 9.0f}));
    EXPECT_EQ(e->get_component<tessel::PointLightComponent>()->color, (tessel::Vec4{0.3f, 0.5f, 0.9f, 5.5f}));
    EXPECT_NEAR(e->get_component<tessel::PointLightComponent>()->radius, 17.5f, 1e-4f);
    EXPECT_NEAR(f.state.get_number("py_m30"), 5.0, 1e-4);
    EXPECT_NEAR(f.state.get_number("py_m32"), 9.0, 1e-4);
    EXPECT_EQ(f.state.get_number("py_has_pos"), 1.0);
}

TESSEL_TEST("script.python", ReadOnlyFieldWriteRaisesAttributeError) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    tessel::Entity* e = f.world.create_entity("PyRo");
    e->add_component<tessel::ScriptComponent>(&f.mgr);
    auto bad_h = f.mgr.create_from_string(
        "def on_init(ent):\n    ent.get_component('ScriptComponent').LastError = 'nope'\n",
        "py_ro_test", e->id(), tessel::ScriptLanguage::Python);
    REQUIRE_TRUE(bad_h.valid());
    EXPECT_FALSE(f.mgr.call_init(bad_h));
    REQUIRE_TRUE(f.mgr.last_error(tessel::ScriptLanguage::Python).has_value());
    EXPECT_CONTAINS(f.mgr.last_error(tessel::ScriptLanguage::Python)->message, "AttributeError");
    f.mgr.destroy_instance(bad_h);
}

TESSEL_TEST("script.python", LifecycleHooksIncludingOnDrawAndShutdown) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    tessel::Entity* e = f.world.create_entity("PyLifecycle");
    auto* sc = e->add_component<tessel::ScriptComponent>(&f.mgr);
    sc->language = tessel::ScriptLanguage::Python;
    sc->inline_source = R"(
import tessel
def on_init(ent):
    tessel.state.set_number("py_init", 1)
def on_update(ent, dt):
    tessel.state.set_number("py_upd", tessel.state.get_number("py_upd", 0) + 1)
def on_draw(ent, dt):
    tessel.state.set_number("py_drw", tessel.state.get_number("py_drw", 0) + dt)
def on_shutdown(ent):
    tessel.state.set_number("py_shut", 1)
)";
    f.world.init_all();
    f.world.update_all(1.0f / 60.0f);
    f.world.draw_all(0.25f);
    EXPECT_EQ(f.state.get_number("py_init"), 1.0);
    EXPECT_EQ(f.state.get_number("py_upd"), 1.0);
    EXPECT_NEAR(f.state.get_number("py_drw"), 0.25, 1e-4);

    f.world.clear();
    EXPECT_EQ(f.state.get_number("py_shut"), 1.0);
}

TESSEL_TEST("script.python", HotReloadReplacesBehavior) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    tessel::Entity* e = f.world.create_entity("PyReload");
    auto* sc = e->add_component<tessel::ScriptComponent>(&f.mgr);
    sc->language = tessel::ScriptLanguage::Python;
    sc->inline_source = R"(
import tessel
def on_init(ent):
    tessel.state.set_number("py_ver", 1)
def on_update(ent, dt):
    tessel.state.set_number("py_acc", tessel.state.get_number("py_acc", 0) + 1)
)";
    f.world.init_all();
    f.world.update_all(1.0f / 60.0f);
    EXPECT_EQ(f.state.get_number("py_ver"), 1.0);
    EXPECT_EQ(f.state.get_number("py_acc"), 1.0);

    sc->inline_source = R"(
import tessel
def on_init(ent):
    tessel.state.set_number("py_ver", 2)
def on_update(ent, dt):
    tessel.state.set_number("py_acc", tessel.state.get_number("py_acc", 0) + 10)
)";
    EXPECT_TRUE(sc->reload());
    f.world.update_all(1.0f / 60.0f);
    EXPECT_EQ(f.state.get_number("py_ver"), 2.0);
    EXPECT_EQ(f.state.get_number("py_acc"), 11.0);
}

TESSEL_TEST("script.python", FailedHotReloadRollbackPreservesUpdateAndEvents) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    tessel::Entity* rb = f.world.create_entity("PyRollback");
    auto* rb_sc = rb->add_component<tessel::ScriptComponent>(&f.mgr);
    rb_sc->language = tessel::ScriptLanguage::Python;
    rb_sc->inline_source = R"(
import tessel
def on_init(ent):
    def h(n, s):
        tessel.state.set_number("py_rb_evt", tessel.state.get_number("py_rb_evt", 0) + n)
    tessel.events.on("py_rb", h)
def on_update(ent, dt):
    tessel.state.set_number("py_rb_ticks", tessel.state.get_number("py_rb_ticks", 0) + 1)
)";
    f.world.init_all();
    f.world.update_all(1.0f / 60.0f);
    f.events.publish(tessel::ScriptEvent{"py_rb", 1.0, ""});
    EXPECT_EQ(f.state.get_number("py_rb_ticks"), 1.0);
    EXPECT_EQ(f.state.get_number("py_rb_evt"), 1.0);

    rb_sc->inline_source = "def broken(:\n";
    EXPECT_FALSE(rb_sc->reload());
    f.world.update_all(1.0f / 60.0f);
    f.events.publish(tessel::ScriptEvent{"py_rb", 2.0, ""});
    EXPECT_EQ(f.state.get_number("py_rb_ticks"), 2.0);
    EXPECT_EQ(f.state.get_number("py_rb_evt"), 3.0);
}

TESSEL_TEST("script.python", DanglingEntityAndStaleDirRaiseRuntimeError) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    tessel::Entity* temp = f.world.create_entity("PyTemp");
    temp->add_component<tessel::TransformComponent>();
    auto h_ent = f.mgr.create_from_string(R"(
saved = None
def on_init(ent):
    global saved
    saved = ent
def on_update(ent, dt):
    _ = saved.name()
)", "py_dangling", temp->id(), tessel::ScriptLanguage::Python);
    REQUIRE_TRUE(h_ent.valid() && f.mgr.call_init(h_ent));

    auto h_dir = f.mgr.create_from_string(R"(
saved_tc = None
def on_init(ent):
    global saved_tc
    saved_tc = ent.get_component("TransformComponent")
def on_update(ent, dt):
    _ = dir(saved_tc)
)", "py_stale_dir", temp->id(), tessel::ScriptLanguage::Python);
    REQUIRE_TRUE(h_dir.valid() && f.mgr.call_init(h_dir));

    f.world.destroy_entity(temp->id());
    f.world.flush_destroyed();

    EXPECT_FALSE(f.mgr.call_update(h_ent, 1.0f / 60.0f));
    REQUIRE_TRUE(f.mgr.last_error(tessel::ScriptLanguage::Python).has_value());
    EXPECT_CONTAINS(f.mgr.last_error(tessel::ScriptLanguage::Python)->message, "RuntimeError");

    EXPECT_FALSE(f.mgr.call_update(h_dir, 1.0f / 60.0f));
    REQUIRE_TRUE(f.mgr.last_error(tessel::ScriptLanguage::Python).has_value());
    EXPECT_CONTAINS(f.mgr.last_error(tessel::ScriptLanguage::Python)->message, "RuntimeError");

    f.mgr.destroy_instance(h_ent);
    f.mgr.destroy_instance(h_dir);
}

TESSEL_TEST("script.python", SelfRemovalDuringUpdate) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    tessel::Entity* sr = f.world.create_entity("PySelfRemover");
    auto* sr_sc = sr->add_component<tessel::ScriptComponent>(&f.mgr);
    sr_sc->language = tessel::ScriptLanguage::Python;
    sr_sc->inline_source = R"(
import tessel
def on_update(ent, dt):
    ent.remove_component("ScriptComponent")
    tessel.state.set_number("py_sr_ok", 1)
)";
    sr_sc->on_init();
    f.world.update_all(1.0f / 60.0f);
    EXPECT_EQ(f.state.get_number("py_sr_ok"), 1.0);
    EXPECT_FALSE(sr->has_component<tessel::ScriptComponent>());
}

TESSEL_TEST("script.python", SelfRemovalInsideEventCallback) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    tessel::Entity* e = f.world.create_entity("PyEventSelfRemove");
    auto* sc = e->add_component<tessel::ScriptComponent>(&f.mgr);
    sc->language = tessel::ScriptLanguage::Python;
    sc->inline_source = R"(
import tessel
def on_init(ent):
    def handle(n, s):
        ent.remove_component("ScriptComponent")
        tessel.state.set_number("py_evt_sr", tessel.state.get_number("py_evt_sr", 0) + n)
    tessel.events.on("py_self_kill", handle)
)";
    f.world.init_all();
    f.events.publish(tessel::ScriptEvent{"py_self_kill", 1.0, ""});
    f.events.publish(tessel::ScriptEvent{"py_self_kill", 5.0, ""});
    EXPECT_EQ(f.state.get_number("py_evt_sr"), 1.0);
    EXPECT_FALSE(e->has_component<tessel::ScriptComponent>());
}

TESSEL_TEST("script.python", EvalSingleExecutionGuaranteeAndReplPersistence) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    std::string out;
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Python, "x = 21", &out));
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Python, "x * 2", &out));
    EXPECT_EQ(out, "42");

    EXPECT_FALSE(f.mgr.eval(
        tessel::ScriptLanguage::Python,
        "(tessel.state.set_number('eval_once', tessel.state.get_number('eval_once', 0) + 1), 1/0)",
        &out));
    EXPECT_EQ(f.state.get_number("eval_once"), 1.0);
}

TESSEL_TEST("script.python", BoolRejectedForNumericFieldsAndBoundsValidation) {
    ensure_py_numeric_target();
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    tessel::Entity* ne = f.world.create_entity("PyNumE");
    auto* nc = ne->add_component<PyNumericTarget>();
    nc->i = 3;
    nc->u = 4u;
    nc->f = 5.0f;
    nc->eid = tessel::EntityId{6u};

    auto h_num = f.mgr.create_from_string(R"(
import tessel
def fails_when(fn):
    try:
        fn()
        return 0
    except Exception:
        return 1
def on_init(ent):
    c = ent.get_component("PyNumericTarget")
    n = 0
    n += fails_when(lambda: setattr(c, "F", True))
    n += fails_when(lambda: setattr(c, "I", True))
    n += fails_when(lambda: setattr(c, "U", -1))
    n += fails_when(lambda: setattr(c, "I", 10**30))
    n += fails_when(lambda: setattr(c, "F", float("nan")))
    n += fails_when(lambda: setattr(c, "F", float("inf")))
    n += fails_when(lambda: setattr(c, "E", -2))
    n += fails_when(lambda: setattr(c, "NoSuch", 1))
    n += fails_when(lambda: ent.add_component("NoSuchComp"))
    tessel.state.set_number("py_num_fails", n)
)", "py_num_bounds", ne->id(), tessel::ScriptLanguage::Python);
    REQUIRE_TRUE(h_num.valid() && f.mgr.call_init(h_num));
    EXPECT_EQ(f.state.get_number("py_num_fails"), 9.0);
    EXPECT_EQ(nc->i, 3);
    EXPECT_EQ(nc->u, 4u);
    EXPECT_NEAR(nc->f, 5.0f, 1e-5f);
    EXPECT_EQ(nc->eid.value, 6u);
    f.mgr.destroy_instance(h_num);
}

TESSEL_TEST("script.python", Vec2Vec3Vec4ArithmeticAndZeroDivisionError) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    std::string out;
    EXPECT_FALSE(f.mgr.eval(tessel::ScriptLanguage::Python, "tessel.Vec3(1, 2, 3) / 0", &out));
    EXPECT_CONTAINS(out, "ZeroDivisionError");
    EXPECT_FALSE(f.mgr.eval(tessel::ScriptLanguage::Python, "tessel.Vec2(1, 2) / 0", &out));
    EXPECT_FALSE(f.mgr.eval(tessel::ScriptLanguage::Python, "tessel.Vec4(1, 2, 3, 4) / 0", &out));

    EXPECT_TRUE(f.mgr.eval(
        tessel::ScriptLanguage::Python,
        "(tessel.Vec4(1, 2, 3, 4) / 2).dot(tessel.Vec4(2, 0, 0, 0))",
        &out));
    EXPECT_NEAR(std::stod(out), 1.0, 1e-4);
}

TESSEL_TEST("script.python", InputPollingAndUiKeyboardCapture) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    f.input.handle_key(GLFW_KEY_W, GLFW_PRESS);
    f.input.handle_cursor_pos(320.0, 240.0);
    f.ui_captures_keyboard = true;

    std::string out;
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Python, "tessel.input.is_key_down(tessel.Key.W)", &out));
    EXPECT_EQ(out, "True");
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Python, "tessel.input.is_key_triggered(tessel.Key.W)", &out));
    EXPECT_EQ(out, "True");
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Python, "tessel.input.ui_captures_keyboard()", &out));
    EXPECT_EQ(out, "True");
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Python, "tessel.input.mouse_pos().x", &out));
    EXPECT_NEAR(std::stod(out), 320.0, 1e-4);
}

TESSEL_TEST("script.python", MultiEntityIsolationAndSyntaxErrorStress) {
    tessel::test::ScriptTestFixture f;
    REQUIRE_TRUE(f.init_python());

    std::string out;
    EXPECT_FALSE(f.mgr.eval(tessel::ScriptLanguage::Python, "def broken(:\n", &out));
    EXPECT_FALSE(out.empty());

    for (int i = 0; i < 50; ++i) {
        tessel::Entity* se = f.world.create_entity("PyStress_" + std::to_string(i));
        auto* ssc = se->add_component<tessel::ScriptComponent>(&f.mgr);
        ssc->language = tessel::ScriptLanguage::Python;
        ssc->inline_source =
            "import tessel\nc = 0\n"
            "def on_update(e, dt):\n"
            "    global c\n    c += 1\n"
            "    tessel.state.set_number('py_stress', tessel.state.get_number('py_stress', 0) + 1)\n";
        ssc->on_init();
    }
    f.world.update_all(1.0f / 60.0f);
    EXPECT_EQ(f.state.get_number("py_stress"), 50.0);

    for (int i = 0; i < 100; ++i) {
        EXPECT_FALSE(f.mgr.eval(tessel::ScriptLanguage::Python, "def bad(:\n", &out));
    }
    EXPECT_TRUE(f.mgr.eval(tessel::ScriptLanguage::Python, "6 * 7", &out));
    EXPECT_EQ(out, "42");
}

#endif // TESSEL_HAS_PYTHON

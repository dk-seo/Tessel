#include "test_harness.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/engine/components.hpp"

#include <limits>
#include <stdexcept>
#include <string>

namespace {

enum class DemoMode : tessel::i32 { Idle = 0, Patrol = 1, Chase = 2 };
enum class SignedMode : tessel::i32 { Neg = -5, Zero = 0, Pos = 42 };

struct DemoObj {
    DemoMode mode = DemoMode::Idle;
    tessel::f32 speed = 2.0f;
    tessel::f32 add_speed(tessel::f32 delta) { speed += delta; return speed; }
    tessel::f32 get_speed() const { return speed; }
    void reset() { speed = 0.0f; }
};

struct ExtremeObj {
    tessel::i32 i = 0;
    tessel::u32 u = 0;
    tessel::f32 f = 0.0f;
    tessel::f64 d = 0.0;
    tessel::EntityId eid{};
    SignedMode mode = SignedMode::Zero;
    tessel::i32 ro = 77;
    tessel::i32 prop_val = 11;

    tessel::i32 get_prop() const { return prop_val; }
    void boom() { throw std::runtime_error("boom from method"); }
    tessel::f32 take_float(tessel::f32 x) { return x; }
    tessel::i32 take_int(tessel::i32 x) { return x; }
    tessel::u32 take_uint(tessel::u32 x) { return x; }
};

tessel::TypeInfo& register_extreme_obj() {
    auto& reg = tessel::TypeRegistry::instance();
    reg.register_enum("SignedMode", {{"Neg", -5}, {"Zero", 0}, {"Pos", 42}});
    tessel::FieldAttributes ro_attr;
    ro_attr.read_only = true;
    auto& t = reg.register_type<ExtremeObj>("ExtremeObj");
    if (t.fields.empty()) {
        t.fields.push_back(tessel::TypeRegistry::make_field("I", &ExtremeObj::i));
        t.fields.push_back(tessel::TypeRegistry::make_field("U", &ExtremeObj::u));
        t.fields.push_back(tessel::TypeRegistry::make_field("F", &ExtremeObj::f));
        t.fields.push_back(tessel::TypeRegistry::make_field("D", &ExtremeObj::d));
        t.fields.push_back(tessel::TypeRegistry::make_field("E", &ExtremeObj::eid));
        t.fields.push_back(tessel::TypeRegistry::make_enum_field("Mode", &ExtremeObj::mode, "SignedMode"));
        t.fields.push_back(tessel::TypeRegistry::make_field("RO", &ExtremeObj::ro, ro_attr));
        t.fields.push_back(tessel::TypeRegistry::make_property<ExtremeObj, tessel::i32>(
            "ROProp", [](const ExtremeObj& o) { return o.get_prop(); }));
        t.methods.push_back(tessel::TypeRegistry::make_method("boom", &ExtremeObj::boom));
        t.methods.push_back(tessel::TypeRegistry::make_method("take_float", &ExtremeObj::take_float));
        t.methods.push_back(tessel::TypeRegistry::make_method("take_int", &ExtremeObj::take_int));
        t.methods.push_back(tessel::TypeRegistry::make_method("take_uint", &ExtremeObj::take_uint));
    }
    return t;
}

} // namespace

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

TESSEL_TEST("core.reflection", MethodsAndEnumsInvocationAndWidening) {
    auto& reg = tessel::TypeRegistry::instance();
    reg.register_enum("DemoMode", {
        {"Idle", static_cast<tessel::i32>(DemoMode::Idle)},
        {"Patrol", static_cast<tessel::i32>(DemoMode::Patrol)},
        {"Chase", static_cast<tessel::i32>(DemoMode::Chase)}
    });
    const auto* einfo = reg.find_enum("DemoMode");
    REQUIRE_NOT_NULL(einfo);
    REQUIRE_NOT_NULL(einfo->name_of(1));
    EXPECT_EQ(*einfo->name_of(1), "Patrol");
    EXPECT_EQ(einfo->value_of("Chase").value_or(-1), 2);
    EXPECT_FALSE(einfo->value_of("Unknown").has_value());

    auto& t = reg.register_type<DemoObj>("DemoObj");
    t.fields.clear();
    t.methods.clear();
    t.fields.push_back(tessel::TypeRegistry::make_enum_field("Mode", &DemoObj::mode, "DemoMode"));
    t.fields.push_back(tessel::TypeRegistry::make_field("Speed", &DemoObj::speed));
    t.methods.push_back(tessel::TypeRegistry::make_method("add_speed", &DemoObj::add_speed));
    t.methods.push_back(tessel::TypeRegistry::make_method("get_speed", &DemoObj::get_speed));
    t.methods.push_back(tessel::TypeRegistry::make_method("reset", &DemoObj::reset));

    EXPECT_TRUE(reg.find_type(std::type_index(typeid(DemoObj))) != nullptr);

    DemoObj obj;
    const auto* mode_field = t.find_field("Mode");
    REQUIRE_NOT_NULL(mode_field);
    mode_field->setter(&obj, tessel::i32{2});
    EXPECT_EQ(static_cast<tessel::i32>(obj.mode), 2);
    EXPECT_EQ(std::get<tessel::i32>(mode_field->getter(&obj)), 2);

    std::string err;
    tessel::FieldValue args_add[1]{tessel::i32{3}};
    auto r1 = t.invoke_method(&obj, "add_speed", args_add, &err);
    REQUIRE_TRUE(r1.has_value());
    EXPECT_NEAR(std::get<tessel::f32>(*r1), 5.0f, 1e-4f);

    auto r2 = t.invoke_method(&obj, "get_speed", {}, &err);
    REQUIRE_TRUE(r2.has_value());
    EXPECT_NEAR(std::get<tessel::f32>(*r2), 5.0f, 1e-4f);

    auto r3 = t.invoke_method(&obj, "reset", {}, &err);
    REQUIRE_TRUE(r3.has_value());
    EXPECT_TRUE(std::holds_alternative<std::monostate>(*r3));
    EXPECT_NEAR(obj.speed, 0.0f, 1e-4f);
}

TESSEL_TEST("core.reflection", NullObjectSafetyForFieldsEnumsPropertiesAndMethods) {
    auto& t = register_extreme_obj();
    for (const auto& f : t.fields) {
        EXPECT_TRUE(std::holds_alternative<std::monostate>(f.getter(nullptr)));
        f.setter(nullptr, tessel::i32{123});
    }
    std::string err;
    EXPECT_FALSE(t.invoke_method(nullptr, "boom", {}, &err).has_value());
    EXPECT_FALSE(err.empty());
}

TESSEL_TEST("core.reflection", NumericOverflowNaNInfAndBoundaryExtraction) {
    auto& t = register_extreme_obj();
    ExtremeObj obj;
    const tessel::f64 nan = std::numeric_limits<tessel::f64>::quiet_NaN();
    const tessel::f64 inf = std::numeric_limits<tessel::f64>::infinity();

    obj.f = 1.5f;
    t.find_field("F")->setter(&obj, tessel::f64{1e300});
    EXPECT_NEAR(obj.f, 1.5f, 1e-6f);
    t.find_field("F")->setter(&obj, inf);
    EXPECT_NEAR(obj.f, 1.5f, 1e-6f);
    t.find_field("F")->setter(&obj, nan);
    EXPECT_NEAR(obj.f, 1.5f, 1e-6f);

    obj.i = 5;
    t.find_field("I")->setter(&obj, tessel::u32{std::numeric_limits<tessel::u32>::max()});
    EXPECT_EQ(obj.i, 5);
    t.find_field("I")->setter(&obj, tessel::f64{1e20});
    EXPECT_EQ(obj.i, 5);
    t.find_field("I")->setter(&obj, nan);
    EXPECT_EQ(obj.i, 5);
    t.find_field("I")->setter(&obj, -inf);
    EXPECT_EQ(obj.i, 5);
    t.find_field("I")->setter(&obj, std::numeric_limits<tessel::i32>::min());
    EXPECT_EQ(obj.i, std::numeric_limits<tessel::i32>::min());
    t.find_field("I")->setter(&obj, std::numeric_limits<tessel::i32>::max());
    EXPECT_EQ(obj.i, std::numeric_limits<tessel::i32>::max());

    obj.u = 9u;
    t.find_field("U")->setter(&obj, tessel::i32{-1});
    EXPECT_EQ(obj.u, 9u);
    t.find_field("U")->setter(&obj, tessel::f32{-0.5f});
    EXPECT_EQ(obj.u, 9u);
    t.find_field("U")->setter(&obj, std::numeric_limits<tessel::u32>::max());
    EXPECT_EQ(obj.u, std::numeric_limits<tessel::u32>::max());

    obj.eid = tessel::EntityId{7u};
    t.find_field("E")->setter(&obj, tessel::i32{-3});
    EXPECT_EQ(obj.eid.value, 7u);
}

TESSEL_TEST("core.reflection", ReadOnlyFieldsAndSetterlessPropertiesRejectWrites) {
    auto& t = register_extreme_obj();
    ExtremeObj obj;
    t.find_field("RO")->setter(&obj, tessel::i32{999});
    EXPECT_EQ(obj.ro, 77);
    t.find_field("ROProp")->setter(&obj, tessel::i32{999});
    EXPECT_EQ(obj.prop_val, 11);
}

TESSEL_TEST("core.reflection", MethodArityTypeMismatchAndThrownExceptions) {
    auto& t = register_extreme_obj();
    ExtremeObj obj;
    std::string err;

    EXPECT_FALSE(t.invoke_method(&obj, "does_not_exist", {}, &err).has_value());
    EXPECT_FALSE(t.invoke_method(&obj, "boom", {}, &err).has_value());
    EXPECT_CONTAINS(err, "boom");

    tessel::FieldValue two_args[2]{tessel::i32{1}, tessel::i32{2}};
    EXPECT_FALSE(t.invoke_method(&obj, "take_int", two_args, &err).has_value());

    tessel::FieldValue bad_str[1]{std::string("oops")};
    EXPECT_FALSE(t.invoke_method(&obj, "take_float", bad_str, &err).has_value());

    tessel::FieldValue neg_i[1]{tessel::i32{-1}};
    EXPECT_FALSE(t.invoke_method(&obj, "take_uint", neg_i, &err).has_value());

    tessel::FieldValue huge_d[1]{tessel::f64{1e300}};
    EXPECT_FALSE(t.invoke_method(&obj, "take_float", huge_d, &err).has_value());
}

TESSEL_TEST("core.reflection", EmptyAndSignedEnums) {
    auto& reg = tessel::TypeRegistry::instance();
    reg.register_enum("EmptyEnum", {});
    const auto* empty_enum = reg.find_enum("EmptyEnum");
    REQUIRE_NOT_NULL(empty_enum);
    EXPECT_EQ(empty_enum->name_of(0), nullptr);
    EXPECT_FALSE(empty_enum->value_of("Anything").has_value());

    register_extreme_obj();
    const auto* signed_enum = reg.find_enum("SignedMode");
    REQUIRE_NOT_NULL(signed_enum);
    REQUIRE_NOT_NULL(signed_enum->name_of(-5));
    EXPECT_EQ(*signed_enum->name_of(-5), "Neg");
    EXPECT_EQ(signed_enum->value_of("Neg").value_or(0), -5);
    EXPECT_EQ(signed_enum->name_of(999), nullptr);
}

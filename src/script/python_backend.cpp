#include "tessel/script/python_backend.hpp"
#include "tessel/core/ecs.hpp"
#include "tessel/core/event_bus.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/render/deferred_renderer.hpp"
#include "tessel/script/script_component.hpp"
#include "tessel/script/script_manager.hpp"

#include <pybind11/embed.h>

#include <cmath>
#include <limits>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace py = pybind11;

namespace tessel {

namespace {

// Matching GLFW key codes so scripts & headless tests work without GLFW headers.
constexpr i32 PY_KEY_SPACE = 32;
constexpr i32 PY_KEY_A = 65;
constexpr i32 PY_KEY_D = 68;
constexpr i32 PY_KEY_E = 69;
constexpr i32 PY_KEY_Q = 81;
constexpr i32 PY_KEY_R = 82;
constexpr i32 PY_KEY_S = 83;
constexpr i32 PY_KEY_W = 87;
constexpr i32 PY_KEY_ESCAPE = 256;
constexpr i32 PY_KEY_RIGHT = 262;
constexpr i32 PY_KEY_LEFT = 263;
constexpr i32 PY_KEY_DOWN = 264;
constexpr i32 PY_KEY_UP = 265;

struct PyEventSub {
    py::function callback;
    EventBus::Subscription sub;
};

struct PyInstance {
    u64 id = 0;
    u32 entity_id = 0;
    std::string debug_name;
    py::dict globals;
    std::vector<PyEventSub> subscriptions;
};

void ensure_python_interpreter() {
    // Process-lifetime singleton: CPython cannot safely re-initialize embedded
    // modules across repeated finalize/init cycles in the same process.
    static py::scoped_interpreter interpreter{};
    (void)interpreter;
}

PythonBackend::Impl* g_active_py_impl = nullptr;

struct PyEntityProxy {
    u32 entity_id = 0;
};

struct PyComponentProxy {
    u32 entity_id = 0;
    std::string type_name;
};

py::object field_value_to_py(const FieldValue& val, const FieldInfo* field = nullptr);
bool py_to_field_value(const py::handle& obj, FieldType expected,
                       const FieldInfo* field, FieldValue& out, std::string& err);

} // namespace

struct PythonBackend::Impl {
    ScriptHostContext host{};
    bool initialized = false;
    u64 next_instance_id = 1;
    u64 active_instance_id = 0;
    std::optional<py::dict> eval_globals;
    std::unordered_map<u64, PyInstance> instances;
    std::optional<ScriptError> error;

    struct ActiveScope {
        Impl* prev_impl = nullptr;
        u64 prev_inst = 0;
        Impl* self = nullptr;

        ActiveScope(Impl* s, u64 inst_id)
            : prev_impl(g_active_py_impl), prev_inst(s->active_instance_id), self(s) {
            g_active_py_impl = s;
            s->active_instance_id = inst_id;
        }
        ~ActiveScope() {
            self->active_instance_id = prev_inst;
            g_active_py_impl = prev_impl;
        }
    };

    void record_error(const std::string& script_name, const std::string& message) {
        ScriptError err;
        err.script_name = script_name;
        err.message = message;
        // Extract last "line N" occurrence from Python traceback if present
        const auto pos = message.rfind("line ");
        if (pos != std::string::npos) {
            char* endp = nullptr;
            const long parsed = std::strtol(message.c_str() + pos + 5, &endp, 10);
            if (parsed > 0) {
                err.line = static_cast<int>(parsed);
            }
        }
        error = err;
        log_msg(LogLevel::Error, "[Python] " + script_name + ": " + message);
    }

    void release_subs_vec(std::vector<PyEventSub>& subs) {
        for (auto& s : subs) {
            s.sub.reset();
        }
        subs.clear();
    }

    void release_instance_subs(PyInstance& inst) {
        release_subs_vec(inst.subscriptions);
    }

    static Impl& require_active() {
        if (!g_active_py_impl) {
            throw std::runtime_error("No active PythonBackend context");
        }
        return *g_active_py_impl;
    }

    static Entity* resolve_entity(u32 entity_id) {
        Impl& self = require_active();
        if (!self.host.world) {
            throw std::runtime_error("World is no longer available");
        }
        Entity* e = self.host.world->find_by_id(entity_id);
        if (!e) {
            throw std::runtime_error("Attempt to access destroyed entity #" + std::to_string(entity_id));
        }
        return e;
    }

    static Component* resolve_component(const PyComponentProxy& proxy) {
        Entity* e = resolve_entity(proxy.entity_id);
        Component* c = e->get_component_by_name(proxy.type_name);
        if (!c) {
            throw std::runtime_error(
                "Component '" + proxy.type_name + "' no longer exists on entity #" +
                std::to_string(proxy.entity_id));
        }
        return c;
    }

    py::dict make_instance_globals(const std::string& debug_name) {
        py::dict globals;
        globals["__builtins__"] = py::module_::import("builtins");
        globals["__name__"] = debug_name;
        globals["tessel"] = py::module_::import("tessel");
        return globals;
    }

    bool exec_in_globals(u64 inst_id, py::dict& globals, const std::string& source, const std::string& debug_name) {
        try {
            ActiveScope scope(this, inst_id);
            py::exec(source, globals);
            return true;
        } catch (const py::error_already_set& ex) {
            record_error(debug_name, ex.what());
            return false;
        } catch (const std::exception& ex) {
            record_error(debug_name, ex.what());
            return false;
        }
    }

    bool call_lifecycle(u64 id, const char* fn_name, bool pass_dt, f32 dt) {
        auto it = instances.find(id);
        if (it == instances.end() || !initialized) return false;
        const u64 inst_id = it->second.id;
        const u32 entity_id = it->second.entity_id;
        const std::string debug_name = it->second.debug_name;

        if (!it->second.globals.contains(fn_name)) {
            return true; // Optional callback
        }
        py::object obj = it->second.globals[fn_name];
        if (!PyCallable_Check(obj.ptr())) {
            return true;
        }

        try {
            ActiveScope scope(this, inst_id);
            PyEntityProxy ent{entity_id};
            if (pass_dt) {
                obj(ent, dt);
            } else {
                obj(ent);
            }
            return true;
        } catch (const py::error_already_set& ex) {
            record_error(debug_name, ex.what());
            return false;
        } catch (const std::exception& ex) {
            record_error(debug_name, ex.what());
            return false;
        }
    }
};

namespace {

py::object field_value_to_py(const FieldValue& val, const FieldInfo* field) {
    if (std::holds_alternative<std::monostate>(val)) {
        return py::none();
    }
    if (const auto* b = std::get_if<bool>(&val)) return py::bool_(*b);
    if (const auto* i = std::get_if<i32>(&val)) {
        if (field && field->type == FieldType::Enum) {
            if (const EnumInfo* einfo = TypeRegistry::instance().find_enum(field->attrs.enum_type)) {
                if (const std::string* name = einfo->name_of(*i)) {
                    return py::str(*name);
                }
            }
        }
        return py::int_(*i);
    }
    if (const auto* u = std::get_if<u32>(&val)) return py::int_(*u);
    if (const auto* f = std::get_if<f32>(&val)) return py::float_(*f);
    if (const auto* d = std::get_if<f64>(&val)) return py::float_(*d);
    if (const auto* s = std::get_if<std::string>(&val)) return py::str(*s);
    if (const auto* v2 = std::get_if<Vec2>(&val)) return py::cast(*v2);
    if (const auto* v3 = std::get_if<Vec3>(&val)) return py::cast(*v3);
    if (const auto* v4 = std::get_if<Vec4>(&val)) return py::cast(*v4);
    if (const auto* q = std::get_if<Quat>(&val)) return py::cast(Vec4{q->x, q->y, q->z, q->w});
    if (const auto* m = std::get_if<Mat4>(&val)) {
        py::list list;
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                list.append((*m)[c][r]);
            }
        }
        return list;
    }
    if (const auto* sid = std::get_if<StringId>(&val)) {
        return py::str(StringInterner::instance().resolve(*sid));
    }
    if (const auto* eid = std::get_if<EntityId>(&val)) return py::int_(eid->value);
    return py::none();
}

bool py_to_field_value(const py::handle& obj, FieldType expected,
                       const FieldInfo* field, FieldValue& out, std::string& err) {
    try {
        switch (expected) {
            case FieldType::Bool:
                if (!py::isinstance<py::bool_>(obj)) { err = "expected bool"; return false; }
                out = obj.cast<bool>();
                return true;
            case FieldType::Int:
                if (py::isinstance<py::bool_>(obj) ||
                    (!py::isinstance<py::int_>(obj) && !py::isinstance<py::float_>(obj))) {
                    err = "expected int";
                    return false;
                }
                if (py::isinstance<py::int_>(obj)) {
                    const long long v = obj.cast<long long>();
                    if (v < static_cast<long long>(std::numeric_limits<i32>::min()) ||
                        v > static_cast<long long>(std::numeric_limits<i32>::max())) {
                        err = "integer out of range";
                        return false;
                    }
                    out = static_cast<i32>(v);
                    return true;
                } else {
                    const f64 d = obj.cast<f64>();
                    if (!std::isfinite(d) ||
                        d < static_cast<f64>(std::numeric_limits<i32>::min()) ||
                        d > static_cast<f64>(std::numeric_limits<i32>::max())) {
                        err = "integer out of range or non-finite";
                        return false;
                    }
                    out = static_cast<i32>(d);
                    return true;
                }
            case FieldType::UInt:
                if (py::isinstance<py::bool_>(obj) || !py::isinstance<py::int_>(obj)) {
                    err = "expected unsigned int";
                    return false;
                }
                {
                    const long long v = obj.cast<long long>();
                    if (v < 0 || v > static_cast<long long>(std::numeric_limits<u32>::max())) {
                        err = "unsigned integer out of range";
                        return false;
                    }
                    out = static_cast<u32>(v);
                    return true;
                }
            case FieldType::Float:
                if (py::isinstance<py::bool_>(obj) ||
                    (!py::isinstance<py::float_>(obj) && !py::isinstance<py::int_>(obj))) {
                    err = "expected float";
                    return false;
                }
                {
                    const f64 d = obj.cast<f64>();
                    if (!std::isfinite(d) || std::abs(d) > static_cast<f64>(std::numeric_limits<f32>::max())) {
                        err = "float out of range or non-finite";
                        return false;
                    }
                    out = static_cast<f32>(d);
                    return true;
                }
            case FieldType::Double:
                if (py::isinstance<py::bool_>(obj) ||
                    (!py::isinstance<py::float_>(obj) && !py::isinstance<py::int_>(obj))) {
                    err = "expected float";
                    return false;
                }
                {
                    const f64 d = obj.cast<f64>();
                    if (!std::isfinite(d)) { err = "double must be finite"; return false; }
                    out = d;
                    return true;
                }
            case FieldType::String:
                if (!py::isinstance<py::str>(obj)) { err = "expected str"; return false; }
                out = obj.cast<std::string>();
                return true;
            case FieldType::Vec2:
                if (py::isinstance<Vec2>(obj)) { out = obj.cast<Vec2>(); return true; }
                err = "expected tessel.Vec2";
                return false;
            case FieldType::Vec3:
                if (py::isinstance<Vec3>(obj)) { out = obj.cast<Vec3>(); return true; }
                err = "expected tessel.Vec3";
                return false;
            case FieldType::Vec4:
                if (py::isinstance<Vec4>(obj)) { out = obj.cast<Vec4>(); return true; }
                err = "expected tessel.Vec4";
                return false;
            case FieldType::Quat:
                if (py::isinstance<Vec4>(obj)) {
                    const Vec4 v = obj.cast<Vec4>();
                    out = Quat(v.w, v.x, v.y, v.z);
                    return true;
                }
                err = "expected tessel.Vec4/Quat";
                return false;
            case FieldType::StringId:
                if (py::isinstance<py::str>(obj)) { out = StringId(obj.cast<std::string>()); return true; }
                err = "expected str";
                return false;
            case FieldType::EntityId:
                if (py::isinstance<py::bool_>(obj)) { err = "expected int or Entity"; return false; }
                if (py::isinstance<py::int_>(obj)) {
                    const long long v = obj.cast<long long>();
                    if (v < 0 || v > static_cast<long long>(std::numeric_limits<u32>::max())) {
                        err = "expected valid non-negative entity id";
                        return false;
                    }
                    out = EntityId{static_cast<u32>(v)};
                    return true;
                }
                if (py::isinstance<PyEntityProxy>(obj)) {
                    out = EntityId{obj.cast<PyEntityProxy>().entity_id};
                    return true;
                }
                err = "expected int or Entity";
                return false;
            case FieldType::Enum:
                if (py::isinstance<py::bool_>(obj)) { err = "expected enum name or int"; return false; }
                if (py::isinstance<py::int_>(obj)) {
                    const long long v = obj.cast<long long>();
                    if (v < static_cast<long long>(std::numeric_limits<i32>::min()) ||
                        v > static_cast<long long>(std::numeric_limits<i32>::max())) {
                        err = "enum integer out of range";
                        return false;
                    }
                    out = static_cast<i32>(v);
                    return true;
                }
                if (py::isinstance<py::str>(obj) && field) {
                    const std::string name = obj.cast<std::string>();
                    if (const EnumInfo* einfo = TypeRegistry::instance().find_enum(field->attrs.enum_type)) {
                        if (auto v = einfo->value_of(name)) {
                            out = *v;
                            return true;
                        }
                    }
                    err = "unknown enum value '" + name + "'";
                    return false;
                }
                err = "expected enum name or int";
                return false;
            case FieldType::Void:
            case FieldType::Mat4:
                err = "unsupported argument type";
                return false;
        }
    } catch (const py::cast_error&) {
        err = "numeric value out of range";
        return false;
    } catch (const std::overflow_error&) {
        err = "numeric value overflow";
        return false;
    }
    return false;
}

} // namespace

} // namespace tessel

PYBIND11_EMBEDDED_MODULE(tessel, m) {
    using namespace tessel;

    // --- Vec2 ---
    py::class_<Vec2>(m, "Vec2")
        .def(py::init<>())
        .def(py::init<f32, f32>())
        .def_readwrite("x", &Vec2::x)
        .def_readwrite("y", &Vec2::y)
        .def("length", [](const Vec2& v) { return glm::length(v); })
        .def("normalize", [](const Vec2& v) {
            const f32 len = glm::length(v);
            return len > 1e-6f ? (v / len) : Vec2{0.0f};
        })
        .def("dot", [](const Vec2& a, const Vec2& b) { return glm::dot(a, b); })
        .def("__add__", [](const Vec2& a, const Vec2& b) { return a + b; })
        .def("__sub__", [](const Vec2& a, const Vec2& b) { return a - b; })
        .def("__mul__", [](const Vec2& a, f32 s) { return a * s; })
        .def("__rmul__", [](const Vec2& a, f32 s) { return a * s; })
        .def("__truediv__", [](const Vec2& a, f32 s) {
            if (s == 0.0f || !std::isfinite(s)) {
                PyErr_SetString(PyExc_ZeroDivisionError, "Division by zero or non-finite scalar");
                throw py::error_already_set();
            }
            return a / s;
        })
        .def("__neg__", [](const Vec2& a) { return -a; })
        .def("__eq__", [](const Vec2& a, const Vec2& b) { return a == b; })
        .def("__repr__", [](const Vec2& v) {
            std::ostringstream oss;
            oss << "Vec2(" << v.x << ", " << v.y << ")";
            return oss.str();
        });

    // --- Vec3 ---
    py::class_<Vec3>(m, "Vec3")
        .def(py::init<>())
        .def(py::init<f32, f32, f32>())
        .def_readwrite("x", &Vec3::x)
        .def_readwrite("y", &Vec3::y)
        .def_readwrite("z", &Vec3::z)
        .def("length", [](const Vec3& v) { return glm::length(v); })
        .def("normalize", [](const Vec3& v) {
            const f32 len = glm::length(v);
            return len > 1e-6f ? (v / len) : Vec3{0.0f};
        })
        .def("dot", [](const Vec3& a, const Vec3& b) { return glm::dot(a, b); })
        .def("__add__", [](const Vec3& a, const Vec3& b) { return a + b; })
        .def("__sub__", [](const Vec3& a, const Vec3& b) { return a - b; })
        .def("__mul__", [](const Vec3& a, f32 s) { return a * s; })
        .def("__rmul__", [](const Vec3& a, f32 s) { return a * s; })
        .def("__truediv__", [](const Vec3& a, f32 s) {
            if (s == 0.0f || !std::isfinite(s)) {
                PyErr_SetString(PyExc_ZeroDivisionError, "Division by zero or non-finite scalar");
                throw py::error_already_set();
            }
            return a / s;
        })
        .def("__neg__", [](const Vec3& a) { return -a; })
        .def("__eq__", [](const Vec3& a, const Vec3& b) { return a == b; })
        .def("__repr__", [](const Vec3& v) {
            std::ostringstream oss;
            oss << "Vec3(" << v.x << ", " << v.y << ", " << v.z << ")";
            return oss.str();
        });

    // --- Vec4 ---
    py::class_<Vec4>(m, "Vec4")
        .def(py::init<>())
        .def(py::init<f32, f32, f32, f32>())
        .def_readwrite("x", &Vec4::x)
        .def_readwrite("y", &Vec4::y)
        .def_readwrite("z", &Vec4::z)
        .def_readwrite("w", &Vec4::w)
        .def("length", [](const Vec4& v) { return glm::length(v); })
        .def("normalize", [](const Vec4& v) {
            const f32 len = glm::length(v);
            return len > 1e-6f ? (v / len) : Vec4{0.0f};
        })
        .def("dot", [](const Vec4& a, const Vec4& b) { return glm::dot(a, b); })
        .def("__add__", [](const Vec4& a, const Vec4& b) { return a + b; })
        .def("__sub__", [](const Vec4& a, const Vec4& b) { return a - b; })
        .def("__mul__", [](const Vec4& a, f32 s) { return a * s; })
        .def("__rmul__", [](const Vec4& a, f32 s) { return a * s; })
        .def("__truediv__", [](const Vec4& a, f32 s) {
            if (s == 0.0f || !std::isfinite(s)) {
                PyErr_SetString(PyExc_ZeroDivisionError, "Division by zero or non-finite scalar");
                throw py::error_already_set();
            }
            return a / s;
        })
        .def("__neg__", [](const Vec4& a) { return -a; })
        .def("__eq__", [](const Vec4& a, const Vec4& b) { return a == b; })
        .def("__repr__", [](const Vec4& v) {
            std::ostringstream oss;
            oss << "Vec4(" << v.x << ", " << v.y << ", " << v.z << ", " << v.w << ")";
            return oss.str();
        });

    // --- Reflection-driven Component proxy ---
    py::class_<PyComponentProxy>(m, "Component")
        .def("__getattr__", [](const PyComponentProxy& proxy, const std::string& key) -> py::object {
            Component* comp = PythonBackend::Impl::resolve_component(proxy);
            const TypeInfo* info = TypeRegistry::instance().find_type(proxy.type_name);
            if (!info) {
                throw py::attribute_error("Type '" + proxy.type_name + "' is not registered");
            }
            if (const FieldInfo* field = info->find_field(key)) {
                return field_value_to_py(field->getter(comp), field);
            }
            if (const MethodInfo* method = info->find_method(key)) {
                const u32 eid = proxy.entity_id;
                const std::string tname = proxy.type_name;
                const std::string mname = method->name;
                return py::cpp_function([eid, tname, mname](py::args py_args) -> py::object {
                    PyComponentProxy ref{eid, tname};
                    Component* c = PythonBackend::Impl::resolve_component(ref);
                    const TypeInfo* tinfo = TypeRegistry::instance().find_type(tname);
                    if (!tinfo) throw std::runtime_error("Type '" + tname + "' not found");
                    const MethodInfo* minfo = tinfo->find_method(mname);
                    if (!minfo) throw std::runtime_error("Method '" + mname + "' not found");

                    if (py_args.size() != minfo->param_types.size()) {
                        throw py::type_error(
                            "Method '" + tname + "." + mname + "' expected " +
                            std::to_string(minfo->param_types.size()) + " argument(s), got " +
                            std::to_string(py_args.size()));
                    }

                    std::vector<FieldValue> args;
                    args.reserve(py_args.size());
                    for (std::size_t i = 0; i < py_args.size(); ++i) {
                        FieldValue fv;
                        std::string err;
                        if (!py_to_field_value(py_args[i], minfo->param_types[i], nullptr, fv, err)) {
                            throw py::type_error(
                                "Method '" + tname + "." + mname + "' arg " +
                                std::to_string(i) + ": " + err);
                        }
                        args.push_back(std::move(fv));
                    }

                    std::string err;
                    auto ret = tinfo->invoke_method(c, mname, args, &err);
                    if (!ret.has_value()) {
                        throw std::runtime_error(err);
                    }
                    return field_value_to_py(*ret, nullptr);
                });
            }
            throw py::attribute_error(
                "Component '" + proxy.type_name + "' has no attribute '" + key + "'");
        })
        .def("__setattr__", [](const PyComponentProxy& proxy, const std::string& key, const py::object& value) {
            Component* comp = PythonBackend::Impl::resolve_component(proxy);
            const TypeInfo* info = TypeRegistry::instance().find_type(proxy.type_name);
            if (!info) {
                throw py::attribute_error("Type '" + proxy.type_name + "' is not registered");
            }
            const FieldInfo* field = info->find_field(key);
            if (!field) {
                throw py::attribute_error(
                    "Component '" + proxy.type_name + "' has no field '" + key + "'");
            }
            if (field->attrs.read_only) {
                throw py::attribute_error(
                    "Field '" + proxy.type_name + "." + key + "' is read-only");
            }
            FieldValue fval;
            std::string err;
            if (!py_to_field_value(value, field->type, field, fval, err)) {
                throw py::type_error(
                    "Field '" + proxy.type_name + "." + key + "': " + err);
            }
            field->setter(comp, fval);
        })
        .def("__dir__", [](const PyComponentProxy& proxy) {
            (void)PythonBackend::Impl::resolve_component(proxy);
            py::list names;
            if (const TypeInfo* info = TypeRegistry::instance().find_type(proxy.type_name)) {
                for (const auto& f : info->fields) names.append(f.name);
                for (const auto& method : info->methods) names.append(method.name);
            }
            return names;
        });

    // --- Entity proxy ---
    py::class_<PyEntityProxy>(m, "Entity")
        .def("id", [](const PyEntityProxy& p) { return PythonBackend::Impl::resolve_entity(p.entity_id)->id(); })
        .def("name", [](const PyEntityProxy& p) { return PythonBackend::Impl::resolve_entity(p.entity_id)->name(); })
        .def("tag", [](const PyEntityProxy& p) { return PythonBackend::Impl::resolve_entity(p.entity_id)->tag(); })
        .def("active", [](const PyEntityProxy& p) { return PythonBackend::Impl::resolve_entity(p.entity_id)->active(); })
        .def("set_active", [](const PyEntityProxy& p, bool a) {
            PythonBackend::Impl::resolve_entity(p.entity_id)->set_active(a);
        })
        .def("get_component", [](const PyEntityProxy& p, const std::string& type_name) -> py::object {
            Entity* e = PythonBackend::Impl::resolve_entity(p.entity_id);
            if (!e->get_component_by_name(type_name)) return py::none();
            return py::cast(PyComponentProxy{e->id(), type_name});
        })
        .def("has_component", [](const PyEntityProxy& p, const std::string& type_name) {
            return PythonBackend::Impl::resolve_entity(p.entity_id)->get_component_by_name(type_name) != nullptr;
        })
        .def("add_component", [](const PyEntityProxy& p, const std::string& type_name) -> py::object {
            Entity* e = PythonBackend::Impl::resolve_entity(p.entity_id);
            auto& impl = PythonBackend::Impl::require_active();
            const TypeInfo* info = TypeRegistry::instance().find_type(type_name);
            if (!info || !info->factory.is_valid()) {
                throw std::runtime_error("Component type '" + type_name + "' has no registered factory");
            }
            ComponentContext empty_ctx;
            ComponentContext* ctx = impl.host.comp_ctx ? impl.host.comp_ctx : &empty_ctx;
            if (!info->factory.add_to_entity(*e, *ctx)) return py::none();
            return py::cast(PyComponentProxy{e->id(), type_name});
        })
        .def("remove_component", [](const PyEntityProxy& p, const std::string& type_name) {
            Entity* e = PythonBackend::Impl::resolve_entity(p.entity_id);
            const TypeInfo* info = TypeRegistry::instance().find_type(type_name);
            if (!info || !info->factory.remove_from_entity) return false;
            return info->factory.remove_from_entity(*e);
        })
        .def("attach_script", [](const PyEntityProxy& p, const std::string& path) -> py::object {
            Entity* e = PythonBackend::Impl::resolve_entity(p.entity_id);
            auto& impl = PythonBackend::Impl::require_active();
            if (!impl.host.scripts) {
                throw std::runtime_error("ScriptManager is not available");
            }
            auto* sc = e->add_component<ScriptComponent>(impl.host.scripts);
            sc->script_path = path;
            sc->language = ScriptManager::detect_language(path);
            sc->on_init();
            return py::cast(PyComponentProxy{e->id(), "ScriptComponent"});
        });

    // --- Submodules matching Lua API 1-to-1 ---
    py::module_ world_m = m.def_submodule("world");
    world_m.def("create_entity", [](const std::string& name, const std::string& tag) {
        auto& impl = PythonBackend::Impl::require_active();
        if (!impl.host.world) throw std::runtime_error("World not available");
        Entity* e = impl.host.world->create_entity(name, tag);
        return PyEntityProxy{e->id()};
    }, py::arg("name"), py::arg("tag") = "");
    world_m.def("find_by_name", [](const std::string& name) -> py::object {
        auto& impl = PythonBackend::Impl::require_active();
        if (!impl.host.world) throw std::runtime_error("World not available");
        Entity* e = impl.host.world->find_by_name(name);
        return e ? py::cast(PyEntityProxy{e->id()}) : py::none();
    });
    world_m.def("find_by_id", [](u32 id) -> py::object {
        auto& impl = PythonBackend::Impl::require_active();
        if (!impl.host.world) throw std::runtime_error("World not available");
        Entity* e = impl.host.world->find_by_id(id);
        return e ? py::cast(PyEntityProxy{e->id()}) : py::none();
    });
    world_m.def("find_by_tag", [](const std::string& tag) {
        auto& impl = PythonBackend::Impl::require_active();
        py::list result;
        if (!impl.host.world) throw std::runtime_error("World not available");
        for (Entity* e : impl.host.world->find_by_tag(tag)) {
            result.append(PyEntityProxy{e->id()});
        }
        return result;
    });
    world_m.def("destroy_entity", [](u32 id) {
        auto& impl = PythonBackend::Impl::require_active();
        if (!impl.host.world) throw std::runtime_error("World not available");
        impl.host.world->destroy_entity(id);
    });
    world_m.def("entity_count", []() {
        auto& impl = PythonBackend::Impl::require_active();
        return impl.host.world ? impl.host.world->entities().size() : std::size_t{0};
    });

    py::module_ input_m = m.def_submodule("input");
    input_m.def("is_key_down", [](i32 key) {
        auto& impl = PythonBackend::Impl::require_active();
        return impl.host.input && impl.host.input->is_key_down(key);
    });
    input_m.def("is_key_triggered", [](i32 key) {
        auto& impl = PythonBackend::Impl::require_active();
        return impl.host.input && impl.host.input->is_key_triggered(key);
    });
    input_m.def("mouse_pos", []() {
        auto& impl = PythonBackend::Impl::require_active();
        return impl.host.input ? impl.host.input->mouse_pos() : Vec2{0.0f};
    });
    input_m.def("ui_captures_keyboard", []() {
        auto& impl = PythonBackend::Impl::require_active();
        return impl.host.ui_captures_keyboard && *impl.host.ui_captures_keyboard;
    });

    py::module_ key_m = m.def_submodule("Key");
    key_m.attr("Space") = PY_KEY_SPACE;
    key_m.attr("W") = PY_KEY_W;
    key_m.attr("A") = PY_KEY_A;
    key_m.attr("S") = PY_KEY_S;
    key_m.attr("D") = PY_KEY_D;
    key_m.attr("Q") = PY_KEY_Q;
    key_m.attr("E") = PY_KEY_E;
    key_m.attr("R") = PY_KEY_R;
    key_m.attr("Escape") = PY_KEY_ESCAPE;
    key_m.attr("Up") = PY_KEY_UP;
    key_m.attr("Down") = PY_KEY_DOWN;
    key_m.attr("Left") = PY_KEY_LEFT;
    key_m.attr("Right") = PY_KEY_RIGHT;

    py::module_ events_m = m.def_submodule("events");
    events_m.def("emit", [](const std::string& name, f64 num, const std::string& str) {
        auto& impl = PythonBackend::Impl::require_active();
        if (!impl.host.events) return;
        impl.host.events->publish(ScriptEvent{name, num, str});
    }, py::arg("name"), py::arg("number") = 0.0, py::arg("text") = "");
    events_m.def("on", [](const std::string& event_name, py::function callback) {
        auto& impl = PythonBackend::Impl::require_active();
        if (!impl.host.events) return;
        auto it = impl.instances.find(impl.active_instance_id);
        if (it == impl.instances.end()) {
            throw std::runtime_error("tessel.events.on must be called from a script instance");
        }
        const u64 inst_id = it->second.id;
        const std::string dbg = it->second.debug_name;
        PythonBackend::Impl* self = &impl;
        py::function cb_copy = callback;

        auto sub = impl.host.events->subscribe<ScriptEvent>(
            [self, event_name, cb_copy, inst_id, dbg](const ScriptEvent& ev) {
                if (ev.name != event_name || !self->initialized) return;
                try {
                    PythonBackend::Impl::ActiveScope scope(self, inst_id);
                    cb_copy(ev.number_value, ev.string_value);
                } catch (const py::error_already_set& ex) {
                    self->record_error(dbg, ex.what());
                } catch (const std::exception& ex) {
                    self->record_error(dbg, ex.what());
                }
            });

        it->second.subscriptions.push_back(PyEventSub{std::move(callback), std::move(sub)});
    });

    py::module_ state_m = m.def_submodule("state");
    state_m.def("set_number", [](const std::string& key, f64 value) {
        auto& impl = PythonBackend::Impl::require_active();
        if (impl.host.state) impl.host.state->set_number(key, value);
    });
    state_m.def("get_number", [](const std::string& key, f64 fallback) {
        auto& impl = PythonBackend::Impl::require_active();
        return impl.host.state ? impl.host.state->get_number(key, fallback) : fallback;
    }, py::arg("key"), py::arg("fallback") = 0.0);
    state_m.def("set_string", [](const std::string& key, const std::string& value) {
        auto& impl = PythonBackend::Impl::require_active();
        if (impl.host.state) impl.host.state->set_string(key, value);
    });
    state_m.def("get_string", [](const std::string& key, const std::string& fallback) {
        auto& impl = PythonBackend::Impl::require_active();
        return impl.host.state ? impl.host.state->get_string(key, fallback) : fallback;
    }, py::arg("key"), py::arg("fallback") = "");

    py::module_ fx_m = m.def_submodule("fx");
    fx_m.def("emit_particles", [](const Vec3& pos, i32 count, const Vec4& color) {
        auto& impl = PythonBackend::Impl::require_active();
        if (impl.host.renderer) {
            impl.host.renderer->spawn_particle_burst(pos, color, count);
        }
    });

    py::module_ log_m = m.def_submodule("log");
    log_m.def("info", [](const std::string& msg) { log_msg(LogLevel::Info, "[Python] " + msg); });
    log_m.def("warn", [](const std::string& msg) { log_msg(LogLevel::Warn, "[Python] " + msg); });
    log_m.def("error", [](const std::string& msg) { log_msg(LogLevel::Error, "[Python] " + msg); });
}

namespace tessel {

PythonBackend::PythonBackend() : impl_(std::make_unique<Impl>()) {}

PythonBackend::~PythonBackend() {
    shutdown();
}

bool PythonBackend::init(const ScriptHostContext& ctx) {
    shutdown();
    try {
        ensure_python_interpreter();
        impl_->host = ctx;
        impl_->eval_globals = impl_->make_instance_globals("<eval>");
        impl_->initialized = true;
        return true;
    } catch (const std::exception& ex) {
        impl_->record_error("PythonBackend::init", ex.what());
        return false;
    }
}

void PythonBackend::shutdown() {
    if (!impl_->initialized) return;
    for (auto& [_, inst] : impl_->instances) {
        impl_->release_instance_subs(inst);
        inst.globals.clear();
    }
    impl_->instances.clear();
    if (impl_->eval_globals.has_value()) {
        impl_->eval_globals->clear();
        impl_->eval_globals.reset();
    }
    if (g_active_py_impl == impl_.get()) {
        g_active_py_impl = nullptr;
    }
    impl_->initialized = false;
    impl_->active_instance_id = 0;
}

ScriptInstanceHandle PythonBackend::create_from_file(const std::string& path, u32 entity_id) {
    std::string source;
    if (!ScriptManager::read_text_file(path, source)) {
        impl_->record_error(path, "Failed to read Python script file");
        return {};
    }
    return create_from_string(source, path, entity_id);
}

ScriptInstanceHandle PythonBackend::create_from_string(const std::string& source,
                                                       const std::string& debug_name,
                                                       u32 entity_id) {
    if (!impl_->initialized) {
        impl_->record_error(debug_name, "PythonBackend is not initialized");
        return {};
    }

    const u64 id = impl_->next_instance_id++;
    PyInstance inst;
    inst.id = id;
    inst.entity_id = entity_id;
    inst.debug_name = debug_name;
    inst.globals = impl_->make_instance_globals(debug_name);

    auto [it, _] = impl_->instances.emplace(id, std::move(inst));
    py::dict globals = it->second.globals;
    if (!impl_->exec_in_globals(id, globals, source, debug_name)) {
        auto clean_it = impl_->instances.find(id);
        if (clean_it != impl_->instances.end()) {
            impl_->release_instance_subs(clean_it->second);
            impl_->instances.erase(clean_it);
        }
        return {};
    }
    return ScriptInstanceHandle{id, ScriptLanguage::Python};
}

void PythonBackend::destroy_instance(ScriptInstanceHandle handle) {
    if (!impl_->initialized || !handle.valid() || handle.language != ScriptLanguage::Python) return;
    auto it = impl_->instances.find(handle.id);
    if (it == impl_->instances.end()) return;
    impl_->release_instance_subs(it->second);
    // Drop C++'s dict reference without clearing in-place so a re-entrant
    // self-removal inside on_update() does not wipe the live frame's globals.
    impl_->instances.erase(it);
}

bool PythonBackend::reload_instance(ScriptInstanceHandle handle, const std::string& new_source) {
    if (!impl_->initialized || !handle.valid() || handle.language != ScriptLanguage::Python) return false;
    auto it = impl_->instances.find(handle.id);
    if (it == impl_->instances.end()) return false;

    const std::string dbg = it->second.debug_name;
    py::dict fresh_globals = impl_->make_instance_globals(dbg);
    py::dict old_globals = std::move(it->second.globals);
    std::vector<PyEventSub> old_subs = std::move(it->second.subscriptions);
    it->second.subscriptions.clear();
    it->second.globals = fresh_globals;

    if (!impl_->exec_in_globals(handle.id, fresh_globals, new_source, dbg)) {
        auto cur_it = impl_->instances.find(handle.id);
        if (cur_it != impl_->instances.end()) {
            impl_->release_instance_subs(cur_it->second);
            cur_it->second.globals = std::move(old_globals);
            cur_it->second.subscriptions = std::move(old_subs);
        } else {
            impl_->release_subs_vec(old_subs);
        }
        return false;
    }
    impl_->release_subs_vec(old_subs);
    return impl_->call_lifecycle(handle.id, "on_init", false, 0.0f);
}

bool PythonBackend::call_init(ScriptInstanceHandle handle) {
    if (!handle.valid() || handle.language != ScriptLanguage::Python) return false;
    return impl_->call_lifecycle(handle.id, "on_init", false, 0.0f);
}

bool PythonBackend::call_update(ScriptInstanceHandle handle, f32 dt) {
    if (!handle.valid() || handle.language != ScriptLanguage::Python) return false;
    return impl_->call_lifecycle(handle.id, "on_update", true, dt);
}

bool PythonBackend::call_draw(ScriptInstanceHandle handle, f32 dt) {
    if (!handle.valid() || handle.language != ScriptLanguage::Python) return false;
    return impl_->call_lifecycle(handle.id, "on_draw", true, dt);
}

bool PythonBackend::call_shutdown(ScriptInstanceHandle handle) {
    if (!handle.valid() || handle.language != ScriptLanguage::Python) return false;
    return impl_->call_lifecycle(handle.id, "on_shutdown", false, 0.0f);
}

bool PythonBackend::eval(const std::string& code, std::string* output) {
    if (!impl_->initialized) {
        if (output) *output = "PythonBackend is not initialized";
        return false;
    }

    try {
        Impl::ActiveScope scope(impl_.get(), 0);
        py::object builtins = py::module_::import("builtins");
        py::object compile = builtins.attr("compile");
        py::object py_eval = builtins.attr("eval");
        py::object py_exec = builtins.attr("exec");

        bool is_expr = true;
        py::object code_obj;
        try {
            code_obj = compile(code, "<eval>", "eval");
        } catch (const py::error_already_set& syn) {
            if (!syn.matches(PyExc_SyntaxError)) {
                throw;
            }
            is_expr = false;
            code_obj = compile(code, "<eval>", "exec");
        }

        if (is_expr) {
            py::object res = py_eval(code_obj, *impl_->eval_globals);
            if (output) {
                *output = res.is_none() ? "" : py::str(res).cast<std::string>();
            }
        } else {
            py_exec(code_obj, *impl_->eval_globals);
            if (output) output->clear();
        }
        return true;
    } catch (const py::error_already_set& ex) {
        impl_->record_error("eval", ex.what());
        if (output && impl_->error) *output = impl_->error->message;
        return false;
    } catch (const std::exception& ex) {
        impl_->record_error("eval", ex.what());
        if (output) *output = ex.what();
        return false;
    }
}

const std::optional<ScriptError>& PythonBackend::last_error() const {
    return impl_->error;
}

void PythonBackend::clear_error() {
    impl_->error.reset();
}

} // namespace tessel

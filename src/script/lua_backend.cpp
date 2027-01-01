#include "tessel/script/lua_backend.hpp"
#include "tessel/core/ecs.hpp"
#include "tessel/core/event_bus.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/render/deferred_renderer.hpp"
#include "tessel/script/script_component.hpp"
#include "tessel/script/script_manager.hpp"

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

#include <cmath>
#include <cstring>
#include <limits>
#include <new>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace tessel {

namespace {

constexpr const char* MT_VEC2 = "tessel.Vec2";
constexpr const char* MT_VEC3 = "tessel.Vec3";
constexpr const char* MT_VEC4 = "tessel.Vec4";
constexpr const char* MT_ENTITY = "tessel.Entity";
constexpr const char* MT_COMPONENT = "tessel.Component";
constexpr const char* REG_IMPL_KEY = "tessel.LuaBackendImpl";
constexpr const char* REG_SANDBOX_KEY = "tessel.SandboxEnv";
constexpr const char* REG_TRACEBACK_KEY = "tessel.TracebackFn";

// Matching GLFW key codes so scripts & headless tests work without GLFW headers.
constexpr i32 KEY_SPACE = 32;
constexpr i32 KEY_A = 65;
constexpr i32 KEY_D = 68;
constexpr i32 KEY_E = 69;
constexpr i32 KEY_Q = 81;
constexpr i32 KEY_R = 82;
constexpr i32 KEY_S = 83;
constexpr i32 KEY_W = 87;
constexpr i32 KEY_ESCAPE = 256;
constexpr i32 KEY_RIGHT = 262;
constexpr i32 KEY_LEFT = 263;
constexpr i32 KEY_DOWN = 264;
constexpr i32 KEY_UP = 265;

struct LuaEntityRef {
    u32 entity_id = 0;
};

struct LuaComponentRef {
    u32 entity_id = 0;
    std::string type_name;
};

struct LuaEventSub {
    int lua_ref = LUA_NOREF;
    EventBus::Subscription sub;
};

struct LuaInstance {
    u64 id = 0;
    u32 entity_id = 0;
    std::string debug_name;
    int env_ref = LUA_NOREF;
    std::vector<LuaEventSub> subscriptions;
};

} // namespace

struct LuaBackend::Impl {
    lua_State* L = nullptr;
    ScriptHostContext host{};
    u64 next_instance_id = 1;
    u64 active_instance_id = 0;
    u32 call_depth = 0;
    int eval_env_ref = LUA_NOREF;
    u32 max_instructions = 2000000;
    std::unordered_map<u64, LuaInstance> instances;
    std::optional<ScriptError> error;

    static Impl* from_state(lua_State* state) {
        lua_getfield(state, LUA_REGISTRYINDEX, REG_IMPL_KEY);
        auto* self = static_cast<Impl*>(lua_touserdata(state, -1));
        lua_pop(state, 1);
        return self;
    }

    static void timeout_hook(lua_State* state, lua_Debug* /*ar*/) {
        luaL_error(state, "Script execution aborted: instruction limit exceeded");
    }

    void arm_hook() {
        if (L && max_instructions > 0) {
            lua_sethook(L, timeout_hook, LUA_MASKCOUNT, static_cast<int>(max_instructions));
        }
    }

    void disarm_hook() {
        if (L) {
            lua_sethook(L, nullptr, 0, 0);
        }
    }

    void record_error(const std::string& script_name, const std::string& message) {
        ScriptError err;
        err.script_name = script_name;
        err.message = message;
        // Best-effort line extraction from Lua "<name>:<line>: <msg>" format
        const auto first_colon = message.find(':');
        if (first_colon != std::string::npos) {
            const auto second_colon = message.find(':', first_colon + 1);
            if (second_colon != std::string::npos) {
                const std::string line_str = message.substr(first_colon + 1, second_colon - first_colon - 1);
                char* endp = nullptr;
                const long parsed = std::strtol(line_str.c_str(), &endp, 10);
                if (endp && *endp == '\0' && parsed > 0) {
                    err.line = static_cast<int>(parsed);
                }
            }
        }
        error = err;
        log_msg(LogLevel::Error, "[Lua] " + script_name + ": " + message);
    }

    void release_subs_vec(std::vector<LuaEventSub>& subs) {
        for (auto& s : subs) {
            s.sub.reset();
            if (L && s.lua_ref != LUA_NOREF) {
                luaL_unref(L, LUA_REGISTRYINDEX, s.lua_ref);
                s.lua_ref = LUA_NOREF;
            }
        }
        subs.clear();
    }

    void release_instance_subs(LuaInstance& inst) {
        release_subs_vec(inst.subscriptions);
    }

    bool protected_call(int nargs, int nresults, const std::string& debug_name) {
        lua_getfield(L, LUA_REGISTRYINDEX, REG_TRACEBACK_KEY);
        const int errfunc_idx = lua_gettop(L) - nargs - 1;
        lua_insert(L, errfunc_idx);

        ++call_depth;
        arm_hook();
        const int status = lua_pcall(L, nargs, nresults, errfunc_idx);
        if (--call_depth == 0) {
            disarm_hook();
        } else {
            arm_hook();
        }

        lua_remove(L, errfunc_idx);
        if (status != LUA_OK) {
            const char* msg = lua_tostring(L, -1);
            record_error(debug_name, msg ? msg : "unknown Lua error");
            lua_pop(L, 1);
            return false;
        }
        return true;
    }

    bool compile_and_run_in_env(u64 inst_id, int env_ref, const std::string& debug_name, const std::string& source) {
        const std::string chunk_name = "@" + debug_name;
        const int load_status = luaL_loadbuffer(L, source.data(), source.size(), chunk_name.c_str());
        if (load_status != LUA_OK) {
            const char* msg = lua_tostring(L, -1);
            record_error(debug_name, msg ? msg : "Lua syntax error");
            lua_pop(L, 1);
            return false;
        }

        // Bind _ENV (upvalue #1 of a Lua 5.4 chunk) to this instance's isolated table
        lua_rawgeti(L, LUA_REGISTRYINDEX, env_ref);
        lua_setupvalue(L, -2, 1);

        const u64 prev_active = active_instance_id;
        active_instance_id = inst_id;
        const bool ok = protected_call(0, 0, debug_name);
        active_instance_id = prev_active;
        return ok;
    }

    int make_instance_env() {
        lua_newtable(L);                     // env
        lua_newtable(L);                     // metatable
        lua_getfield(L, LUA_REGISTRYINDEX, REG_SANDBOX_KEY);
        lua_setfield(L, -2, "__index");      // mt.__index = sandbox_globals
        lua_setmetatable(L, -2);
        return luaL_ref(L, LUA_REGISTRYINDEX);
    }

    bool call_lifecycle_fn(u64 id, const char* fn_name, bool pass_dt, f32 dt) {
        auto it = instances.find(id);
        if (it == instances.end() || !L) return false;
        const u64 inst_id = it->second.id;
        const u32 entity_id = it->second.entity_id;
        const std::string debug_name = it->second.debug_name;
        const int env_ref = it->second.env_ref;

        lua_rawgeti(L, LUA_REGISTRYINDEX, env_ref);
        lua_getfield(L, -1, fn_name);
        lua_remove(L, -2); // remove env

        if (!lua_isfunction(L, -1)) {
            lua_pop(L, 1);
            return true; // Lifecycle callback is optional
        }

        push_entity_ref(L, entity_id);
        int nargs = 1;
        if (pass_dt) {
            lua_pushnumber(L, static_cast<lua_Number>(dt));
            ++nargs;
        }

        const u64 prev_active = active_instance_id;
        active_instance_id = inst_id;
        const bool ok = protected_call(nargs, 0, debug_name);
        active_instance_id = prev_active;
        return ok;
    }

    // --- Push/Check helpers ---
    static Vec2* push_vec2(lua_State* state, const Vec2& v) {
        auto* p = static_cast<Vec2*>(lua_newuserdata(state, sizeof(Vec2)));
        *p = v;
        luaL_setmetatable(state, MT_VEC2);
        return p;
    }

    static Vec3* push_vec3(lua_State* state, const Vec3& v) {
        auto* p = static_cast<Vec3*>(lua_newuserdata(state, sizeof(Vec3)));
        *p = v;
        luaL_setmetatable(state, MT_VEC3);
        return p;
    }

    static Vec4* push_vec4(lua_State* state, const Vec4& v) {
        auto* p = static_cast<Vec4*>(lua_newuserdata(state, sizeof(Vec4)));
        *p = v;
        luaL_setmetatable(state, MT_VEC4);
        return p;
    }

    static void push_entity_ref(lua_State* state, u32 entity_id) {
        auto* ref = static_cast<LuaEntityRef*>(lua_newuserdata(state, sizeof(LuaEntityRef)));
        ref->entity_id = entity_id;
        luaL_setmetatable(state, MT_ENTITY);
    }

    static void push_component_ref(lua_State* state, u32 entity_id, const std::string& type_name) {
        void* mem = lua_newuserdata(state, sizeof(LuaComponentRef));
        new (mem) LuaComponentRef{entity_id, type_name};
        luaL_setmetatable(state, MT_COMPONENT);
    }

    static void push_field_value(lua_State* state, const FieldValue& val, const FieldInfo* field = nullptr) {
        if (std::holds_alternative<std::monostate>(val)) {
            lua_pushnil(state);
        } else if (const auto* b = std::get_if<bool>(&val)) {
            lua_pushboolean(state, *b ? 1 : 0);
        } else if (const auto* i = std::get_if<i32>(&val)) {
            if (field && field->type == FieldType::Enum) {
                if (const EnumInfo* einfo = TypeRegistry::instance().find_enum(field->attrs.enum_type)) {
                    if (const std::string* name = einfo->name_of(*i)) {
                        lua_pushlstring(state, name->data(), name->size());
                        return;
                    }
                }
            }
            lua_pushinteger(state, static_cast<lua_Integer>(*i));
        } else if (const auto* u = std::get_if<u32>(&val)) {
            lua_pushinteger(state, static_cast<lua_Integer>(*u));
        } else if (const auto* f = std::get_if<f32>(&val)) {
            lua_pushnumber(state, static_cast<lua_Number>(*f));
        } else if (const auto* d = std::get_if<f64>(&val)) {
            lua_pushnumber(state, static_cast<lua_Number>(*d));
        } else if (const auto* s = std::get_if<std::string>(&val)) {
            lua_pushlstring(state, s->data(), s->size());
        } else if (const auto* v2 = std::get_if<Vec2>(&val)) {
            push_vec2(state, *v2);
        } else if (const auto* v3 = std::get_if<Vec3>(&val)) {
            push_vec3(state, *v3);
        } else if (const auto* v4 = std::get_if<Vec4>(&val)) {
            push_vec4(state, *v4);
        } else if (const auto* q = std::get_if<Quat>(&val)) {
            push_vec4(state, Vec4{q->x, q->y, q->z, q->w});
        } else if (const auto* m = std::get_if<Mat4>(&val)) {
            lua_createtable(state, 16, 0);
            for (int c = 0; c < 4; ++c) {
                for (int r = 0; r < 4; ++r) {
                    lua_pushnumber(state, static_cast<lua_Number>((*m)[c][r]));
                    lua_rawseti(state, -2, c * 4 + r + 1);
                }
            }
        } else if (const auto* sid = std::get_if<StringId>(&val)) {
            const std::string resolved = StringInterner::instance().resolve(*sid);
            lua_pushlstring(state, resolved.data(), resolved.size());
        } else if (const auto* eid = std::get_if<EntityId>(&val)) {
            lua_pushinteger(state, static_cast<lua_Integer>(eid->value));
        } else {
            lua_pushnil(state);
        }
    }

    static bool lua_to_field_value(lua_State* state, int idx, FieldType expected,
                                   const FieldInfo* field, FieldValue& out, std::string& err) {
        const int type = lua_type(state, idx);
        switch (expected) {
            case FieldType::Bool:
                if (type != LUA_TBOOLEAN) { err = "expected boolean"; return false; }
                out = lua_toboolean(state, idx) != 0;
                return true;
            case FieldType::Int:
                if (type != LUA_TNUMBER) { err = "expected integer"; return false; }
                {
                    const lua_Number n = lua_tonumber(state, idx);
                    if (!std::isfinite(n) ||
                        n < static_cast<lua_Number>(std::numeric_limits<i32>::min()) ||
                        n > static_cast<lua_Number>(std::numeric_limits<i32>::max())) {
                        err = "integer out of range";
                        return false;
                    }
                    out = static_cast<i32>(n);
                    return true;
                }
            case FieldType::UInt:
                if (type != LUA_TNUMBER) { err = "expected unsigned integer"; return false; }
                {
                    const lua_Number n = lua_tonumber(state, idx);
                    if (!std::isfinite(n) || n < 0.0 ||
                        n > static_cast<lua_Number>(std::numeric_limits<u32>::max())) {
                        err = "expected unsigned integer in [0, UINT32_MAX]";
                        return false;
                    }
                    out = static_cast<u32>(n);
                    return true;
                }
            case FieldType::Float:
                if (type != LUA_TNUMBER) { err = "expected number"; return false; }
                {
                    const lua_Number n = lua_tonumber(state, idx);
                    if (!std::isfinite(n) ||
                        std::abs(n) > static_cast<lua_Number>(std::numeric_limits<f32>::max())) {
                        err = "float out of range or non-finite";
                        return false;
                    }
                    out = static_cast<f32>(n);
                    return true;
                }
            case FieldType::Double:
                if (type != LUA_TNUMBER) { err = "expected number"; return false; }
                {
                    const lua_Number n = lua_tonumber(state, idx);
                    if (!std::isfinite(n)) { err = "double must be finite"; return false; }
                    out = static_cast<f64>(n);
                    return true;
                }
            case FieldType::String:
                if (type != LUA_TSTRING) { err = "expected string"; return false; }
                {
                    std::size_t len = 0;
                    const char* s = lua_tolstring(state, idx, &len);
                    out = std::string(s, len);
                    return true;
                }
            case FieldType::Vec2:
                if (auto* v = static_cast<Vec2*>(luaL_testudata(state, idx, MT_VEC2))) {
                    out = *v;
                    return true;
                }
                err = "expected Vec2";
                return false;
            case FieldType::Vec3:
                if (auto* v = static_cast<Vec3*>(luaL_testudata(state, idx, MT_VEC3))) {
                    out = *v;
                    return true;
                }
                err = "expected Vec3";
                return false;
            case FieldType::Vec4:
                if (auto* v = static_cast<Vec4*>(luaL_testudata(state, idx, MT_VEC4))) {
                    out = *v;
                    return true;
                }
                err = "expected Vec4";
                return false;
            case FieldType::Quat:
                if (auto* v = static_cast<Vec4*>(luaL_testudata(state, idx, MT_VEC4))) {
                    out = Quat(v->w, v->x, v->y, v->z);
                    return true;
                }
                err = "expected Vec4/Quat";
                return false;
            case FieldType::StringId:
                if (type == LUA_TSTRING) {
                    std::size_t len = 0;
                    const char* s = lua_tolstring(state, idx, &len);
                    out = StringId(std::string_view(s, len));
                    return true;
                }
                err = "expected string";
                return false;
            case FieldType::EntityId:
                if (type == LUA_TNUMBER) {
                    const lua_Number n = lua_tonumber(state, idx);
                    if (!std::isfinite(n) || n < 0.0 ||
                        n > static_cast<lua_Number>(std::numeric_limits<u32>::max())) {
                        err = "expected valid non-negative entity id";
                        return false;
                    }
                    out = EntityId{static_cast<u32>(n)};
                    return true;
                }
                if (auto* e = static_cast<LuaEntityRef*>(luaL_testudata(state, idx, MT_ENTITY))) {
                    out = EntityId{e->entity_id};
                    return true;
                }
                err = "expected entity id or Entity";
                return false;
            case FieldType::Enum:
                if (type == LUA_TNUMBER) {
                    const lua_Number n = lua_tonumber(state, idx);
                    if (!std::isfinite(n) ||
                        n < static_cast<lua_Number>(std::numeric_limits<i32>::min()) ||
                        n > static_cast<lua_Number>(std::numeric_limits<i32>::max())) {
                        err = "enum integer out of range";
                        return false;
                    }
                    out = static_cast<i32>(n);
                    return true;
                }
                if (type == LUA_TSTRING && field) {
                    const char* name = lua_tostring(state, idx);
                    if (const EnumInfo* einfo = TypeRegistry::instance().find_enum(field->attrs.enum_type)) {
                        if (auto v = einfo->value_of(name)) {
                            out = *v;
                            return true;
                        }
                    }
                    err = std::string("unknown enum value '") + (name ? name : "") + "'";
                    return false;
                }
                err = "expected enum name or integer";
                return false;
            case FieldType::Void:
            case FieldType::Mat4:
                err = "unsupported argument type";
                return false;
        }
        return false;
    }

    static Entity* resolve_entity(lua_State* state, u32 entity_id) {
        Impl* self = from_state(state);
        if (!self || !self->host.world) {
            luaL_error(state, "World is no longer available");
            return nullptr;
        }
        Entity* e = self->host.world->find_by_id(entity_id);
        if (!e) {
            luaL_error(state, "Attempt to access destroyed entity #%d", static_cast<int>(entity_id));
            return nullptr;
        }
        return e;
    }

    static Component* resolve_component(lua_State* state, const LuaComponentRef& ref) {
        Entity* e = resolve_entity(state, ref.entity_id);
        Component* c = e->get_component_by_name(ref.type_name);
        if (!c) {
            luaL_error(state, "Component '%s' no longer exists on entity #%d",
                       ref.type_name.c_str(), static_cast<int>(ref.entity_id));
            return nullptr;
        }
        return c;
    }

    // --- Vec2 / Vec3 / Vec4 bindings ---
    static void register_vec_types(lua_State* state, int sandbox_idx) {
        // Vec2
        luaL_newmetatable(state, MT_VEC2);
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* v = static_cast<Vec2*>(luaL_checkudata(L, 1, MT_VEC2));
            const char* k = luaL_checkstring(L, 2);
            if (std::strcmp(k, "x") == 0) { lua_pushnumber(L, v->x); return 1; }
            if (std::strcmp(k, "y") == 0) { lua_pushnumber(L, v->y); return 1; }
            if (std::strcmp(k, "length") == 0) {
                lua_pushcfunction(L, [](lua_State* Ls) -> int {
                    auto* a = static_cast<Vec2*>(luaL_checkudata(Ls, 1, MT_VEC2));
                    lua_pushnumber(Ls, glm::length(*a));
                    return 1;
                });
                return 1;
            }
            if (std::strcmp(k, "normalize") == 0) {
                lua_pushcfunction(L, [](lua_State* Ls) -> int {
                    auto* a = static_cast<Vec2*>(luaL_checkudata(Ls, 1, MT_VEC2));
                    const f32 len = glm::length(*a);
                    push_vec2(Ls, len > 1e-6f ? (*a / len) : Vec2{0.0f});
                    return 1;
                });
                return 1;
            }
            if (std::strcmp(k, "dot") == 0) {
                lua_pushcfunction(L, [](lua_State* Ls) -> int {
                    auto* a = static_cast<Vec2*>(luaL_checkudata(Ls, 1, MT_VEC2));
                    auto* b = static_cast<Vec2*>(luaL_checkudata(Ls, 2, MT_VEC2));
                    lua_pushnumber(Ls, glm::dot(*a, *b));
                    return 1;
                });
                return 1;
            }
            return 0;
        });
        lua_setfield(state, -2, "__index");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec2*>(luaL_checkudata(L, 1, MT_VEC2));
            auto* b = static_cast<Vec2*>(luaL_checkudata(L, 2, MT_VEC2));
            push_vec2(L, *a + *b);
            return 1;
        });
        lua_setfield(state, -2, "__add");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec2*>(luaL_checkudata(L, 1, MT_VEC2));
            auto* b = static_cast<Vec2*>(luaL_checkudata(L, 2, MT_VEC2));
            push_vec2(L, *a - *b);
            return 1;
        });
        lua_setfield(state, -2, "__sub");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            if (auto* a = static_cast<Vec2*>(luaL_testudata(L, 1, MT_VEC2))) {
                const f32 s = static_cast<f32>(luaL_checknumber(L, 2));
                push_vec2(L, *a * s);
            } else {
                const f32 s = static_cast<f32>(luaL_checknumber(L, 1));
                auto* b = static_cast<Vec2*>(luaL_checkudata(L, 2, MT_VEC2));
                push_vec2(L, *b * s);
            }
            return 1;
        });
        lua_setfield(state, -2, "__mul");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec2*>(luaL_checkudata(L, 1, MT_VEC2));
            const f32 s = static_cast<f32>(luaL_checknumber(L, 2));
            if (s == 0.0f || !std::isfinite(s)) {
                return luaL_error(L, "Division by zero or non-finite scalar");
            }
            push_vec2(L, *a / s);
            return 1;
        });
        lua_setfield(state, -2, "__div");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec2*>(luaL_checkudata(L, 1, MT_VEC2));
            push_vec2(L, -(*a));
            return 1;
        });
        lua_setfield(state, -2, "__unm");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec2*>(luaL_checkudata(L, 1, MT_VEC2));
            auto* b = static_cast<Vec2*>(luaL_checkudata(L, 2, MT_VEC2));
            lua_pushboolean(L, *a == *b);
            return 1;
        });
        lua_setfield(state, -2, "__eq");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec2*>(luaL_checkudata(L, 1, MT_VEC2));
            std::ostringstream oss;
            oss << "Vec2(" << a->x << ", " << a->y << ")";
            lua_pushstring(L, oss.str().c_str());
            return 1;
        });
        lua_setfield(state, -2, "__tostring");
        lua_pop(state, 1);

        // Vec3
        luaL_newmetatable(state, MT_VEC3);
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* v = static_cast<Vec3*>(luaL_checkudata(L, 1, MT_VEC3));
            const char* k = luaL_checkstring(L, 2);
            if (std::strcmp(k, "x") == 0) { lua_pushnumber(L, v->x); return 1; }
            if (std::strcmp(k, "y") == 0) { lua_pushnumber(L, v->y); return 1; }
            if (std::strcmp(k, "z") == 0) { lua_pushnumber(L, v->z); return 1; }
            if (std::strcmp(k, "length") == 0) {
                lua_pushcfunction(L, [](lua_State* Ls) -> int {
                    auto* a = static_cast<Vec3*>(luaL_checkudata(Ls, 1, MT_VEC3));
                    lua_pushnumber(Ls, glm::length(*a));
                    return 1;
                });
                return 1;
            }
            if (std::strcmp(k, "normalize") == 0) {
                lua_pushcfunction(L, [](lua_State* Ls) -> int {
                    auto* a = static_cast<Vec3*>(luaL_checkudata(Ls, 1, MT_VEC3));
                    const f32 len = glm::length(*a);
                    push_vec3(Ls, len > 1e-6f ? (*a / len) : Vec3{0.0f});
                    return 1;
                });
                return 1;
            }
            if (std::strcmp(k, "dot") == 0) {
                lua_pushcfunction(L, [](lua_State* Ls) -> int {
                    auto* a = static_cast<Vec3*>(luaL_checkudata(Ls, 1, MT_VEC3));
                    auto* b = static_cast<Vec3*>(luaL_checkudata(Ls, 2, MT_VEC3));
                    lua_pushnumber(Ls, glm::dot(*a, *b));
                    return 1;
                });
                return 1;
            }
            return 0;
        });
        lua_setfield(state, -2, "__index");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec3*>(luaL_checkudata(L, 1, MT_VEC3));
            auto* b = static_cast<Vec3*>(luaL_checkudata(L, 2, MT_VEC3));
            push_vec3(L, *a + *b);
            return 1;
        });
        lua_setfield(state, -2, "__add");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec3*>(luaL_checkudata(L, 1, MT_VEC3));
            auto* b = static_cast<Vec3*>(luaL_checkudata(L, 2, MT_VEC3));
            push_vec3(L, *a - *b);
            return 1;
        });
        lua_setfield(state, -2, "__sub");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            if (auto* a = static_cast<Vec3*>(luaL_testudata(L, 1, MT_VEC3))) {
                const f32 s = static_cast<f32>(luaL_checknumber(L, 2));
                push_vec3(L, *a * s);
            } else {
                const f32 s = static_cast<f32>(luaL_checknumber(L, 1));
                auto* b = static_cast<Vec3*>(luaL_checkudata(L, 2, MT_VEC3));
                push_vec3(L, *b * s);
            }
            return 1;
        });
        lua_setfield(state, -2, "__mul");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec3*>(luaL_checkudata(L, 1, MT_VEC3));
            const f32 s = static_cast<f32>(luaL_checknumber(L, 2));
            if (s == 0.0f || !std::isfinite(s)) {
                return luaL_error(L, "Division by zero or non-finite scalar");
            }
            push_vec3(L, *a / s);
            return 1;
        });
        lua_setfield(state, -2, "__div");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec3*>(luaL_checkudata(L, 1, MT_VEC3));
            push_vec3(L, -(*a));
            return 1;
        });
        lua_setfield(state, -2, "__unm");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec3*>(luaL_checkudata(L, 1, MT_VEC3));
            auto* b = static_cast<Vec3*>(luaL_checkudata(L, 2, MT_VEC3));
            lua_pushboolean(L, *a == *b);
            return 1;
        });
        lua_setfield(state, -2, "__eq");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec3*>(luaL_checkudata(L, 1, MT_VEC3));
            std::ostringstream oss;
            oss << "Vec3(" << a->x << ", " << a->y << ", " << a->z << ")";
            lua_pushstring(L, oss.str().c_str());
            return 1;
        });
        lua_setfield(state, -2, "__tostring");
        lua_pop(state, 1);

        // Vec4
        luaL_newmetatable(state, MT_VEC4);
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* v = static_cast<Vec4*>(luaL_checkudata(L, 1, MT_VEC4));
            const char* k = luaL_checkstring(L, 2);
            if (std::strcmp(k, "x") == 0) { lua_pushnumber(L, v->x); return 1; }
            if (std::strcmp(k, "y") == 0) { lua_pushnumber(L, v->y); return 1; }
            if (std::strcmp(k, "z") == 0) { lua_pushnumber(L, v->z); return 1; }
            if (std::strcmp(k, "w") == 0) { lua_pushnumber(L, v->w); return 1; }
            if (std::strcmp(k, "length") == 0) {
                lua_pushcfunction(L, [](lua_State* Ls) -> int {
                    auto* a = static_cast<Vec4*>(luaL_checkudata(Ls, 1, MT_VEC4));
                    lua_pushnumber(Ls, glm::length(*a));
                    return 1;
                });
                return 1;
            }
            if (std::strcmp(k, "normalize") == 0) {
                lua_pushcfunction(L, [](lua_State* Ls) -> int {
                    auto* a = static_cast<Vec4*>(luaL_checkudata(Ls, 1, MT_VEC4));
                    const f32 len = glm::length(*a);
                    push_vec4(Ls, len > 1e-6f ? (*a / len) : Vec4{0.0f});
                    return 1;
                });
                return 1;
            }
            if (std::strcmp(k, "dot") == 0) {
                lua_pushcfunction(L, [](lua_State* Ls) -> int {
                    auto* a = static_cast<Vec4*>(luaL_checkudata(Ls, 1, MT_VEC4));
                    auto* b = static_cast<Vec4*>(luaL_checkudata(Ls, 2, MT_VEC4));
                    lua_pushnumber(Ls, glm::dot(*a, *b));
                    return 1;
                });
                return 1;
            }
            return 0;
        });
        lua_setfield(state, -2, "__index");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec4*>(luaL_checkudata(L, 1, MT_VEC4));
            auto* b = static_cast<Vec4*>(luaL_checkudata(L, 2, MT_VEC4));
            push_vec4(L, *a + *b);
            return 1;
        });
        lua_setfield(state, -2, "__add");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec4*>(luaL_checkudata(L, 1, MT_VEC4));
            auto* b = static_cast<Vec4*>(luaL_checkudata(L, 2, MT_VEC4));
            push_vec4(L, *a - *b);
            return 1;
        });
        lua_setfield(state, -2, "__sub");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            if (auto* a = static_cast<Vec4*>(luaL_testudata(L, 1, MT_VEC4))) {
                const f32 s = static_cast<f32>(luaL_checknumber(L, 2));
                push_vec4(L, *a * s);
            } else {
                const f32 s = static_cast<f32>(luaL_checknumber(L, 1));
                auto* b = static_cast<Vec4*>(luaL_checkudata(L, 2, MT_VEC4));
                push_vec4(L, *b * s);
            }
            return 1;
        });
        lua_setfield(state, -2, "__mul");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec4*>(luaL_checkudata(L, 1, MT_VEC4));
            const f32 s = static_cast<f32>(luaL_checknumber(L, 2));
            if (s == 0.0f || !std::isfinite(s)) {
                return luaL_error(L, "Division by zero or non-finite scalar");
            }
            push_vec4(L, *a / s);
            return 1;
        });
        lua_setfield(state, -2, "__div");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec4*>(luaL_checkudata(L, 1, MT_VEC4));
            push_vec4(L, -(*a));
            return 1;
        });
        lua_setfield(state, -2, "__unm");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec4*>(luaL_checkudata(L, 1, MT_VEC4));
            auto* b = static_cast<Vec4*>(luaL_checkudata(L, 2, MT_VEC4));
            lua_pushboolean(L, *a == *b);
            return 1;
        });
        lua_setfield(state, -2, "__eq");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* a = static_cast<Vec4*>(luaL_checkudata(L, 1, MT_VEC4));
            std::ostringstream oss;
            oss << "Vec4(" << a->x << ", " << a->y << ", " << a->z << ", " << a->w << ")";
            lua_pushstring(L, oss.str().c_str());
            return 1;
        });
        lua_setfield(state, -2, "__tostring");
        lua_pop(state, 1);

        // Global constructors inside sandbox
        lua_pushcfunction(state, [](lua_State* L) -> int {
            const f32 x = static_cast<f32>(luaL_optnumber(L, 1, 0.0));
            const f32 y = static_cast<f32>(luaL_optnumber(L, 2, x));
            push_vec2(L, Vec2{x, y});
            return 1;
        });
        lua_setfield(state, sandbox_idx, "Vec2");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            const f32 x = static_cast<f32>(luaL_optnumber(L, 1, 0.0));
            const f32 y = static_cast<f32>(luaL_optnumber(L, 2, x));
            const f32 z = static_cast<f32>(luaL_optnumber(L, 3, (lua_gettop(L) >= 2) ? 0.0 : x));
            push_vec3(L, Vec3{x, y, z});
            return 1;
        });
        lua_setfield(state, sandbox_idx, "Vec3");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            const f32 x = static_cast<f32>(luaL_optnumber(L, 1, 0.0));
            const f32 y = static_cast<f32>(luaL_optnumber(L, 2, x));
            const f32 z = static_cast<f32>(luaL_optnumber(L, 3, (lua_gettop(L) >= 2) ? 0.0 : x));
            const f32 w = static_cast<f32>(luaL_optnumber(L, 4, 1.0));
            push_vec4(L, Vec4{x, y, z, w});
            return 1;
        });
        lua_setfield(state, sandbox_idx, "Vec4");
    }

    // --- Reflection-driven Component & Entity metatables ---
    static void register_entity_and_component_metatables(lua_State* state) {
        // Component metatable: 1 generic metatable drives ALL TypeRegistry types!
        luaL_newmetatable(state, MT_COMPONENT);
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* ref = static_cast<LuaComponentRef*>(luaL_checkudata(L, 1, MT_COMPONENT));
            ref->~LuaComponentRef();
            return 0;
        });
        lua_setfield(state, -2, "__gc");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* ref = static_cast<LuaComponentRef*>(luaL_checkudata(L, 1, MT_COMPONENT));
            const char* key = luaL_checkstring(L, 2);
            Component* comp = resolve_component(L, *ref);
            const TypeInfo* info = TypeRegistry::instance().find_type(ref->type_name);
            if (!info) {
                return luaL_error(L, "Type '%s' is not registered in TypeRegistry", ref->type_name.c_str());
            }

            if (const FieldInfo* field = info->find_field(key)) {
                push_field_value(L, field->getter(comp), field);
                return 1;
            }
            if (const MethodInfo* method = info->find_method(key)) {
                lua_pushlstring(L, ref->type_name.data(), ref->type_name.size());
                lua_pushlstring(L, method->name.data(), method->name.size());
                lua_pushcclosure(L, [](lua_State* Ls) -> int {
                    auto* crefs = static_cast<LuaComponentRef*>(luaL_checkudata(Ls, 1, MT_COMPONENT));
                    const char* tname = lua_tostring(Ls, lua_upvalueindex(1));
                    const char* mname = lua_tostring(Ls, lua_upvalueindex(2));
                    Component* c = resolve_component(Ls, *crefs);
                    const TypeInfo* tinfo = TypeRegistry::instance().find_type(tname);
                    if (!tinfo) return luaL_error(Ls, "Type '%s' not found", tname);
                    const MethodInfo* minfo = tinfo->find_method(mname);
                    if (!minfo) return luaL_error(Ls, "Method '%s' not found", mname);

                    const int argc = lua_gettop(Ls) - 1;
                    if (argc != static_cast<int>(minfo->param_types.size())) {
                        return luaL_error(Ls, "Method '%s:%s' expected %d argument(s), got %d",
                                          tname, mname, static_cast<int>(minfo->param_types.size()), argc);
                    }

                    std::vector<FieldValue> args;
                    args.reserve(static_cast<std::size_t>(argc));
                    for (int i = 0; i < argc; ++i) {
                        FieldValue fv;
                        std::string err;
                        if (!lua_to_field_value(Ls, i + 2, minfo->param_types[static_cast<std::size_t>(i)],
                                                nullptr, fv, err)) {
                            return luaL_error(Ls, "Method '%s:%s' arg %d: %s",
                                              tname, mname, i + 1, err.c_str());
                        }
                        args.push_back(std::move(fv));
                    }

                    std::string err;
                    auto ret = tinfo->invoke_method(c, mname, args, &err);
                    if (!ret.has_value()) {
                        return luaL_error(Ls, "Method '%s:%s' failed: %s", tname, mname, err.c_str());
                    }
                    push_field_value(Ls, *ret, nullptr);
                    return std::holds_alternative<std::monostate>(*ret) ? 0 : 1;
                }, 2);
                return 1;
            }
            lua_pushnil(L);
            return 1;
        });
        lua_setfield(state, -2, "__index");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* ref = static_cast<LuaComponentRef*>(luaL_checkudata(L, 1, MT_COMPONENT));
            const char* key = luaL_checkstring(L, 2);
            Component* comp = resolve_component(L, *ref);
            const TypeInfo* info = TypeRegistry::instance().find_type(ref->type_name);
            if (!info) {
                return luaL_error(L, "Type '%s' is not registered in TypeRegistry", ref->type_name.c_str());
            }
            const FieldInfo* field = info->find_field(key);
            if (!field) {
                return luaL_error(L, "Component '%s' has no field '%s'", ref->type_name.c_str(), key);
            }
            if (field->attrs.read_only) {
                return luaL_error(L, "Field '%s.%s' is read-only", ref->type_name.c_str(), key);
            }
            FieldValue val;
            std::string err;
            if (!lua_to_field_value(L, 3, field->type, field, val, err)) {
                return luaL_error(L, "Field '%s.%s': %s", ref->type_name.c_str(), key, err.c_str());
            }
            field->setter(comp, val);
            return 0;
        });
        lua_setfield(state, -2, "__newindex");
        lua_pop(state, 1);

        // Entity metatable
        luaL_newmetatable(state, MT_ENTITY);
        lua_newtable(state); // methods table
        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* ref = static_cast<LuaEntityRef*>(luaL_checkudata(L, 1, MT_ENTITY));
            Entity* e = resolve_entity(L, ref->entity_id);
            lua_pushinteger(L, static_cast<lua_Integer>(e->id()));
            return 1;
        });
        lua_setfield(state, -2, "id");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* ref = static_cast<LuaEntityRef*>(luaL_checkudata(L, 1, MT_ENTITY));
            Entity* e = resolve_entity(L, ref->entity_id);
            lua_pushstring(L, e->name().c_str());
            return 1;
        });
        lua_setfield(state, -2, "name");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* ref = static_cast<LuaEntityRef*>(luaL_checkudata(L, 1, MT_ENTITY));
            Entity* e = resolve_entity(L, ref->entity_id);
            lua_pushstring(L, e->tag().c_str());
            return 1;
        });
        lua_setfield(state, -2, "tag");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* ref = static_cast<LuaEntityRef*>(luaL_checkudata(L, 1, MT_ENTITY));
            Entity* e = resolve_entity(L, ref->entity_id);
            lua_pushboolean(L, e->active());
            return 1;
        });
        lua_setfield(state, -2, "active");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* ref = static_cast<LuaEntityRef*>(luaL_checkudata(L, 1, MT_ENTITY));
            Entity* e = resolve_entity(L, ref->entity_id);
            e->set_active(lua_toboolean(L, 2) != 0);
            return 0;
        });
        lua_setfield(state, -2, "set_active");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* ref = static_cast<LuaEntityRef*>(luaL_checkudata(L, 1, MT_ENTITY));
            const char* cname = luaL_checkstring(L, 2);
            Entity* e = resolve_entity(L, ref->entity_id);
            if (!e->get_component_by_name(cname)) {
                lua_pushnil(L);
                return 1;
            }
            push_component_ref(L, e->id(), cname);
            return 1;
        });
        lua_setfield(state, -2, "get_component");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* ref = static_cast<LuaEntityRef*>(luaL_checkudata(L, 1, MT_ENTITY));
            const char* cname = luaL_checkstring(L, 2);
            Entity* e = resolve_entity(L, ref->entity_id);
            lua_pushboolean(L, e->get_component_by_name(cname) != nullptr);
            return 1;
        });
        lua_setfield(state, -2, "has_component");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* ref = static_cast<LuaEntityRef*>(luaL_checkudata(L, 1, MT_ENTITY));
            const char* cname = luaL_checkstring(L, 2);
            Entity* e = resolve_entity(L, ref->entity_id);
            Impl* self = from_state(L);
            const TypeInfo* info = TypeRegistry::instance().find_type(cname);
            if (!info || !info->factory.is_valid()) {
                return luaL_error(L, "Component type '%s' has no registered factory", cname);
            }
            ComponentContext empty_ctx;
            ComponentContext* ctx = self->host.comp_ctx ? self->host.comp_ctx : &empty_ctx;
            if (!info->factory.add_to_entity(*e, *ctx)) {
                lua_pushnil(L);
                return 1;
            }
            push_component_ref(L, e->id(), cname);
            return 1;
        });
        lua_setfield(state, -2, "add_component");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* ref = static_cast<LuaEntityRef*>(luaL_checkudata(L, 1, MT_ENTITY));
            const char* cname = luaL_checkstring(L, 2);
            Entity* e = resolve_entity(L, ref->entity_id);
            const TypeInfo* info = TypeRegistry::instance().find_type(cname);
            if (!info || !info->factory.remove_from_entity) {
                lua_pushboolean(L, 0);
                return 1;
            }
            lua_pushboolean(L, info->factory.remove_from_entity(*e));
            return 1;
        });
        lua_setfield(state, -2, "remove_component");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            auto* ref = static_cast<LuaEntityRef*>(luaL_checkudata(L, 1, MT_ENTITY));
            const char* path = luaL_checkstring(L, 2);
            Entity* e = resolve_entity(L, ref->entity_id);
            Impl* self = from_state(L);
            if (!self->host.scripts) {
                return luaL_error(L, "ScriptManager is not available");
            }
            auto* sc = e->add_component<ScriptComponent>(self->host.scripts);
            sc->script_path = path;
            sc->language = ScriptManager::detect_language(path);
            sc->on_init();
            push_component_ref(L, e->id(), "ScriptComponent");
            return 1;
        });
        lua_setfield(state, -2, "attach_script");

        lua_setfield(state, -2, "__index");
        lua_pop(state, 1);
    }

    // --- tessel global module ---
    static void register_tessel_module(lua_State* state, int sandbox_idx) {
        lua_newtable(state); // tessel

        // tessel.world
        lua_newtable(state);
        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            const char* name = luaL_checkstring(L, 1);
            const char* tag = luaL_optstring(L, 2, "");
            if (!self->host.world) return luaL_error(L, "World not available");
            Entity* e = self->host.world->create_entity(name, tag);
            push_entity_ref(L, e->id());
            return 1;
        });
        lua_setfield(state, -2, "create_entity");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            const char* name = luaL_checkstring(L, 1);
            if (!self->host.world) return luaL_error(L, "World not available");
            Entity* e = self->host.world->find_by_name(name);
            if (!e) { lua_pushnil(L); return 1; }
            push_entity_ref(L, e->id());
            return 1;
        });
        lua_setfield(state, -2, "find_by_name");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            const lua_Number raw_id = luaL_checknumber(L, 1);
            if (!std::isfinite(raw_id) || raw_id < 0.0 ||
                raw_id > static_cast<lua_Number>(std::numeric_limits<u32>::max())) {
                return luaL_error(L, "find_by_id: invalid entity id");
            }
            if (!self->host.world) return luaL_error(L, "World not available");
            Entity* e = self->host.world->find_by_id(static_cast<u32>(raw_id));
            if (!e) { lua_pushnil(L); return 1; }
            push_entity_ref(L, e->id());
            return 1;
        });
        lua_setfield(state, -2, "find_by_id");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            const char* tag = luaL_checkstring(L, 1);
            if (!self->host.world) return luaL_error(L, "World not available");
            const auto found = self->host.world->find_by_tag(tag);
            lua_createtable(L, static_cast<int>(found.size()), 0);
            for (std::size_t i = 0; i < found.size(); ++i) {
                push_entity_ref(L, found[i]->id());
                lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
            }
            return 1;
        });
        lua_setfield(state, -2, "find_by_tag");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            if (!self->host.world) return luaL_error(L, "World not available");
            const lua_Number raw_id = luaL_checknumber(L, 1);
            if (!std::isfinite(raw_id) || raw_id < 0.0 ||
                raw_id > static_cast<lua_Number>(std::numeric_limits<u32>::max())) {
                return luaL_error(L, "destroy_entity: invalid entity id");
            }
            self->host.world->destroy_entity(static_cast<u32>(raw_id));
            return 0;
        });
        lua_setfield(state, -2, "destroy_entity");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            lua_pushinteger(L, self->host.world ? static_cast<lua_Integer>(self->host.world->entities().size()) : 0);
            return 1;
        });
        lua_setfield(state, -2, "entity_count");
        lua_setfield(state, -2, "world");

        // tessel.input
        lua_newtable(state);
        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            const i32 key = static_cast<i32>(luaL_checkinteger(L, 1));
            lua_pushboolean(L, self->host.input && self->host.input->is_key_down(key));
            return 1;
        });
        lua_setfield(state, -2, "is_key_down");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            const i32 key = static_cast<i32>(luaL_checkinteger(L, 1));
            lua_pushboolean(L, self->host.input && self->host.input->is_key_triggered(key));
            return 1;
        });
        lua_setfield(state, -2, "is_key_triggered");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            push_vec2(L, self->host.input ? self->host.input->mouse_pos() : Vec2{0.0f});
            return 1;
        });
        lua_setfield(state, -2, "mouse_pos");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            const bool captured = self->host.ui_captures_keyboard && *self->host.ui_captures_keyboard;
            lua_pushboolean(L, captured);
            return 1;
        });
        lua_setfield(state, -2, "ui_captures_keyboard");
        lua_setfield(state, -2, "input");

        // tessel.Key
        lua_newtable(state);
        auto set_key = [state](const char* name, i32 code) {
            lua_pushinteger(state, code);
            lua_setfield(state, -2, name);
        };
        set_key("Space", KEY_SPACE);
        set_key("W", KEY_W);
        set_key("A", KEY_A);
        set_key("S", KEY_S);
        set_key("D", KEY_D);
        set_key("Q", KEY_Q);
        set_key("E", KEY_E);
        set_key("R", KEY_R);
        set_key("Escape", KEY_ESCAPE);
        set_key("Up", KEY_UP);
        set_key("Down", KEY_DOWN);
        set_key("Left", KEY_LEFT);
        set_key("Right", KEY_RIGHT);
        lua_setfield(state, -2, "Key");

        // tessel.events
        lua_newtable(state);
        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            if (!self->host.events) return 0;
            ScriptEvent ev;
            ev.name = luaL_checkstring(L, 1);
            ev.number_value = static_cast<f64>(luaL_optnumber(L, 2, 0.0));
            ev.string_value = luaL_optstring(L, 3, "");
            self->host.events->publish(ev);
            return 0;
        });
        lua_setfield(state, -2, "emit");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            if (!self->host.events) return 0;
            const std::string event_name = luaL_checkstring(L, 1);
            luaL_checktype(L, 2, LUA_TFUNCTION);

            auto it = self->instances.find(self->active_instance_id);
            if (it == self->instances.end()) {
                return luaL_error(L, "tessel.events.on must be called from a script instance");
            }
            lua_pushvalue(L, 2);
            const int fn_ref = luaL_ref(L, LUA_REGISTRYINDEX);
            lua_State* main_L = self->L;
            const u64 inst_id = it->second.id;
            const std::string dbg = it->second.debug_name;

            auto sub = self->host.events->subscribe<ScriptEvent>(
                [self, main_L, event_name, fn_ref, inst_id, dbg](const ScriptEvent& ev) {
                    if (ev.name != event_name || !self->L) return;
                    lua_rawgeti(main_L, LUA_REGISTRYINDEX, fn_ref);
                    lua_pushnumber(main_L, static_cast<lua_Number>(ev.number_value));
                    lua_pushlstring(main_L, ev.string_value.data(), ev.string_value.size());
                    const u64 prev = self->active_instance_id;
                    self->active_instance_id = inst_id;
                    self->protected_call(2, 0, dbg);
                    self->active_instance_id = prev;
                });

            it->second.subscriptions.push_back(LuaEventSub{fn_ref, std::move(sub)});
            return 0;
        });
        lua_setfield(state, -2, "on");
        lua_setfield(state, -2, "events");

        // tessel.state (shared HUD / test store)
        lua_newtable(state);
        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            if (self->host.state) {
                self->host.state->set_number(luaL_checkstring(L, 1), static_cast<f64>(luaL_checknumber(L, 2)));
            }
            return 0;
        });
        lua_setfield(state, -2, "set_number");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            const f64 fb = static_cast<f64>(luaL_optnumber(L, 2, 0.0));
            const f64 v = self->host.state ? self->host.state->get_number(luaL_checkstring(L, 1), fb) : fb;
            lua_pushnumber(L, static_cast<lua_Number>(v));
            return 1;
        });
        lua_setfield(state, -2, "get_number");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            if (self->host.state) {
                self->host.state->set_string(luaL_checkstring(L, 1), luaL_checkstring(L, 2));
            }
            return 0;
        });
        lua_setfield(state, -2, "set_string");

        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            const char* fb = luaL_optstring(L, 2, "");
            const std::string v = self->host.state ? self->host.state->get_string(luaL_checkstring(L, 1), fb) : fb;
            lua_pushlstring(L, v.data(), v.size());
            return 1;
        });
        lua_setfield(state, -2, "get_string");
        lua_setfield(state, -2, "state");

        // tessel.fx
        lua_newtable(state);
        lua_pushcfunction(state, [](lua_State* L) -> int {
            Impl* self = from_state(L);
            if (!self->host.renderer) return 0;
            const auto* pos = static_cast<Vec3*>(luaL_checkudata(L, 1, MT_VEC3));
            const i32 count = static_cast<i32>(luaL_optinteger(L, 2, 16));
            const auto* col = static_cast<Vec4*>(luaL_checkudata(L, 3, MT_VEC4));
            self->host.renderer->spawn_particle_burst(*pos, *col, count);
            return 0;
        });
        lua_setfield(state, -2, "emit_particles");
        lua_setfield(state, -2, "fx");

        // tessel.log
        lua_newtable(state);
        lua_pushcfunction(state, [](lua_State* L) -> int {
            log_msg(LogLevel::Info, std::string("[Lua] ") + luaL_checkstring(L, 1));
            return 0;
        });
        lua_setfield(state, -2, "info");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            log_msg(LogLevel::Warn, std::string("[Lua] ") + luaL_checkstring(L, 1));
            return 0;
        });
        lua_setfield(state, -2, "warn");
        lua_pushcfunction(state, [](lua_State* L) -> int {
            log_msg(LogLevel::Error, std::string("[Lua] ") + luaL_checkstring(L, 1));
            return 0;
        });
        lua_setfield(state, -2, "error");
        lua_setfield(state, -2, "log");

        lua_setfield(state, sandbox_idx, "tessel");
    }
};

LuaBackend::LuaBackend() : impl_(std::make_unique<Impl>()) {}

LuaBackend::~LuaBackend() {
    shutdown();
}

bool LuaBackend::init(const ScriptHostContext& ctx) {
    shutdown();
    impl_->host = ctx;
    impl_->L = luaL_newstate();
    if (!impl_->L) {
        impl_->record_error("LuaBackend::init", "luaL_newstate() returned null");
        return false;
    }

    lua_State* L = impl_->L;

    // Open safe libraries only; omit io/os/package/debug from script sandbox.
    luaL_requiref(L, LUA_GNAME, luaopen_base, 1); lua_pop(L, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1); lua_pop(L, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1); lua_pop(L, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1); lua_pop(L, 1);
    luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 1); lua_pop(L, 1);

    // Capture debug.traceback in the C registry without exposing debug table
    luaL_requiref(L, LUA_DBLIBNAME, luaopen_debug, 0);
    lua_getfield(L, -1, "traceback");
    lua_setfield(L, LUA_REGISTRYINDEX, REG_TRACEBACK_KEY);
    lua_pop(L, 1);

    // Store Impl* in registry
    lua_pushlightuserdata(L, impl_.get());
    lua_setfield(L, LUA_REGISTRYINDEX, REG_IMPL_KEY);

    // Build shared read-only sandbox table copied from safe globals
    lua_newtable(L);
    const int sandbox_idx = lua_gettop(L);

    lua_pushglobaltable(L);
    lua_pushnil(L);
    while (lua_next(L, -2) != 0) {
        if (lua_type(L, -2) == LUA_TSTRING) {
            const char* k = lua_tostring(L, -2);
            // Strip file-loading and GC escape hatches
            if (std::strcmp(k, "dofile") == 0 ||
                std::strcmp(k, "loadfile") == 0 ||
                std::strcmp(k, "load") == 0 ||
                std::strcmp(k, "collectgarbage") == 0 ||
                std::strcmp(k, "_G") == 0) {
                lua_pop(L, 1);
                continue;
            }
            lua_pushvalue(L, -2); // key
            lua_pushvalue(L, -2); // val
            lua_rawset(L, sandbox_idx);
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1); // pop _G

    // Redirect print() to Tessel's logger
    lua_pushcfunction(L, [](lua_State* Ls) -> int {
        const int n = lua_gettop(Ls);
        std::ostringstream oss;
        for (int i = 1; i <= n; ++i) {
            if (i > 1) oss << '\t';
            std::size_t len = 0;
            const char* s = luaL_tolstring(Ls, i, &len);
            oss.write(s, static_cast<std::streamsize>(len));
            lua_pop(Ls, 1);
        }
        log_msg(LogLevel::Info, "[Lua] " + oss.str());
        return 0;
    });
    lua_setfield(L, sandbox_idx, "print");

    Impl::register_vec_types(L, sandbox_idx);
    Impl::register_entity_and_component_metatables(L);
    Impl::register_tessel_module(L, sandbox_idx);

    lua_setfield(L, LUA_REGISTRYINDEX, REG_SANDBOX_KEY);
    impl_->eval_env_ref = impl_->make_instance_env();
    return true;
}

void LuaBackend::shutdown() {
    if (!impl_->L) return;
    for (auto& [_, inst] : impl_->instances) {
        impl_->release_instance_subs(inst);
        if (inst.env_ref != LUA_NOREF) {
            luaL_unref(impl_->L, LUA_REGISTRYINDEX, inst.env_ref);
            inst.env_ref = LUA_NOREF;
        }
    }
    impl_->instances.clear();
    if (impl_->eval_env_ref != LUA_NOREF) {
        luaL_unref(impl_->L, LUA_REGISTRYINDEX, impl_->eval_env_ref);
        impl_->eval_env_ref = LUA_NOREF;
    }
    lua_close(impl_->L);
    impl_->L = nullptr;
    impl_->active_instance_id = 0;
    impl_->call_depth = 0;
}

ScriptInstanceHandle LuaBackend::create_from_file(const std::string& path, u32 entity_id) {
    std::string source;
    if (!ScriptManager::read_text_file(path, source)) {
        impl_->record_error(path, "Failed to read Lua script file");
        return {};
    }
    return create_from_string(source, path, entity_id);
}

ScriptInstanceHandle LuaBackend::create_from_string(const std::string& source,
                                                    const std::string& debug_name,
                                                    u32 entity_id) {
    if (!impl_->L) {
        impl_->record_error(debug_name, "LuaBackend is not initialized");
        return {};
    }

    const u64 id = impl_->next_instance_id++;
    LuaInstance inst;
    inst.id = id;
    inst.entity_id = entity_id;
    inst.debug_name = debug_name;
    inst.env_ref = impl_->make_instance_env();

    auto [it, _] = impl_->instances.emplace(id, std::move(inst));
    const int env_ref = it->second.env_ref;
    const std::string dbg = it->second.debug_name;
    if (!impl_->compile_and_run_in_env(id, env_ref, dbg, source)) {
        auto clean_it = impl_->instances.find(id);
        if (clean_it != impl_->instances.end()) {
            impl_->release_instance_subs(clean_it->second);
            luaL_unref(impl_->L, LUA_REGISTRYINDEX, clean_it->second.env_ref);
            impl_->instances.erase(clean_it);
        }
        return {};
    }
    return ScriptInstanceHandle{id, ScriptLanguage::Lua};
}

void LuaBackend::destroy_instance(ScriptInstanceHandle handle) {
    if (!impl_->L || !handle.valid() || handle.language != ScriptLanguage::Lua) return;
    auto it = impl_->instances.find(handle.id);
    if (it == impl_->instances.end()) return;
    impl_->release_instance_subs(it->second);
    if (it->second.env_ref != LUA_NOREF) {
        luaL_unref(impl_->L, LUA_REGISTRYINDEX, it->second.env_ref);
    }
    impl_->instances.erase(it);
}

bool LuaBackend::reload_instance(ScriptInstanceHandle handle, const std::string& new_source) {
    if (!impl_->L || !handle.valid() || handle.language != ScriptLanguage::Lua) return false;
    auto it = impl_->instances.find(handle.id);
    if (it == impl_->instances.end()) return false;

    const int new_env = impl_->make_instance_env();
    const int old_env = it->second.env_ref;
    const std::string dbg = it->second.debug_name;
    std::vector<LuaEventSub> old_subs = std::move(it->second.subscriptions);
    it->second.subscriptions.clear();
    it->second.env_ref = new_env;

    if (!impl_->compile_and_run_in_env(handle.id, new_env, dbg, new_source)) {
        // Rollback: release any partial new subscriptions and restore old env + subs
        auto cur_it = impl_->instances.find(handle.id);
        if (cur_it != impl_->instances.end()) {
            impl_->release_instance_subs(cur_it->second);
            luaL_unref(impl_->L, LUA_REGISTRYINDEX, new_env);
            cur_it->second.env_ref = old_env;
            cur_it->second.subscriptions = std::move(old_subs);
        } else {
            impl_->release_subs_vec(old_subs);
            luaL_unref(impl_->L, LUA_REGISTRYINDEX, new_env);
        }
        return false;
    }

    impl_->release_subs_vec(old_subs);
    luaL_unref(impl_->L, LUA_REGISTRYINDEX, old_env);
    return impl_->call_lifecycle_fn(handle.id, "on_init", false, 0.0f);
}

bool LuaBackend::call_init(ScriptInstanceHandle handle) {
    if (!handle.valid() || handle.language != ScriptLanguage::Lua) return false;
    return impl_->call_lifecycle_fn(handle.id, "on_init", false, 0.0f);
}

bool LuaBackend::call_update(ScriptInstanceHandle handle, f32 dt) {
    if (!handle.valid() || handle.language != ScriptLanguage::Lua) return false;
    return impl_->call_lifecycle_fn(handle.id, "on_update", true, dt);
}

bool LuaBackend::call_draw(ScriptInstanceHandle handle, f32 dt) {
    if (!handle.valid() || handle.language != ScriptLanguage::Lua) return false;
    return impl_->call_lifecycle_fn(handle.id, "on_draw", true, dt);
}

bool LuaBackend::call_shutdown(ScriptInstanceHandle handle) {
    if (!handle.valid() || handle.language != ScriptLanguage::Lua) return false;
    return impl_->call_lifecycle_fn(handle.id, "on_shutdown", false, 0.0f);
}

bool LuaBackend::eval(const std::string& code, std::string* output) {
    if (!impl_->L) {
        if (output) *output = "LuaBackend is not initialized";
        return false;
    }

    lua_State* L = impl_->L;
    // Try expression form first ("return <code>") so REPL prints values nicely
    const std::string expr_code = "return " + code;
    int status = luaL_loadbuffer(L, expr_code.data(), expr_code.size(), "=eval");
    if (status != LUA_OK) {
        lua_pop(L, 1);
        status = luaL_loadbuffer(L, code.data(), code.size(), "=eval");
    }
    if (status != LUA_OK) {
        const char* msg = lua_tostring(L, -1);
        const std::string s = msg ? msg : "Lua syntax error";
        impl_->record_error("eval", s);
        if (output) *output = s;
        lua_pop(L, 1);
        return false;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, impl_->eval_env_ref);
    lua_setupvalue(L, -2, 1);

    const int before = lua_gettop(L) - 1;
    if (!impl_->protected_call(0, LUA_MULTRET, "eval")) {
        if (output && impl_->error) *output = impl_->error->message;
        return false;
    }

    const int results = lua_gettop(L) - before;
    if (output) {
        std::ostringstream oss;
        for (int i = 1; i <= results; ++i) {
            if (i > 1) oss << '\t';
            std::size_t len = 0;
            const char* s = luaL_tolstring(L, before + i, &len);
            oss.write(s, static_cast<std::streamsize>(len));
            lua_pop(L, 1);
        }
        *output = oss.str();
    }
    lua_pop(L, results);
    return true;
}

const std::optional<ScriptError>& LuaBackend::last_error() const {
    return impl_->error;
}

void LuaBackend::clear_error() {
    impl_->error.reset();
}

void LuaBackend::set_instruction_limit(u32 max_instructions) {
    impl_->max_instructions = max_instructions;
}

u32 LuaBackend::instruction_limit() const {
    return impl_->max_instructions;
}

} // namespace tessel

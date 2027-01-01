#pragma once

#include "tessel/core/ecs.hpp"
#include "tessel/core/string_id.hpp"
#include "tessel/core/types.hpp"

#include <cmath>
#include <functional>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace tessel {

struct EntityId {
    u32 value = 0;

    constexpr EntityId() noexcept = default;
    constexpr explicit EntityId(u32 id) noexcept : value(id) {}
    constexpr bool operator==(const EntityId& other) const noexcept = default;
    constexpr bool valid() const noexcept { return value != 0; }
};

enum class FieldType {
    Void,
    Bool,
    Int,
    UInt,
    Float,
    Double,
    String,
    Vec2,
    Vec3,
    Vec4,
    Quat,
    Mat4,
    StringId,
    EntityId,
    Enum
};

const char* field_type_name(FieldType type);

using FieldValue = std::variant<
    std::monostate,
    bool,
    i32,
    u32,
    f32,
    f64,
    std::string,
    Vec2,
    Vec3,
    Vec4,
    Quat,
    Mat4,
    StringId,
    EntityId>;

enum class FieldHint {
    Default,
    ColorRGB,
    ColorHDR,
    AngleDegrees,
    AssetPath,
    EntityRef
};

struct FieldAttributes {
    FieldHint hint = FieldHint::Default;
    bool read_only = false;
    bool serializable = true;
    bool has_range = false;
    f32 min_val = 0.0f;
    f32 max_val = 0.0f;
    f32 step = 0.1f;
    std::string enum_type;
    std::string tooltip;
};

struct EnumEntry {
    std::string name;
    i32 value = 0;
};

struct EnumInfo {
    std::string name;
    std::vector<EnumEntry> entries;

    const std::string* name_of(i32 value) const;
    std::optional<i32> value_of(std::string_view entry_name) const;
};

struct FieldInfo {
    std::string name;
    FieldType type = FieldType::Float;
    std::function<FieldValue(const void*)> getter;
    std::function<void(void*, const FieldValue&)> setter;
    FieldAttributes attrs{};
};

struct MethodInfo {
    std::string name;
    FieldType return_type = FieldType::Void;
    std::vector<FieldType> param_types;
    bool is_const = false;
    std::function<FieldValue(void*, std::span<const FieldValue>)> invoker;
};

// Lightweight type-erased non-owning service bag passed to component factories.
// Keeps tessel_core decoupled from tessel_render / tessel_engine / tessel_script.
class ComponentContext {
public:
    template <typename T>
    void set(T* service) {
        services_[std::type_index(typeid(T))] = static_cast<void*>(service);
    }

    template <typename T>
    T* get() const {
        auto it = services_.find(std::type_index(typeid(T)));
        return (it == services_.end()) ? nullptr : static_cast<T*>(it->second);
    }

    template <typename T>
    bool has() const {
        return services_.find(std::type_index(typeid(T))) != services_.end();
    }

    void clear() { services_.clear(); }

private:
    std::unordered_map<std::type_index, void*> services_;
};

struct ComponentFactory {
    std::function<Component*(Entity&, const ComponentContext&)> add_to_entity;
    std::function<bool(Entity&)> remove_from_entity;
    std::function<Component*(const Entity&)> get_from_entity;

    bool is_valid() const { return static_cast<bool>(add_to_entity); }
};

struct TypeInfo {
    std::string name;
    std::vector<FieldInfo> fields;
    std::type_index type_id = std::type_index(typeid(void));
    std::vector<MethodInfo> methods;
    ComponentFactory factory{};

    const FieldInfo* find_field(std::string_view field_name) const;
    FieldInfo* find_field(std::string_view field_name);

    const MethodInfo* find_method(std::string_view method_name) const;

    std::optional<FieldValue> invoke_method(void* obj,
                                            std::string_view method_name,
                                            std::span<const FieldValue> args = {},
                                            std::string* err_out = nullptr) const;
};

class TypeRegistry {
public:
    static TypeRegistry& instance();

    TypeInfo& register_type(const std::string& name);

    template <typename T>
    TypeInfo& register_type(const std::string& name) {
        TypeInfo& info = register_type(name);
        const std::type_index tid(typeid(T));
        info.type_id = tid;
        type_index_map_[tid] = name;
        return info;
    }

    const TypeInfo* find_type(const std::string& name) const;
    TypeInfo* find_type(const std::string& name);
    const TypeInfo* find_type(std::type_index tid) const;

    const std::unordered_map<std::string, TypeInfo>& all_types() const { return types_; }
    std::vector<const TypeInfo*> component_types() const;

    EnumInfo& register_enum(std::string name, std::vector<EnumEntry> entries);
    const EnumInfo* find_enum(const std::string& name) const;
    const std::unordered_map<std::string, EnumInfo>& all_enums() const { return enums_; }

    template <typename ObjT, typename MemberT>
    static FieldInfo make_field(const std::string& name,
                                MemberT ObjT::* member,
                                FieldAttributes attrs = {});

    template <typename ObjT, typename EnumT>
    static FieldInfo make_enum_field(const std::string& name,
                                     EnumT ObjT::* member,
                                     std::string enum_type_name,
                                     FieldAttributes attrs = {});

    template <typename ObjT, typename ValueT>
    static FieldInfo make_property(const std::string& name,
                                   std::function<ValueT(const ObjT&)> getter_fn,
                                   std::function<void(ObjT&, const ValueT&)> setter_fn = {},
                                   FieldAttributes attrs = {});

    template <typename ObjT, typename RetT, typename... Args>
    static MethodInfo make_method(const std::string& name, RetT (ObjT::*fn)(Args...));

    template <typename ObjT, typename RetT, typename... Args>
    static MethodInfo make_method(const std::string& name, RetT (ObjT::*fn)(Args...) const);

    template <typename CompT>
    static ComponentFactory make_default_component_factory();

    template <typename CompT, typename BuilderFn>
    static ComponentFactory make_component_factory(BuilderFn&& add_fn);

private:
    std::unordered_map<std::string, TypeInfo> types_;
    std::unordered_map<std::type_index, std::string> type_index_map_;
    std::unordered_map<std::string, EnumInfo> enums_;
};

template <typename T>
inline FieldType deduce_field_type() {
    using Decayed = std::decay_t<T>;
    if constexpr (std::is_void_v<Decayed> || std::is_same_v<Decayed, std::monostate>) return FieldType::Void;
    else if constexpr (std::is_same_v<Decayed, bool>) return FieldType::Bool;
    else if constexpr (std::is_same_v<Decayed, i32>) return FieldType::Int;
    else if constexpr (std::is_same_v<Decayed, u32>) return FieldType::UInt;
    else if constexpr (std::is_same_v<Decayed, f32>) return FieldType::Float;
    else if constexpr (std::is_same_v<Decayed, f64>) return FieldType::Double;
    else if constexpr (std::is_same_v<Decayed, std::string>) return FieldType::String;
    else if constexpr (std::is_same_v<Decayed, Vec2>) return FieldType::Vec2;
    else if constexpr (std::is_same_v<Decayed, Vec3>) return FieldType::Vec3;
    else if constexpr (std::is_same_v<Decayed, Vec4>) return FieldType::Vec4;
    else if constexpr (std::is_same_v<Decayed, Quat>) return FieldType::Quat;
    else if constexpr (std::is_same_v<Decayed, Mat4>) return FieldType::Mat4;
    else if constexpr (std::is_same_v<Decayed, StringId>) return FieldType::StringId;
    else if constexpr (std::is_same_v<Decayed, EntityId>) return FieldType::EntityId;
    else if constexpr (std::is_enum_v<Decayed>) return FieldType::Enum;
    else static_assert(!sizeof(T), "Unsupported reflected field type");
}

namespace detail {

template <typename T>
inline bool try_extract_field_value(const FieldValue& val, T& out) {
    using Decayed = std::decay_t<T>;
    if constexpr (std::is_enum_v<Decayed>) {
        i32 raw = 0;
        if (try_extract_field_value<i32>(val, raw)) {
            out = static_cast<Decayed>(raw);
            return true;
        }
        return false;
    } else if constexpr (std::is_same_v<Decayed, bool>) {
        if (const auto* b = std::get_if<bool>(&val)) { out = *b; return true; }
        return false;
    } else if constexpr (std::is_same_v<Decayed, i32>) {
        if (const auto* i = std::get_if<i32>(&val)) { out = *i; return true; }
        if (const auto* u = std::get_if<u32>(&val)) {
            if (*u <= static_cast<u32>(std::numeric_limits<i32>::max())) {
                out = static_cast<i32>(*u);
                return true;
            }
        }
        if (const auto* f = std::get_if<f32>(&val)) {
            if (std::isfinite(*f) &&
                *f >= static_cast<f32>(std::numeric_limits<i32>::min()) &&
                *f < 2147483648.0f) {
                out = static_cast<i32>(*f);
                return true;
            }
        }
        if (const auto* d = std::get_if<f64>(&val)) {
            if (std::isfinite(*d) &&
                *d >= static_cast<f64>(std::numeric_limits<i32>::min()) &&
                *d <= static_cast<f64>(std::numeric_limits<i32>::max())) {
                out = static_cast<i32>(*d);
                return true;
            }
        }
        return false;
    } else if constexpr (std::is_same_v<Decayed, u32>) {
        if (const auto* u = std::get_if<u32>(&val)) { out = *u; return true; }
        if (const auto* i = std::get_if<i32>(&val)) {
            if (*i >= 0) { out = static_cast<u32>(*i); return true; }
        }
        if (const auto* f = std::get_if<f32>(&val)) {
            if (std::isfinite(*f) && *f >= 0.0f && *f < 4294967296.0f) {
                out = static_cast<u32>(*f);
                return true;
            }
        }
        if (const auto* d = std::get_if<f64>(&val)) {
            if (std::isfinite(*d) && *d >= 0.0 &&
                *d <= static_cast<f64>(std::numeric_limits<u32>::max())) {
                out = static_cast<u32>(*d);
                return true;
            }
        }
        return false;
    } else if constexpr (std::is_same_v<Decayed, f32>) {
        if (const auto* f = std::get_if<f32>(&val)) { out = *f; return true; }
        if (const auto* d = std::get_if<f64>(&val)) {
            if (std::isfinite(*d) && std::abs(*d) <= static_cast<f64>(std::numeric_limits<f32>::max())) {
                out = static_cast<f32>(*d);
                return true;
            }
            return false;
        }
        if (const auto* i = std::get_if<i32>(&val)) { out = static_cast<f32>(*i); return true; }
        if (const auto* u = std::get_if<u32>(&val)) { out = static_cast<f32>(*u); return true; }
        return false;
    } else if constexpr (std::is_same_v<Decayed, f64>) {
        if (const auto* d = std::get_if<f64>(&val)) { out = *d; return true; }
        if (const auto* f = std::get_if<f32>(&val)) { out = static_cast<f64>(*f); return true; }
        if (const auto* i = std::get_if<i32>(&val)) { out = static_cast<f64>(*i); return true; }
        if (const auto* u = std::get_if<u32>(&val)) { out = static_cast<f64>(*u); return true; }
        return false;
    } else if constexpr (std::is_same_v<Decayed, EntityId>) {
        if (const auto* eid = std::get_if<EntityId>(&val)) { out = *eid; return true; }
        u32 raw = 0;
        if (try_extract_field_value<u32>(val, raw)) { out = EntityId{raw}; return true; }
        return false;
    } else if constexpr (std::is_same_v<Decayed, StringId>) {
        if (const auto* sid = std::get_if<StringId>(&val)) { out = *sid; return true; }
        if (const auto* s = std::get_if<std::string>(&val)) { out = StringId(*s); return true; }
        return false;
    } else {
        if (const auto* typed = std::get_if<Decayed>(&val)) { out = *typed; return true; }
        return false;
    }
}

template <typename ArgT>
inline std::decay_t<ArgT> extract_arg_or_throw(std::span<const FieldValue> args,
                                               std::size_t index,
                                               const std::string& method_name) {
    using Decayed = std::decay_t<ArgT>;
    Decayed out{};
    if (!try_extract_field_value<Decayed>(args[index], out)) {
        throw std::invalid_argument(
            "Method '" + method_name + "' argument " + std::to_string(index) +
            " expected type " + field_type_name(deduce_field_type<Decayed>()));
    }
    return out;
}

template <typename RetT>
inline FieldValue box_return_value(RetT&& value) {
    using Decayed = std::decay_t<RetT>;
    if constexpr (std::is_enum_v<Decayed>) {
        return static_cast<i32>(value);
    } else {
        return FieldValue(std::forward<RetT>(value));
    }
}

template <typename ObjT, typename RetT, typename... Args, std::size_t... Is>
inline FieldValue invoke_member_impl(ObjT* obj,
                                     RetT (ObjT::*fn)(Args...),
                                     std::span<const FieldValue> args,
                                     const std::string& method_name,
                                     std::index_sequence<Is...>) {
    if (args.size() != sizeof...(Args)) {
        throw std::invalid_argument(
            "Method '" + method_name + "' expected " + std::to_string(sizeof...(Args)) +
            " argument(s), got " + std::to_string(args.size()));
    }
    std::tuple<std::decay_t<Args>...> unpacked{
        extract_arg_or_throw<Args>(args, Is, method_name)...
    };
    if constexpr (std::is_void_v<RetT>) {
        (obj->*fn)(std::get<Is>(unpacked)...);
        return std::monostate{};
    } else {
        return box_return_value((obj->*fn)(std::get<Is>(unpacked)...));
    }
}

template <typename ObjT, typename RetT, typename... Args, std::size_t... Is>
inline FieldValue invoke_const_member_impl(const ObjT* obj,
                                           RetT (ObjT::*fn)(Args...) const,
                                           std::span<const FieldValue> args,
                                           const std::string& method_name,
                                           std::index_sequence<Is...>) {
    if (args.size() != sizeof...(Args)) {
        throw std::invalid_argument(
            "Method '" + method_name + "' expected " + std::to_string(sizeof...(Args)) +
            " argument(s), got " + std::to_string(args.size()));
    }
    std::tuple<std::decay_t<Args>...> unpacked{
        extract_arg_or_throw<Args>(args, Is, method_name)...
    };
    if constexpr (std::is_void_v<RetT>) {
        (obj->*fn)(std::get<Is>(unpacked)...);
        return std::monostate{};
    } else {
        return box_return_value((obj->*fn)(std::get<Is>(unpacked)...));
    }
}

} // namespace detail

template <typename ObjT, typename MemberT>
FieldInfo TypeRegistry::make_field(const std::string& name,
                                   MemberT ObjT::* member,
                                   FieldAttributes attrs) {
    FieldInfo info;
    info.name = name;
    info.type = deduce_field_type<MemberT>();
    info.attrs = std::move(attrs);
    info.getter = [member](const void* obj) -> FieldValue {
        if (!obj) return std::monostate{};
        return static_cast<const ObjT*>(obj)->*member;
    };
    info.setter = [member, ro = info.attrs.read_only](void* obj, const FieldValue& val) {
        if (!obj || ro) return;
        MemberT out{};
        if (detail::try_extract_field_value<MemberT>(val, out)) {
            static_cast<ObjT*>(obj)->*member = std::move(out);
        }
    };
    return info;
}

template <typename ObjT, typename EnumT>
FieldInfo TypeRegistry::make_enum_field(const std::string& name,
                                        EnumT ObjT::* member,
                                        std::string enum_type_name,
                                        FieldAttributes attrs) {
    static_assert(std::is_enum_v<EnumT>, "make_enum_field requires an enum member type");
    FieldInfo info;
    info.name = name;
    info.type = FieldType::Enum;
    info.attrs = std::move(attrs);
    info.attrs.enum_type = std::move(enum_type_name);
    info.getter = [member](const void* obj) -> FieldValue {
        if (!obj) return std::monostate{};
        return static_cast<i32>(static_cast<const ObjT*>(obj)->*member);
    };
    info.setter = [member, ro = info.attrs.read_only](void* obj, const FieldValue& val) {
        if (!obj || ro) return;
        i32 raw = 0;
        if (detail::try_extract_field_value<i32>(val, raw)) {
            static_cast<ObjT*>(obj)->*member = static_cast<EnumT>(raw);
        }
    };
    return info;
}

template <typename ObjT, typename ValueT>
FieldInfo TypeRegistry::make_property(const std::string& name,
                                      std::function<ValueT(const ObjT&)> getter_fn,
                                      std::function<void(ObjT&, const ValueT&)> setter_fn,
                                      FieldAttributes attrs) {
    FieldInfo info;
    info.name = name;
    info.type = deduce_field_type<ValueT>();
    info.attrs = std::move(attrs);
    if (!setter_fn) {
        info.attrs.read_only = true;
    }
    info.getter = [getter_fn = std::move(getter_fn)](const void* obj) -> FieldValue {
        if (!obj) return std::monostate{};
        if constexpr (std::is_enum_v<std::decay_t<ValueT>>) {
            return static_cast<i32>(getter_fn(*static_cast<const ObjT*>(obj)));
        } else {
            return getter_fn(*static_cast<const ObjT*>(obj));
        }
    };
    info.setter = [setter_fn = std::move(setter_fn), ro = info.attrs.read_only](void* obj, const FieldValue& val) {
        if (!obj || ro || !setter_fn) return;
        std::decay_t<ValueT> out{};
        if (detail::try_extract_field_value<std::decay_t<ValueT>>(val, out)) {
            setter_fn(*static_cast<ObjT*>(obj), out);
        }
    };
    return info;
}

template <typename ObjT, typename RetT, typename... Args>
MethodInfo TypeRegistry::make_method(const std::string& name, RetT (ObjT::*fn)(Args...)) {
    MethodInfo info;
    info.name = name;
    info.return_type = deduce_field_type<RetT>();
    info.param_types = {deduce_field_type<Args>()...};
    info.is_const = false;
    info.invoker = [fn, name](void* obj, std::span<const FieldValue> args) -> FieldValue {
        if (!obj) {
            throw std::invalid_argument("Method '" + name + "' called on null object");
        }
        return detail::invoke_member_impl(
            static_cast<ObjT*>(obj), fn, args, name, std::index_sequence_for<Args...>{});
    };
    return info;
}

template <typename ObjT, typename RetT, typename... Args>
MethodInfo TypeRegistry::make_method(const std::string& name, RetT (ObjT::*fn)(Args...) const) {
    MethodInfo info;
    info.name = name;
    info.return_type = deduce_field_type<RetT>();
    info.param_types = {deduce_field_type<Args>()...};
    info.is_const = true;
    info.invoker = [fn, name](void* obj, std::span<const FieldValue> args) -> FieldValue {
        if (!obj) {
            throw std::invalid_argument("Method '" + name + "' called on null object");
        }
        return detail::invoke_const_member_impl(
            static_cast<const ObjT*>(obj), fn, args, name, std::index_sequence_for<Args...>{});
    };
    return info;
}

template <typename CompT>
ComponentFactory TypeRegistry::make_default_component_factory() {
    ComponentFactory factory;
    factory.add_to_entity = [](Entity& e, const ComponentContext&) -> Component* {
        return e.add_component<CompT>();
    };
    factory.remove_from_entity = [](Entity& e) -> bool {
        return e.remove_component<CompT>();
    };
    factory.get_from_entity = [](const Entity& e) -> Component* {
        return e.get_component<CompT>();
    };
    return factory;
}

template <typename CompT, typename BuilderFn>
ComponentFactory TypeRegistry::make_component_factory(BuilderFn&& add_fn) {
    ComponentFactory factory;
    factory.add_to_entity = [fn = std::forward<BuilderFn>(add_fn)](Entity& e, const ComponentContext& ctx) -> Component* {
        return fn(e, ctx);
    };
    factory.remove_from_entity = [](Entity& e) -> bool {
        return e.remove_component<CompT>();
    };
    factory.get_from_entity = [](const Entity& e) -> Component* {
        return e.get_component<CompT>();
    };
    return factory;
}

} // namespace tessel

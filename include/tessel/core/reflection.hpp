#pragma once

#include "tessel/core/types.hpp"

#include <functional>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace tessel {

enum class FieldType {
    Bool,
    Int,
    Float,
    String,
    Vec2,
    Vec3,
    Vec4
};

using FieldValue = std::variant<bool, i32, f32, std::string, Vec2, Vec3, Vec4>;

struct FieldInfo {
    std::string name;
    FieldType type = FieldType::Float;
    std::function<FieldValue(const void*)> getter;
    std::function<void(void*, const FieldValue&)> setter;
};

struct TypeInfo {
    std::string name;
    std::vector<FieldInfo> fields;
};

class TypeRegistry {
public:
    static TypeRegistry& instance();

    TypeInfo& register_type(const std::string& name);
    const TypeInfo* find_type(const std::string& name) const;
    TypeInfo* find_type(const std::string& name);
    const std::unordered_map<std::string, TypeInfo>& all_types() const { return types_; }

    template <typename ObjT, typename MemberT>
    static FieldInfo make_field(const std::string& name, MemberT ObjT::* member);

private:
    std::unordered_map<std::string, TypeInfo> types_;
};

template <typename T>
inline FieldType deduce_field_type() {
    if constexpr (std::is_same_v<T, bool>) return FieldType::Bool;
    else if constexpr (std::is_same_v<T, i32>) return FieldType::Int;
    else if constexpr (std::is_same_v<T, f32>) return FieldType::Float;
    else if constexpr (std::is_same_v<T, std::string>) return FieldType::String;
    else if constexpr (std::is_same_v<T, Vec2>) return FieldType::Vec2;
    else if constexpr (std::is_same_v<T, Vec3>) return FieldType::Vec3;
    else if constexpr (std::is_same_v<T, Vec4>) return FieldType::Vec4;
    else static_assert(!sizeof(T), "Unsupported reflected field type");
}

template <typename ObjT, typename MemberT>
FieldInfo TypeRegistry::make_field(const std::string& name, MemberT ObjT::* member) {
    FieldInfo info;
    info.name = name;
    info.type = deduce_field_type<MemberT>();
    info.getter = [member](const void* obj) -> FieldValue {
        return static_cast<const ObjT*>(obj)->*member;
    };
    info.setter = [member](void* obj, const FieldValue& val) {
        if (const auto* typed = std::get_if<MemberT>(&val)) {
            static_cast<ObjT*>(obj)->*member = *typed;
        }
    };
    return info;
}

} // namespace tessel

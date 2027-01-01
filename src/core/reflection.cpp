#include "tessel/core/reflection.hpp"

#include <exception>

namespace tessel {

const char* field_type_name(FieldType type) {
    switch (type) {
        case FieldType::Void:     return "Void";
        case FieldType::Bool:     return "Bool";
        case FieldType::Int:      return "Int";
        case FieldType::UInt:     return "UInt";
        case FieldType::Float:    return "Float";
        case FieldType::Double:   return "Double";
        case FieldType::String:   return "String";
        case FieldType::Vec2:     return "Vec2";
        case FieldType::Vec3:     return "Vec3";
        case FieldType::Vec4:     return "Vec4";
        case FieldType::Quat:     return "Quat";
        case FieldType::Mat4:     return "Mat4";
        case FieldType::StringId: return "StringId";
        case FieldType::EntityId: return "EntityId";
        case FieldType::Enum:     return "Enum";
    }
    return "Unknown";
}

const std::string* EnumInfo::name_of(i32 value) const {
    for (const auto& entry : entries) {
        if (entry.value == value) {
            return &entry.name;
        }
    }
    return nullptr;
}

std::optional<i32> EnumInfo::value_of(std::string_view entry_name) const {
    for (const auto& entry : entries) {
        if (entry.name == entry_name) {
            return entry.value;
        }
    }
    return std::nullopt;
}

const FieldInfo* TypeInfo::find_field(std::string_view field_name) const {
    for (const auto& field : fields) {
        if (field.name == field_name) {
            return &field;
        }
    }
    return nullptr;
}

FieldInfo* TypeInfo::find_field(std::string_view field_name) {
    for (auto& field : fields) {
        if (field.name == field_name) {
            return &field;
        }
    }
    return nullptr;
}

const MethodInfo* TypeInfo::find_method(std::string_view method_name) const {
    for (const auto& method : methods) {
        if (method.name == method_name) {
            return &method;
        }
    }
    return nullptr;
}

std::optional<FieldValue> TypeInfo::invoke_method(void* obj,
                                                  std::string_view method_name,
                                                  std::span<const FieldValue> args,
                                                  std::string* err_out) const {
    const MethodInfo* method = find_method(method_name);
    if (!method) {
        if (err_out) {
            *err_out = "Method '" + std::string(method_name) + "' not found on type '" + name + "'";
        }
        return std::nullopt;
    }
    try {
        return method->invoker(obj, args);
    } catch (const std::exception& ex) {
        if (err_out) {
            *err_out = ex.what();
        }
        return std::nullopt;
    }
}

TypeRegistry& TypeRegistry::instance() {
    static TypeRegistry reg;
    return reg;
}

TypeInfo& TypeRegistry::register_type(const std::string& name) {
    auto [it, inserted] = types_.try_emplace(name, TypeInfo{name, {}, std::type_index(typeid(void)), {}, {}});
    return it->second;
}

const TypeInfo* TypeRegistry::find_type(const std::string& name) const {
    auto it = types_.find(name);
    return (it == types_.end()) ? nullptr : &it->second;
}

TypeInfo* TypeRegistry::find_type(const std::string& name) {
    auto it = types_.find(name);
    return (it == types_.end()) ? nullptr : &it->second;
}

const TypeInfo* TypeRegistry::find_type(std::type_index tid) const {
    auto idx_it = type_index_map_.find(tid);
    if (idx_it == type_index_map_.end()) return nullptr;
    return find_type(idx_it->second);
}

std::vector<const TypeInfo*> TypeRegistry::component_types() const {
    std::vector<const TypeInfo*> result;
    for (const auto& [_, info] : types_) {
        if (info.factory.is_valid()) {
            result.push_back(&info);
        }
    }
    return result;
}

EnumInfo& TypeRegistry::register_enum(std::string name, std::vector<EnumEntry> entries) {
    auto& info = enums_[name];
    info.name = std::move(name);
    info.entries = std::move(entries);
    return info;
}

const EnumInfo* TypeRegistry::find_enum(const std::string& name) const {
    auto it = enums_.find(name);
    return (it == enums_.end()) ? nullptr : &it->second;
}

} // namespace tessel

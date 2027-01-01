#pragma once

#include "tessel/core/reflection.hpp"
#include "tessel/core/types.hpp"

#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace tessel {

class World;

struct MaterialData {
    std::string name;
    Vec3 specular{0.5f};
    f32 roughness = 32.0f;
    std::string texture_name;
};

using XmlParamValue = std::variant<bool, i32, u32, f32, f64, std::string, Vec2, Vec3, Vec4>;

struct ComponentData {
    std::string type;
    std::unordered_map<std::string, XmlParamValue> params;

    f32 get_float(const std::string& key, f32 fallback = 0.0f) const;
    f64 get_double(const std::string& key, f64 fallback = 0.0) const;
    i32 get_int(const std::string& key, i32 fallback = 0) const;
    u32 get_uint(const std::string& key, u32 fallback = 0) const;
    bool get_bool(const std::string& key, bool fallback = false) const;
    std::string get_string(const std::string& key, const std::string& fallback = "") const;
    Vec2 get_vec2(const std::string& key, const Vec2& fallback = Vec2{0.0f}) const;
    Vec3 get_vec3(const std::string& key, const Vec3& fallback = Vec3{0.0f}) const;
    Vec4 get_vec4(const std::string& key, const Vec4& fallback = Vec4{0.0f}) const;
};

struct EntityData {
    std::string name;
    std::string type_tag;
    std::vector<ComponentData> components;
};

struct SceneData {
    std::string source_path;
    std::vector<EntityData> entities;
};

namespace xml_loader {

std::vector<MaterialData> load_materials(const std::string& filepath);
SceneData load_scene_xml(const std::string& filepath);
bool save_scene_xml(const std::string& filepath, const SceneData& scene);

// Reflection-driven World <-> SceneData serialization using TypeRegistry v2.
SceneData serialize_world(const World& world);
void deserialize_world(const SceneData& scene, World& world, const ComponentContext& ctx);

} // namespace xml_loader

} // namespace tessel

#pragma once

#include "tessel/core/types.hpp"
#include "tessel/core/xml_loader.hpp"

#include <string>
#include <unordered_map>

namespace tessel {

struct Material {
    std::string name;
    Vec3 albedo{1.0f};
    Vec3 specular{0.5f};
    f32 roughness = 32.0f;
    std::string texture_name = "white";
};

class MaterialLibrary {
public:
    void load_from_xml(const std::string& path);
    void add(Material mat);
    const Material* get(const std::string& name) const;
    const Material& get_or_default(const std::string& name) const;
    std::size_t size() const { return materials_.size(); }

private:
    std::unordered_map<std::string, Material> materials_;
    Material default_material_{"Default", Vec3{1.0f}, Vec3{0.5f}, 32.0f, "white"};
};

} // namespace tessel

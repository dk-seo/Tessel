#include "tessel/render/material.hpp"

namespace tessel {

void MaterialLibrary::load_from_xml(const std::string& path) {
    const auto parsed = xml_loader::load_materials(path);
    for (const auto& m : parsed) {
        Material mat;
        mat.name = m.name;
        mat.specular = m.specular;
        mat.roughness = m.roughness;
        mat.texture_name = m.texture_name.empty() ? "white" : m.texture_name;
        add(std::move(mat));
    }
}

void MaterialLibrary::add(Material mat) {
    materials_[to_lower(mat.name)] = std::move(mat);
}

const Material* MaterialLibrary::get(const std::string& name) const {
    auto it = materials_.find(to_lower(name));
    return (it == materials_.end()) ? nullptr : &it->second;
}

const Material& MaterialLibrary::get_or_default(const std::string& name) const {
    if (const Material* m = get(name)) {
        return *m;
    }
    return default_material_;
}

} // namespace tessel

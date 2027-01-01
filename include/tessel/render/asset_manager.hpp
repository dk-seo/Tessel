#pragma once

#include "tessel/core/types.hpp"
#include "tessel/platform/mesh.hpp"
#include "tessel/platform/texture.hpp"
#include "tessel/render/material.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace tessel {

class AssetManager {
public:
    bool init(const std::string& explicit_assets_dir = "");
    void init_procedural();
    void shutdown();

    const std::string& assets_dir() const { return assets_dir_; }
    std::string shaders_dir() const;

    std::string resolve_file(const std::string& subdir, const std::string& name) const;
    std::string resolve_audio(const std::string& name) const;
    std::vector<std::string> list_levels() const;

    const Mesh* get_mesh(const std::string& name);
    const Texture2D* get_texture(const std::string& name);
    const Texture2D* get_hdr(const std::string& name);
    const Material& get_material(const std::string& name) const { return materials_.get_or_default(name); }
    const MaterialLibrary& materials() const { return materials_; }

    const Texture2D& white_texture() const { return *white_tex_; }
    const Texture2D& particle_texture();

private:
    void index_directory(const std::string& subdir);

    std::string assets_dir_;
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> file_index_;
    std::unordered_map<std::string, std::unique_ptr<Mesh>> meshes_;
    std::unordered_map<std::string, std::unique_ptr<Texture2D>> textures_;
    std::unordered_map<std::string, std::unique_ptr<Texture2D>> hdr_textures_;
    std::unique_ptr<Texture2D> white_tex_;
    std::unique_ptr<Texture2D> particle_tex_;
    MaterialLibrary materials_;
};

} // namespace tessel

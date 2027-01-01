#include "tessel/render/asset_manager.hpp"

#include <algorithm>
#include <filesystem>

namespace tessel {

namespace fs = std::filesystem;

bool AssetManager::init(const std::string& explicit_assets_dir) {
    std::vector<std::string> candidates;
    if (!explicit_assets_dir.empty()) {
        candidates.push_back(explicit_assets_dir);
    }
    candidates.push_back("resources");

    for (const auto& c : candidates) {
        if (fs::exists(c) && fs::is_directory(c)) {
            assets_dir_ = fs::canonical(c).string();
            break;
        }
    }

    if (assets_dir_.empty()) {
        log_msg(LogLevel::Warn, "AssetManager: no resources directory found; running with procedural fallbacks.");
    } else {
        log_msg(LogLevel::Info, "AssetManager using resources: " + assets_dir_);
        index_directory("Models");
        index_directory("Textures");
        index_directory("Particle");
        index_directory("HDR");
        index_directory("Levels");
        index_directory("Musics/BGM");
        index_directory("Musics/Song");
        index_directory("Musics/Effect");

        const std::string mat_path = (fs::path(assets_dir_) / "Material.xml").string();
        if (fs::exists(mat_path)) {
            materials_.load_from_xml(mat_path);
            log_msg(LogLevel::Info, "Loaded " + std::to_string(materials_.size()) + " materials from Material.xml");
        }
    }

    white_tex_ = std::make_unique<Texture2D>();
    white_tex_->create_solid(255, 255, 255, 255);
    return true;
}

void AssetManager::init_procedural() {
    white_tex_ = std::make_unique<Texture2D>();
    white_tex_->create_solid(255, 255, 255, 255);

    auto checker = std::make_unique<Texture2D>();
    checker->create_checkerboard(256, 8, 225, 165);
    textures_["checker"] = std::move(checker);

    auto glow = std::make_unique<Texture2D>();
    glow->create_radial_glow(64);
    textures_["radial_glow"] = std::move(glow);

    auto white_alias = std::make_unique<Texture2D>();
    white_alias->create_solid(255, 255, 255, 255);
    textures_["white"] = std::move(white_alias);

    // Pre-register procedural meshes
    meshes_["quad"] = std::make_unique<Mesh>(Mesh::create_quad());
    meshes_["cube"] = std::make_unique<Mesh>(Mesh::create_cube());
    meshes_["sphere"] = std::make_unique<Mesh>(Mesh::create_sphere(20, 28));
    meshes_["cylinder"] = std::make_unique<Mesh>(Mesh::create_cylinder(24));
    meshes_["torus"] = std::make_unique<Mesh>(Mesh::create_torus(0.5f, 0.14f, 36, 16));

    // Rich procedural PBR/Phong palette (no external XML needed)
    materials_.add({"FloorGrid",       {0.22f, 0.25f, 0.34f}, {0.35f, 0.38f, 0.45f},  24.0f, "checker"});
    materials_.add({"WallSlate",       {0.18f, 0.21f, 0.29f}, {0.55f, 0.58f, 0.68f},  64.0f, "white"});
    materials_.add({"StonePillar",     {0.52f, 0.54f, 0.60f}, {0.25f, 0.25f, 0.28f},  16.0f, "white"});
    materials_.add({"PlayerCyan",      {0.15f, 0.88f, 1.00f}, {0.90f, 0.98f, 1.00f}, 180.0f, "white"});
    materials_.add({"PlayerBlink",     {0.95f, 0.98f, 1.00f}, {1.00f, 1.00f, 1.00f}, 220.0f, "white"});
    materials_.add({"GoldOrb",         {1.00f, 0.80f, 0.18f}, {1.00f, 0.92f, 0.55f}, 256.0f, "white"});
    materials_.add({"HazardRed",       {0.92f, 0.18f, 0.22f}, {0.85f, 0.35f, 0.35f},  96.0f, "white"});
    materials_.add({"VortexCore",      {0.02f, 0.02f, 0.03f}, {0.10f, 0.12f, 0.20f},  12.0f, "white"});
    materials_.add({"AccretionOrange", {1.00f, 0.46f, 0.12f}, {1.00f, 0.72f, 0.35f}, 192.0f, "white"});
    materials_.add({"PaddleSteel",     {0.72f, 0.78f, 0.92f}, {0.95f, 0.96f, 1.00f}, 256.0f, "white"});
    materials_.add({"BallEnergy",      {0.45f, 0.96f, 1.00f}, {1.00f, 1.00f, 1.00f}, 256.0f, "white"});
    materials_.add({"BrickCoral",      {0.95f, 0.34f, 0.36f}, {0.75f, 0.55f, 0.55f},  96.0f, "white"});
    materials_.add({"BrickAmber",      {0.98f, 0.66f, 0.20f}, {0.80f, 0.70f, 0.50f},  96.0f, "white"});
    materials_.add({"BrickEmerald",    {0.22f, 0.86f, 0.54f}, {0.60f, 0.90f, 0.70f},  96.0f, "white"});
    materials_.add({"BrickCobalt",     {0.26f, 0.56f, 0.98f}, {0.65f, 0.78f, 1.00f}, 128.0f, "white"});
    materials_.add({"TargetGold",      {1.00f, 0.84f, 0.20f}, {1.00f, 0.94f, 0.65f}, 256.0f, "white"});
    materials_.add({"TargetCrimson",   {0.95f, 0.26f, 0.42f}, {0.85f, 0.55f, 0.60f}, 110.0f, "white"});
    materials_.add({"TargetTeal",      {0.18f, 0.85f, 0.82f}, {0.65f, 0.95f, 0.95f}, 128.0f, "white"});
    materials_.add({"TargetHit",       {1.00f, 1.00f, 1.00f}, {1.00f, 1.00f, 1.00f}, 256.0f, "white"});
    materials_.add({"PedestalDark",    {0.24f, 0.26f, 0.32f}, {0.45f, 0.48f, 0.55f},  48.0f, "white"});
    materials_.add({"GalleryFloor",    {0.28f, 0.30f, 0.36f}, {0.30f, 0.32f, 0.38f},  20.0f, "checker"});

    log_msg(LogLevel::Info, "AssetManager: initialized procedural meshes, textures, and " +
                                std::to_string(materials_.size()) + " materials.");
}

void AssetManager::shutdown() {
    meshes_.clear();
    textures_.clear();
    hdr_textures_.clear();
    particle_tex_.reset();
    white_tex_.reset();
    file_index_.clear();
}

std::string AssetManager::shaders_dir() const {
    if (fs::exists("shaders") && fs::is_directory("shaders")) {
        return fs::canonical("shaders").string();
    }
#ifdef TESSEL_DEFAULT_SHADERS_DIR
    if (fs::exists(TESSEL_DEFAULT_SHADERS_DIR) && fs::is_directory(TESSEL_DEFAULT_SHADERS_DIR)) {
        return fs::canonical(TESSEL_DEFAULT_SHADERS_DIR).string();
    }
#endif
    return "shaders";
}

void AssetManager::index_directory(const std::string& subdir) {
    const fs::path root = fs::path(assets_dir_) / subdir;
    if (!fs::exists(root) || !fs::is_directory(root)) {
        return;
    }

    auto& map = file_index_[to_lower(subdir)];
    std::error_code ec;
    for (const auto& entry : fs::recursive_directory_iterator(root, ec)) {
        if (!entry.is_regular_file()) continue;
        const std::string full = entry.path().string();
        const std::string stem = to_lower(entry.path().stem().string());
        const std::string filename = to_lower(entry.path().filename().string());
        map[stem] = full;
        map[filename] = full;
    }
}

std::string AssetManager::resolve_file(const std::string& subdir, const std::string& name) const {
    const auto dir_it = file_index_.find(to_lower(subdir));
    if (dir_it == file_index_.end()) {
        return "";
    }
    const std::string key = to_lower(name);
    auto it = dir_it->second.find(key);
    if (it != dir_it->second.end()) {
        return it->second;
    }
    // Strip extension if passed
    const std::string stem = to_lower(fs::path(name).stem().string());
    it = dir_it->second.find(stem);
    return (it != dir_it->second.end()) ? it->second : "";
}

std::string AssetManager::resolve_audio(const std::string& name) const {
    for (const char* sub : {"Musics/Song", "Musics/BGM", "Musics/Effect"}) {
        std::string found = resolve_file(sub, name);
        if (!found.empty()) return found;
    }
    return "";
}

std::vector<std::string> AssetManager::list_levels() const {
    std::vector<std::string> levels;
    if (assets_dir_.empty()) return levels;
    const fs::path dir = fs::path(assets_dir_) / "Levels";
    if (!fs::exists(dir) || !fs::is_directory(dir)) return levels;

    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.is_regular_file() && to_lower(entry.path().extension().string()) == ".xml") {
            levels.push_back(entry.path().stem().string());
        }
    }
    std::sort(levels.begin(), levels.end());
    return levels;
}

const Mesh* AssetManager::get_mesh(const std::string& name) {
    const std::string key = to_lower(name);
    if (auto it = meshes_.find(key); it != meshes_.end()) {
        return it->second.get();
    }

    auto mesh = std::make_unique<Mesh>();
    bool loaded = false;

    const std::string path = resolve_file("Models", name);
    if (!path.empty()) {
        loaded = mesh->load_fbx(path);
    }

    if (!loaded) {
        if (key == "quad" || key == "sprite") {
            *mesh = Mesh::create_quad();
        } else if (key == "sphere") {
            *mesh = Mesh::create_sphere();
        } else if (key == "cylinder") {
            *mesh = Mesh::create_cylinder();
        } else if (key == "torus") {
            *mesh = Mesh::create_torus();
        } else {
            *mesh = Mesh::create_cube();
        }
    }

    const Mesh* raw = mesh.get();
    meshes_[key] = std::move(mesh);
    return raw;
}

const Texture2D* AssetManager::get_texture(const std::string& name) {
    if (name.empty()) return white_tex_.get();
    const std::string key = to_lower(name);
    if (auto it = textures_.find(key); it != textures_.end()) {
        return it->second.get();
    }

    std::string path = resolve_file("Textures", name);
    if (path.empty()) {
        path = resolve_file("Particle", name);
    }

    if (!path.empty()) {
        auto tex = std::make_unique<Texture2D>();
        if (tex->load_from_file(path, true)) {
            const Texture2D* raw = tex.get();
            textures_[key] = std::move(tex);
            return raw;
        }
    }

    return white_tex_.get();
}

const Texture2D* AssetManager::get_hdr(const std::string& name) {
    const std::string key = to_lower(name);
    if (auto it = hdr_textures_.find(key); it != hdr_textures_.end()) {
        return it->second.get();
    }

    const std::string path = resolve_file("HDR", name);
    if (!path.empty()) {
        auto tex = std::make_unique<Texture2D>();
        if (tex->load_hdr_from_file(path, true)) {
            const Texture2D* raw = tex.get();
            hdr_textures_[key] = std::move(tex);
            return raw;
        }
    }
    return nullptr;
}

const Texture2D& AssetManager::particle_texture() {
    if (!particle_tex_) {
        const std::string path = resolve_file("Particle", "star");
        particle_tex_ = std::make_unique<Texture2D>();
        if (path.empty() || !particle_tex_->load_from_file(path, false)) {
            particle_tex_->create_radial_glow(64);
        }
    }
    return *particle_tex_;
}

} // namespace tessel

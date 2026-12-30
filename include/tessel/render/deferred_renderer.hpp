#pragma once

#include "tessel/core/types.hpp"
#include "tessel/platform/framebuffer.hpp"
#include "tessel/platform/shader.hpp"
#include "tessel/render/asset_manager.hpp"
#include "tessel/render/camera.hpp"

#include <string>
#include <vector>

namespace tessel {

enum class DebugView {
    Final = 0,
    GBuffers = 1
};

struct MeshDrawCmd {
    Mat4 transform{1.0f};
    const Mesh* mesh = nullptr;
    Material material;
};

struct DirectionalLight {
    Vec3 direction{-0.4f, -0.8f, -0.4f};
    Vec4 color{1.0f, 0.96f, 0.9f, 2.2f};
};

struct PointLight {
    Vec3 position{0.0f};
    Vec4 color{1.0f, 1.0f, 1.0f, 2.0f};
    f32 radius = 25.0f;
};

struct RenderSettings {
    DebugView debug_view = DebugView::Final;
    bool ibl_enabled = true;
    bool skydome_enabled = true;
    f32 exposure = 0.25f;
    Vec4 ambient{0.6f, 0.65f, 0.78f, 1.0f};
    DirectionalLight sun;
};

class DeferredRenderer {
public:
    bool init(i32 width, i32 height, const std::string& shaders_dir, AssetManager& assets);
    void shutdown();
    void resize(i32 width, i32 height);
    bool reload_shaders();

    void begin_frame();
    void submit_mesh(const Mat4& transform, const Mesh* mesh, const Material& material);
    void submit_point_light(const PointLight& light);
    void render(const Camera& camera, AssetManager& assets);

    RenderSettings& settings() { return settings_; }
    u32 draw_calls_meshes() const { return static_cast<u32>(mesh_queue_.size()); }

private:
    bool load_all_shaders();
    void pass_geometry(const Camera& camera, AssetManager& assets);
    void pass_lighting(const Camera& camera, AssetManager& assets);
    void pass_skydome(const Camera& camera, AssetManager& assets);
    void pass_final_blit();

    i32 width_ = 1280;
    i32 height_ = 720;
    std::string shaders_dir_;
    GLuint empty_vao_ = 0;

    Framebuffer gbuffer_;
    Framebuffer scene_fbo_;

    Shader geometry_shader_;
    Shader ambient_ibl_shader_;
    Shader deferred_light_shader_;
    Shader skydome_shader_;
    Shader debug_quad_shader_;

    RenderSettings settings_;
    std::vector<MeshDrawCmd> mesh_queue_;
    std::vector<PointLight> point_lights_;
};

} // namespace tessel

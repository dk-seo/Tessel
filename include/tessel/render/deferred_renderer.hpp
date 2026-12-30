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
    GBuffers = 1,
    ShadowMap = 2,
    BlurredShadow = 3,
    SSAO = 4
};

struct MeshDrawCmd {
    Mat4 transform{1.0f};
    const Mesh* mesh = nullptr;
    Material material;
};

struct SpriteDrawCmd {
    Mat4 transform{1.0f};
    const Mesh* mesh = nullptr;
    const Texture2D* texture = nullptr;
    Vec4 tint{1.0f};
    i32 rows = 1;
    i32 cols = 1;
    i32 index = 0;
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

struct Particle {
    Vec3 position{0.0f};
    Vec3 velocity{0.0f};
    Vec4 color{1.0f};
    f32 initial_alpha = 1.0f;
    f32 size = 0.35f;
    f32 life = 0.0f;
    f32 max_life = 0.6f;
};

struct RenderSettings {
    DebugView debug_view = DebugView::Final;
    bool ssao_enabled = true;
    bool shadows_enabled = true;
    bool ibl_enabled = true;
    bool skydome_enabled = true;

    f32 esm_exponent = 40.0f;
    f32 ao_range = 2.0f;
    f32 ao_scale = 2.0f;
    f32 ao_contrast = 1.6f;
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
    void submit_sprite(const Mat4& transform, const Mesh* mesh, const Texture2D* texture,
                       const Vec4& tint = Vec4{1.0f}, i32 rows = 1, i32 cols = 1, i32 index = 0);
    void submit_point_light(const PointLight& light);
    void spawn_particle_burst(const Vec3& center, const Vec4& color = Vec4{1.0f, 0.85f, 0.3f, 1.0f}, i32 count = 20);

    void update_particles(f32 dt);
    void render(const Camera& camera, AssetManager& assets);

    RenderSettings& settings() { return settings_; }
    const RenderSettings& settings() const { return settings_; }

    u32 draw_calls_meshes() const { return static_cast<u32>(mesh_queue_.size()); }
    u32 draw_calls_sprites() const { return static_cast<u32>(sprite_queue_.size()); }
    u32 active_particles() const { return static_cast<u32>(particles_.size()); }

private:
    bool load_all_shaders();
    void pass_geometry(const Camera& camera, AssetManager& assets);
    void pass_ssao();
    void pass_shadow(Mat4& out_light_view, Mat4& out_light_proj, f32& out_near, f32& out_far);
    void pass_lighting(const Camera& camera, AssetManager& assets,
                       const Mat4& light_view, const Mat4& light_proj, f32 s_near, f32 s_far);
    void pass_skydome(const Camera& camera, AssetManager& assets);
    void pass_final_blit();
    void pass_sprites(const Camera& camera);
    void pass_particles(const Camera& camera, AssetManager& assets);

    i32 width_ = 1280;
    i32 height_ = 720;
    i32 shadow_size_ = 1024;
    std::string shaders_dir_;

    GLuint empty_vao_ = 0;

    Framebuffer gbuffer_;
    Framebuffer ssao_fbo_;
    Framebuffer ssao_temp_fbo_;
    Framebuffer ssao_blur_fbo_;
    Framebuffer shadow_fbo_;
    Framebuffer shadow_temp_fbo_;
    Framebuffer shadow_blur_fbo_;
    Framebuffer scene_fbo_;

    Shader geometry_shader_;
    Shader ssao_shader_;
    Shader bilateral_blur_shader_;
    Shader esm_depth_shader_;
    Shader gaussian_blur_shader_;
    Shader ambient_ibl_shader_;
    Shader deferred_light_shader_;
    Shader skydome_shader_;
    Shader sprite_shader_;
    Shader particle_shader_;
    Shader debug_quad_shader_;

    RenderSettings settings_;
    std::vector<MeshDrawCmd> mesh_queue_;
    std::vector<SpriteDrawCmd> sprite_queue_;
    std::vector<PointLight> point_lights_;
    std::vector<Particle> particles_;
    std::unique_ptr<Mesh> quad_mesh_;
};

} // namespace tessel

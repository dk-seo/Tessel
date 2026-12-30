#include "tessel/render/deferred_renderer.hpp"
#include "tessel/core/profiler.hpp"

#include <algorithm>
#include <cmath>
#include <random>

namespace tessel {

bool DeferredRenderer::init(i32 width, i32 height, const std::string& shaders_dir, AssetManager& /*assets*/) {
    width_ = std::max(width, 1);
    height_ = std::max(height, 1);
    shaders_dir_ = shaders_dir;

    glGenVertexArrays(1, &empty_vao_);
    quad_mesh_ = std::make_unique<Mesh>(Mesh::create_quad());

    // G-Buffer: Position(RGBA16F), NormalDepth(RGBA16F), Diffuse(RGBA8), Specular(RGBA16F)
    const std::vector<ColorAttachmentDesc> gbuf_descs = {
        {GL_RGBA16F, GL_RGBA, GL_FLOAT, false, true},
        {GL_RGBA16F, GL_RGBA, GL_FLOAT, false, true},
        {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, true, true},
        {GL_RGBA16F, GL_RGBA, GL_FLOAT, false, true}
    };
    if (!gbuffer_.create(width_, height_, gbuf_descs, true)) return false;

    const std::vector<ColorAttachmentDesc> r16_desc = {
        {GL_RGBA16F, GL_RGBA, GL_FLOAT, true, true}
    };
    const std::vector<ColorAttachmentDesc> esm_desc = {
        {GL_R32F, GL_RED, GL_FLOAT, true, true}
    };

    if (!ssao_fbo_.create(width_, height_, r16_desc, false)) return false;
    if (!ssao_temp_fbo_.create(width_, height_, r16_desc, false)) return false;
    if (!ssao_blur_fbo_.create(width_, height_, r16_desc, false)) return false;
    if (!shadow_fbo_.create(shadow_size_, shadow_size_, esm_desc, true)) return false;
    if (!shadow_temp_fbo_.create(shadow_size_, shadow_size_, esm_desc, false)) return false;
    if (!shadow_blur_fbo_.create(shadow_size_, shadow_size_, esm_desc, false)) return false;
    if (!scene_fbo_.create(width_, height_, r16_desc, true)) return false;

    if (!load_all_shaders()) {
        return false;
    }

    return check_gl_errors("DeferredRenderer::init");
}

bool DeferredRenderer::load_all_shaders() {
    auto p = [&](const std::string& file) { return shaders_dir_ + "/" + file; };

    bool ok = true;
    ok &= geometry_shader_.load_from_files(p("geometry.vert"), p("geometry.frag"));
    ok &= ssao_shader_.load_from_files(p("fullscreen.vert"), p("ssao.frag"));
    ok &= bilateral_blur_shader_.load_from_files(p("fullscreen.vert"), p("bilateral_blur.frag"));
    ok &= esm_depth_shader_.load_from_files(p("esm_depth.vert"), p("esm_depth.frag"));
    ok &= gaussian_blur_shader_.load_from_files(p("fullscreen.vert"), p("gaussian_blur.frag"));
    ok &= ambient_ibl_shader_.load_from_files(p("fullscreen.vert"), p("ambient_ibl.frag"));
    ok &= deferred_light_shader_.load_from_files(p("fullscreen.vert"), p("deferred_light.frag"));
    ok &= skydome_shader_.load_from_files(p("skydome.vert"), p("skydome.frag"));
    ok &= sprite_shader_.load_from_files(p("sprite2d.vert"), p("sprite2d.frag"));
    ok &= particle_shader_.load_from_files(p("particle.vert"), p("particle.frag"));
    ok &= debug_quad_shader_.load_from_files(p("fullscreen.vert"), p("debug_quad.frag"));
    return ok;
}

bool DeferredRenderer::reload_shaders() {
    const bool ok = load_all_shaders();
    log_msg(ok ? LogLevel::Info : LogLevel::Error,
            ok ? "All GLSL shaders reloaded." : "One or more GLSL shaders failed to reload.");
    return ok;
}

void DeferredRenderer::shutdown() {
    quad_mesh_.reset();
    if (empty_vao_ != 0) {
        glDeleteVertexArrays(1, &empty_vao_);
        empty_vao_ = 0;
    }
    geometry_shader_.destroy();
    ssao_shader_.destroy();
    bilateral_blur_shader_.destroy();
    esm_depth_shader_.destroy();
    gaussian_blur_shader_.destroy();
    ambient_ibl_shader_.destroy();
    deferred_light_shader_.destroy();
    skydome_shader_.destroy();
    sprite_shader_.destroy();
    particle_shader_.destroy();
    debug_quad_shader_.destroy();
    gbuffer_.destroy();
    ssao_fbo_.destroy();
    ssao_temp_fbo_.destroy();
    ssao_blur_fbo_.destroy();
    shadow_fbo_.destroy();
    shadow_temp_fbo_.destroy();
    shadow_blur_fbo_.destroy();
    scene_fbo_.destroy();
}

void DeferredRenderer::resize(i32 width, i32 height) {
    if (width <= 0 || height <= 0) return;
    if (width == width_ && height == height_) return;
    width_ = width;
    height_ = height;
    gbuffer_.resize(width_, height_);
    ssao_fbo_.resize(width_, height_);
    ssao_temp_fbo_.resize(width_, height_);
    ssao_blur_fbo_.resize(width_, height_);
    scene_fbo_.resize(width_, height_);
}

void DeferredRenderer::begin_frame() {
    mesh_queue_.clear();
    sprite_queue_.clear();
    point_lights_.clear();
}

void DeferredRenderer::submit_mesh(const Mat4& transform, const Mesh* mesh, const Material& material) {
    if (!mesh || !mesh->valid()) return;
    mesh_queue_.push_back(MeshDrawCmd{transform, mesh, material});
}

void DeferredRenderer::submit_sprite(const Mat4& transform, const Mesh* mesh, const Texture2D* texture,
                                     const Vec4& tint, i32 rows, i32 cols, i32 index) {
    if (!mesh || !mesh->valid() || !texture || !texture->valid()) return;
    sprite_queue_.push_back(SpriteDrawCmd{transform, mesh, texture, tint, rows, cols, index});
}

void DeferredRenderer::submit_point_light(const PointLight& light) {
    point_lights_.push_back(light);
}

void DeferredRenderer::spawn_particle_burst(const Vec3& center, const Vec4& color, i32 count) {
    static std::mt19937 rng{42};
    std::uniform_real_distribution<f32> dist(-1.0f, 1.0f);
    std::uniform_real_distribution<f32> speed_dist(2.0f, 7.0f);
    std::uniform_real_distribution<f32> life_dist(0.35f, 0.75f);

    for (i32 i = 0; i < count; ++i) {
        Particle p;
        p.position = center;
        Vec3 dir{dist(rng), std::abs(dist(rng)) + 0.2f, dist(rng)};
        p.velocity = glm::normalize(dir) * speed_dist(rng);
        p.color = color;
        p.initial_alpha = color.a;
        p.size = 0.45f;
        p.max_life = life_dist(rng);
        p.life = p.max_life;
        particles_.push_back(p);
    }
}

void DeferredRenderer::update_particles(f32 dt) {
    for (auto& p : particles_) {
        p.position += p.velocity * dt;
        p.velocity.y -= 6.5f * dt;
        p.life -= dt;
        p.color.a = p.initial_alpha * std::max(0.0f, p.life / std::max(p.max_life, 0.001f));
    }
    particles_.erase(std::remove_if(particles_.begin(), particles_.end(),
                                    [](const Particle& p) { return p.life <= 0.0f; }),
                     particles_.end());
}

void DeferredRenderer::pass_geometry(const Camera& camera, AssetManager& assets) {
    TESSEL_PROFILE_SCOPE("Pass: Geometry");
    gbuffer_.bind();
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    geometry_shader_.bind();
    geometry_shader_.set_mat4("uView", camera.view());
    geometry_shader_.set_mat4("uProjection", camera.projection());
    geometry_shader_.set_int("uDiffuseMap", 0);

    for (const auto& cmd : mesh_queue_) {
        geometry_shader_.set_mat4("uModel", cmd.transform);
        const Mat3 upper(cmd.transform);
        const f32 det = glm::determinant(upper);
        const Mat3 normal_mat = (std::abs(det) > 1e-8f) ? glm::transpose(glm::inverse(upper)) : Mat3(1.0f);
        geometry_shader_.set_mat3("uNormalMatrix", normal_mat);
        geometry_shader_.set_vec3("uAlbedo", cmd.material.albedo);
        geometry_shader_.set_vec3("uSpecular", cmd.material.specular);
        geometry_shader_.set_float("uRoughness", cmd.material.roughness);

        const Texture2D* tex = assets.get_texture(cmd.material.texture_name);
        if (tex) tex->bind(0);
        else assets.white_texture().bind(0);

        cmd.mesh->draw();
    }
    Shader::unbind();
}

void DeferredRenderer::pass_ssao() {
    if (!settings_.ssao_enabled) return;
    TESSEL_PROFILE_SCOPE("Pass: SSAO + Bilateral Blur");

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glBindVertexArray(empty_vao_);

    ssao_fbo_.bind();
    glClear(GL_COLOR_BUFFER_BIT);
    ssao_shader_.bind();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(0));
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(1));
    ssao_shader_.set_int("uPositionMap", 0);
    ssao_shader_.set_int("uNormalDepthMap", 1);
    ssao_shader_.set_float("uRangeOfInfluence", settings_.ao_range);
    ssao_shader_.set_float("uScaleFactor", settings_.ao_scale);
    ssao_shader_.set_float("uContrast", settings_.ao_contrast);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // Separable bilateral blur (replaces compute shaders for macOS GL 4.1)
    const Vec2 texel{1.0f / static_cast<f32>(width_), 1.0f / static_cast<f32>(height_)};
    bilateral_blur_shader_.bind();
    bilateral_blur_shader_.set_int("uInputMap", 0);
    bilateral_blur_shader_.set_int("uNormalDepthMap", 1);
    bilateral_blur_shader_.set_vec2("uTexelSize", texel);
    bilateral_blur_shader_.set_int("uRadius", 4);

    ssao_temp_fbo_.bind();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ssao_fbo_.color_texture(0));
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(1));
    bilateral_blur_shader_.set_vec2("uDirection", Vec2{1.0f, 0.0f});
    glDrawArrays(GL_TRIANGLES, 0, 3);

    ssao_blur_fbo_.bind();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ssao_temp_fbo_.color_texture(0));
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(1));
    bilateral_blur_shader_.set_vec2("uDirection", Vec2{0.0f, 1.0f});
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindVertexArray(0);
    Shader::unbind();
}

void DeferredRenderer::pass_shadow(Mat4& out_light_view, Mat4& out_light_proj, f32& out_near, f32& out_far) {
    out_near = 1.0f;
    out_far = 160.0f;
    settings_.esm_exponent = std::clamp(settings_.esm_exponent, 5.0f, 80.0f);
    const f32 sun_len_sq = glm::dot(settings_.sun.direction, settings_.sun.direction);
    const Vec3 sun_dir = (sun_len_sq > 1e-8f) ? (settings_.sun.direction / std::sqrt(sun_len_sq)) : Vec3{0.0f, -1.0f, 0.0f};
    const Vec3 light_pos = -sun_dir * 60.0f + Vec3{0.0f, 8.0f, 0.0f};
    const Vec3 up = (std::abs(sun_dir.y) > 0.99f) ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{0.0f, 1.0f, 0.0f};
    out_light_view = glm::lookAt(light_pos, Vec3{0.0f, 8.0f, 0.0f}, up);
    out_light_proj = glm::ortho(-50.0f, 50.0f, -50.0f, 50.0f, out_near, out_far);

    if (!settings_.shadows_enabled) return;
    TESSEL_PROFILE_SCOPE("Pass: ESM Shadow + Blur");

    shadow_fbo_.bind();
    glClearColor(std::exp(settings_.esm_exponent), 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    esm_depth_shader_.bind();
    esm_depth_shader_.set_mat4("uLightView", out_light_view);
    esm_depth_shader_.set_mat4("uLightProjection", out_light_proj);
    esm_depth_shader_.set_float("uNear", out_near);
    esm_depth_shader_.set_float("uFar", out_far);
    esm_depth_shader_.set_float("uExponent", settings_.esm_exponent);

    for (const auto& cmd : mesh_queue_) {
        esm_depth_shader_.set_mat4("uModel", cmd.transform);
        cmd.mesh->draw();
    }

    // Two-pass separable Gaussian blur for ESM shadow map
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(empty_vao_);
    const Vec2 texel{1.0f / static_cast<f32>(shadow_size_), 1.0f / static_cast<f32>(shadow_size_)};
    gaussian_blur_shader_.bind();
    gaussian_blur_shader_.set_int("uInputMap", 0);
    gaussian_blur_shader_.set_vec2("uTexelSize", texel);
    gaussian_blur_shader_.set_int("uRadius", 4);

    shadow_temp_fbo_.bind();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, shadow_fbo_.color_texture(0));
    gaussian_blur_shader_.set_vec2("uDirection", Vec2{1.0f, 0.0f});
    glDrawArrays(GL_TRIANGLES, 0, 3);

    shadow_blur_fbo_.bind();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, shadow_temp_fbo_.color_texture(0));
    gaussian_blur_shader_.set_vec2("uDirection", Vec2{0.0f, 1.0f});
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindVertexArray(0);
    Shader::unbind();
}

void DeferredRenderer::pass_lighting(const Camera& camera, AssetManager& assets,
                                     const Mat4& light_view, const Mat4& light_proj, f32 s_near, f32 s_far) {
    TESSEL_PROFILE_SCOPE("Pass: Ambient/IBL + Lights");
    scene_fbo_.bind();
    glClearColor(0.04f, 0.05f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    glBindVertexArray(empty_vao_);

    const Texture2D* sky_tex = assets.get_hdr("Newport");
    const Texture2D* irr_tex = assets.get_hdr("Newport_Irradiance");
    const bool can_ibl = settings_.ibl_enabled && sky_tex && irr_tex;

    // 1. Ambient / IBL base pass
    ambient_ibl_shader_.bind();
    for (int i = 0; i < 4; ++i) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(i));
    }
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, can_ibl ? sky_tex->id() : assets.white_texture().id());
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, can_ibl ? irr_tex->id() : assets.white_texture().id());
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D, settings_.ssao_enabled ? ssao_blur_fbo_.color_texture(0) : assets.white_texture().id());

    ambient_ibl_shader_.set_int("uPositionMap", 0);
    ambient_ibl_shader_.set_int("uNormalDepthMap", 1);
    ambient_ibl_shader_.set_int("uDiffuseMap", 2);
    ambient_ibl_shader_.set_int("uSpecularMap", 3);
    ambient_ibl_shader_.set_int("uSkyMap", 4);
    ambient_ibl_shader_.set_int("uIrradianceMap", 5);
    ambient_ibl_shader_.set_int("uSSAOMap", 6);
    ambient_ibl_shader_.set_vec4("uAmbient", settings_.ambient);
    ambient_ibl_shader_.set_vec3("uEyePos", camera.position());
    ambient_ibl_shader_.set_float("uSkyDimension", can_ibl ? static_cast<f32>(sky_tex->width() * sky_tex->height()) : 1.0f);
    ambient_ibl_shader_.set_int("uUseIBL", can_ibl ? 1 : 0);
    ambient_ibl_shader_.set_int("uUseSSAO", settings_.ssao_enabled ? 1 : 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // 2. Additive direct lighting passes
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);

    deferred_light_shader_.bind();
    for (int i = 0; i < 4; ++i) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(i));
    }
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, shadow_blur_fbo_.color_texture(0));
    deferred_light_shader_.set_int("uPositionMap", 0);
    deferred_light_shader_.set_int("uNormalDepthMap", 1);
    deferred_light_shader_.set_int("uDiffuseMap", 2);
    deferred_light_shader_.set_int("uSpecularMap", 3);
    deferred_light_shader_.set_int("uShadowMap", 4);
    deferred_light_shader_.set_vec3("uEyePos", camera.position());
    deferred_light_shader_.set_int("uUseShadows", settings_.shadows_enabled ? 1 : 0);
    deferred_light_shader_.set_mat4("uLightView", light_view);
    deferred_light_shader_.set_mat4("uLightProjection", light_proj);
    deferred_light_shader_.set_float("uShadowNear", s_near);
    deferred_light_shader_.set_float("uShadowFar", s_far);
    deferred_light_shader_.set_float("uESMExponent", settings_.esm_exponent);

    // Sun directional light
    deferred_light_shader_.set_int("uLightType", 0);
    deferred_light_shader_.set_vec3("uLightDir", settings_.sun.direction);
    deferred_light_shader_.set_vec4("uLightColor", settings_.sun.color);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // Local point lights
    deferred_light_shader_.set_int("uLightType", 1);
    for (const auto& light : point_lights_) {
        deferred_light_shader_.set_vec3("uLightPos", light.position);
        deferred_light_shader_.set_vec4("uLightColor", light.color);
        deferred_light_shader_.set_float("uLightRadius", light.radius);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    glDisable(GL_BLEND);
    glBindVertexArray(0);
    Shader::unbind();
}

void DeferredRenderer::pass_skydome(const Camera& camera, AssetManager& assets) {
    if (!settings_.skydome_enabled) return;
    const Texture2D* sky_tex = assets.get_hdr("Newport");

    TESSEL_PROFILE_SCOPE("Pass: SkyDome");
    scene_fbo_.bind();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    glBindVertexArray(empty_vao_);
    skydome_shader_.bind();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(0));
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, sky_tex ? sky_tex->id() : assets.white_texture().id());
    skydome_shader_.set_int("uPositionMap", 0);
    skydome_shader_.set_int("uSkyMap", 1);
    skydome_shader_.set_int("uUseSkyMap", sky_tex ? 1 : 0);
    skydome_shader_.set_float("uExposure", settings_.exposure);
    skydome_shader_.set_mat4("uInvProjection", glm::inverse(camera.projection()));
    skydome_shader_.set_mat4("uInvView", glm::inverse(camera.view()));
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindVertexArray(0);
    Shader::unbind();
}

void DeferredRenderer::pass_final_blit() {
    Framebuffer::bind_default(width_, height_);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    glBindVertexArray(empty_vao_);
    debug_quad_shader_.bind();
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, scene_fbo_.color_texture(0));
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(0));
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(1));
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(2));
    glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(3));
    glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, shadow_fbo_.color_texture(0));
    glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, shadow_blur_fbo_.color_texture(0));
    glActiveTexture(GL_TEXTURE7); glBindTexture(GL_TEXTURE_2D, ssao_blur_fbo_.color_texture(0));

    debug_quad_shader_.set_int("uSceneMap", 0);
    debug_quad_shader_.set_int("uPositionMap", 1);
    debug_quad_shader_.set_int("uNormalDepthMap", 2);
    debug_quad_shader_.set_int("uDiffuseMap", 3);
    debug_quad_shader_.set_int("uSpecularMap", 4);
    debug_quad_shader_.set_int("uShadowMap", 5);
    debug_quad_shader_.set_int("uBlurredShadowMap", 6);
    debug_quad_shader_.set_int("uSSAOMap", 7);
    debug_quad_shader_.set_int("uMode", static_cast<i32>(settings_.debug_view));
    debug_quad_shader_.set_float("uESMExponent", settings_.esm_exponent);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindVertexArray(0);
    Shader::unbind();
}

void DeferredRenderer::pass_sprites(const Camera& camera) {
    if (sprite_queue_.empty() || settings_.debug_view != DebugView::Final) return;
    TESSEL_PROFILE_SCOPE("Pass: 2D Sprites");

    // Simple alpha-blended 2D sprite overlay pass
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);

    sprite_shader_.bind();
    sprite_shader_.set_mat4("uView", camera.view());
    sprite_shader_.set_mat4("uProjection", camera.projection());
    sprite_shader_.set_int("uTexture", 0);

    for (const auto& s : sprite_queue_) {
        sprite_shader_.set_mat4("uModel", s.transform);
        sprite_shader_.set_vec4("uTint", s.tint);
        sprite_shader_.set_int("uRows", s.rows);
        sprite_shader_.set_int("uCols", s.cols);
        sprite_shader_.set_int("uIndex", s.index);
        s.texture->bind(0);
        s.mesh->draw();
    }

    glDisable(GL_BLEND);
    Shader::unbind();
}

void DeferredRenderer::pass_particles(const Camera& camera, AssetManager& assets) {
    if (particles_.empty() || settings_.debug_view != DebugView::Final) return;
    TESSEL_PROFILE_SCOPE("Pass: Particles");

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDisable(GL_DEPTH_TEST);

    const Vec3 right = camera.right();
    const Vec3 up = glm::normalize(glm::cross(right, camera.forward()));

    particle_shader_.bind();
    particle_shader_.set_mat4("uView", camera.view());
    particle_shader_.set_mat4("uProjection", camera.projection());
    particle_shader_.set_vec3("uCameraRight", right);
    particle_shader_.set_vec3("uCameraUp", up);
    particle_shader_.set_int("uTexture", 0);
    particle_shader_.set_int("uGPosition", 1);
    particle_shader_.set_int("uGNormalDepth", 2);
    particle_shader_.set_vec2("uScreenSize", Vec2{static_cast<f32>(width_), static_cast<f32>(height_)});
    assets.particle_texture().bind(0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(0));
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(1));
    glActiveTexture(GL_TEXTURE0);

    for (const auto& p : particles_) {
        particle_shader_.set_vec3("uCenter", p.position);
        particle_shader_.set_float("uSize", p.size);
        particle_shader_.set_vec4("uColor", p.color);
        quad_mesh_->draw();
    }

    glDisable(GL_BLEND);
    Shader::unbind();
}

void DeferredRenderer::render(const Camera& camera, AssetManager& assets) {
    TESSEL_PROFILE_SCOPE("Renderer::Total");
    Mat4 light_view{1.0f};
    Mat4 light_proj{1.0f};
    f32 s_near = 1.0f, s_far = 160.0f;

    pass_geometry(camera, assets);
    pass_ssao();
    pass_shadow(light_view, light_proj, s_near, s_far);
    pass_lighting(camera, assets, light_view, light_proj, s_near, s_far);
    pass_skydome(camera, assets);
    pass_final_blit();
    pass_sprites(camera);
    pass_particles(camera, assets);
}

} // namespace tessel

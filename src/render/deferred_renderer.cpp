#include "tessel/render/deferred_renderer.hpp"
#include "tessel/core/profiler.hpp"

#include <algorithm>
#include <cmath>

namespace tessel {

bool DeferredRenderer::init(i32 width, i32 height, const std::string& shaders_dir, AssetManager& /*assets*/) {
    width_ = std::max(width, 1);
    height_ = std::max(height, 1);
    shaders_dir_ = shaders_dir;

    glGenVertexArrays(1, &empty_vao_);

    // G-Buffer: Position(RGBA16F), NormalDepth(RGBA16F), Diffuse(RGBA8), Specular(RGBA16F)
    const std::vector<ColorAttachmentDesc> gbuf_descs = {
        {GL_RGBA16F, GL_RGBA, GL_FLOAT, false, true},
        {GL_RGBA16F, GL_RGBA, GL_FLOAT, false, true},
        {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, true, true},
        {GL_RGBA16F, GL_RGBA, GL_FLOAT, false, true}
    };
    if (!gbuffer_.create(width_, height_, gbuf_descs, true)) return false;

    if (!load_all_shaders()) return false;
    return check_gl_errors("DeferredRenderer::init");
}

bool DeferredRenderer::load_all_shaders() {
    auto p = [&](const std::string& file) { return shaders_dir_ + "/" + file; };
    bool ok = true;
    ok &= geometry_shader_.load_from_files(p("geometry.vert"), p("geometry.frag"));
    ok &= debug_quad_shader_.load_from_files(p("fullscreen.vert"), p("debug_quad.frag"));
    return ok;
}

bool DeferredRenderer::reload_shaders() {
    return load_all_shaders();
}

void DeferredRenderer::shutdown() {
    if (empty_vao_ != 0) {
        glDeleteVertexArrays(1, &empty_vao_);
        empty_vao_ = 0;
    }
    geometry_shader_.destroy();
    debug_quad_shader_.destroy();
    gbuffer_.destroy();
}

void DeferredRenderer::resize(i32 width, i32 height) {
    if (width <= 0 || height <= 0) return;
    width_ = width;
    height_ = height;
    gbuffer_.resize(width_, height_);
}

void DeferredRenderer::begin_frame() {
    mesh_queue_.clear();
}

void DeferredRenderer::submit_mesh(const Mat4& transform, const Mesh* mesh, const Material& material) {
    if (!mesh || !mesh->valid()) return;
    mesh_queue_.push_back(MeshDrawCmd{transform, mesh, material});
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

void DeferredRenderer::pass_final_blit() {
    Framebuffer::bind_default(width_, height_);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    glBindVertexArray(empty_vao_);
    debug_quad_shader_.bind();
    for (int i = 0; i < 4; ++i) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(i));
    }
    // Display diffuse as uSceneMap when in Final mode, or 2x2 G-Buffer split
    debug_quad_shader_.set_int("uSceneMap", 2);
    debug_quad_shader_.set_int("uPositionMap", 0);
    debug_quad_shader_.set_int("uNormalDepthMap", 1);
    debug_quad_shader_.set_int("uDiffuseMap", 2);
    debug_quad_shader_.set_int("uSpecularMap", 3);
    debug_quad_shader_.set_int("uShadowMap", 0);
    debug_quad_shader_.set_int("uBlurredShadowMap", 0);
    debug_quad_shader_.set_int("uSSAOMap", 2);
    debug_quad_shader_.set_int("uMode", static_cast<i32>(settings_.debug_view));
    debug_quad_shader_.set_float("uESMExponent", 40.0f);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    Shader::unbind();
}

void DeferredRenderer::render(const Camera& camera, AssetManager& assets) {
    pass_geometry(camera, assets);
    pass_final_blit();
}

} // namespace tessel

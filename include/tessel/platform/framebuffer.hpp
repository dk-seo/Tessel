#pragma once

#include "tessel/core/types.hpp"
#include "tessel/platform/gl.hpp"

#include <vector>

namespace tessel {

struct ColorAttachmentDesc {
    GLenum internal_format = GL_RGBA16F;
    GLenum format = GL_RGBA;
    GLenum type = GL_FLOAT;
    bool linear_filter = true;
    bool clamp_to_edge = true;
};

class Framebuffer {
public:
    Framebuffer() = default;
    ~Framebuffer();

    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;

    bool create(i32 width, i32 height, const std::vector<ColorAttachmentDesc>& color_descs, bool with_depth = true);
    void resize(i32 width, i32 height);
    void destroy();

    void bind() const;
    static void bind_default(i32 width, i32 height);

    GLuint id() const { return fbo_; }
    GLuint color_texture(std::size_t index = 0) const {
        return (index < color_textures_.size()) ? color_textures_[index] : 0;
    }
    i32 width() const { return width_; }
    i32 height() const { return height_; }
    bool valid() const { return fbo_ != 0; }

private:
    GLuint fbo_ = 0;
    GLuint depth_rbo_ = 0;
    std::vector<GLuint> color_textures_;
    std::vector<ColorAttachmentDesc> descs_;
    i32 width_ = 0;
    i32 height_ = 0;
    bool with_depth_ = true;
};

} // namespace tessel

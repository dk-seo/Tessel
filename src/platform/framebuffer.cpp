#include "tessel/platform/framebuffer.hpp"

#include <algorithm>

namespace tessel {

Framebuffer::~Framebuffer() {
    destroy();
}

bool Framebuffer::create(i32 width, i32 height, const std::vector<ColorAttachmentDesc>& color_descs, bool with_depth) {
    destroy();

    width_ = std::max(width, 1);
    height_ = std::max(height, 1);
    descs_ = color_descs;
    with_depth_ = with_depth;

    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);

    std::vector<GLenum> draw_buffers;
    color_textures_.resize(color_descs.size(), 0);
    draw_buffers.reserve(color_descs.size());

    for (std::size_t i = 0; i < color_descs.size(); ++i) {
        const auto& desc = color_descs[i];
        GLuint tex = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, desc.internal_format, width_, height_, 0, desc.format, desc.type, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, desc.linear_filter ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, desc.linear_filter ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, desc.clamp_to_edge ? GL_CLAMP_TO_EDGE : GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, desc.clamp_to_edge ? GL_CLAMP_TO_EDGE : GL_REPEAT);

        const auto attachment = static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + i);
        glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D, tex, 0);
        color_textures_[i] = tex;
        draw_buffers.push_back(attachment);
    }

    if (!draw_buffers.empty()) {
        glDrawBuffers(static_cast<GLsizei>(draw_buffers.size()), draw_buffers.data());
    } else {
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
    }

    if (with_depth_) {
        glGenRenderbuffers(1, &depth_rbo_);
        glBindRenderbuffer(GL_RENDERBUFFER, depth_rbo_);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width_, height_);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth_rbo_);
    }

    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (status != GL_FRAMEBUFFER_COMPLETE) {
        log_msg(LogLevel::Error, "Framebuffer incomplete, status=" + std::to_string(status));
        destroy();
        return false;
    }
    return true;
}

void Framebuffer::resize(i32 width, i32 height) {
    if (width <= 0 || height <= 0) return;
    if (width == width_ && height == height_ && valid()) return;
    const auto descs_copy = descs_;
    const bool depth_copy = with_depth_;
    create(width, height, descs_copy, depth_copy);
}

void Framebuffer::destroy() {
    if (!color_textures_.empty()) {
        glDeleteTextures(static_cast<GLsizei>(color_textures_.size()), color_textures_.data());
        color_textures_.clear();
    }
    if (depth_rbo_ != 0) {
        glDeleteRenderbuffers(1, &depth_rbo_);
        depth_rbo_ = 0;
    }
    if (fbo_ != 0) {
        glDeleteFramebuffers(1, &fbo_);
        fbo_ = 0;
    }
}

void Framebuffer::bind() const {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, width_, height_);
}

void Framebuffer::bind_default(i32 width, i32 height) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
}

} // namespace tessel

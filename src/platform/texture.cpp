#include "tessel/platform/texture.hpp"

#include "stb_image.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace tessel {

Texture2D::~Texture2D() {
    destroy();
}

Texture2D::Texture2D(Texture2D&& other) noexcept
    : id_(other.id_), width_(other.width_), height_(other.height_), is_hdr_(other.is_hdr_) {
    other.id_ = 0;
}

Texture2D& Texture2D::operator=(Texture2D&& other) noexcept {
    if (this != &other) {
        destroy();
        id_ = other.id_;
        width_ = other.width_;
        height_ = other.height_;
        is_hdr_ = other.is_hdr_;
        other.id_ = 0;
    }
    return *this;
}

bool Texture2D::load_from_file(const std::string& path, bool generate_mipmaps) {
    stbi_set_flip_vertically_on_load(1);
    int w = 0, h = 0, channels = 0;
    stbi_uc* pixels = stbi_load(path.c_str(), &w, &h, &channels, 4);
    if (!pixels) {
        log_msg(LogLevel::Warn, "Failed to load texture: " + path);
        return false;
    }

    destroy();
    width_ = w;
    height_ = h;
    is_hdr_ = false;

    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    stbi_image_free(pixels);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    if (generate_mipmaps) {
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

bool Texture2D::load_hdr_from_file(const std::string& path, bool generate_mipmaps) {
    stbi_set_flip_vertically_on_load(0);
    int w = 0, h = 0, channels = 0;
    float* pixels = stbi_loadf(path.c_str(), &w, &h, &channels, 3);
    if (!pixels) {
        log_msg(LogLevel::Warn, "Failed to load HDR texture: " + path);
        return false;
    }

    destroy();
    width_ = w;
    height_ = h;
    is_hdr_ = true;

    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, w, h, 0, GL_RGB, GL_FLOAT, pixels);
    stbi_image_free(pixels);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (generate_mipmaps) {
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

bool Texture2D::create_solid(u8 r, u8 g, u8 b, u8 a) {
    destroy();
    width_ = 1;
    height_ = 1;
    is_hdr_ = false;
    const u8 data[4] = {r, g, b, a};
    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

bool Texture2D::create_checkerboard(i32 size, i32 cells, u8 c1, u8 c2) {
    destroy();
    size = std::clamp(size, 2, 8192);
    if (cells < 1) cells = 1;
    width_ = size;
    height_ = size;
    is_hdr_ = false;

    const std::size_t sz = static_cast<std::size_t>(size);
    std::vector<u8> pixels(sz * sz * 4);
    const i32 cell_px = std::max(1, size / cells);
    for (i32 y = 0; y < size; ++y) {
        for (i32 x = 0; x < size; ++x) {
            const bool alt = (((x / cell_px) + (y / cell_px)) & 1) != 0;
            u8 v = alt ? c1 : c2;
            // Subtle crisp border line between tiles
            const i32 lx = x % cell_px;
            const i32 ly = y % cell_px;
            if (lx == 0 || ly == 0) {
                v = static_cast<u8>(v * 0.72f);
            }
            const std::size_t idx = (static_cast<std::size_t>(y) * sz + static_cast<std::size_t>(x)) * 4;
            pixels[idx + 0] = v;
            pixels[idx + 1] = v;
            pixels[idx + 2] = v;
            pixels[idx + 3] = 255;
        }
    }

    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

bool Texture2D::create_radial_glow(i32 size) {
    destroy();
    size = std::clamp(size, 4, 8192);
    width_ = size;
    height_ = size;
    is_hdr_ = false;

    const std::size_t sz = static_cast<std::size_t>(size);
    std::vector<u8> pixels(sz * sz * 4);
    const f32 half = static_cast<f32>(size - 1) * 0.5f;
    for (i32 y = 0; y < size; ++y) {
        for (i32 x = 0; x < size; ++x) {
            const f32 dx = (static_cast<f32>(x) - half) / half;
            const f32 dy = (static_cast<f32>(y) - half) / half;
            const f32 r = std::sqrt(dx * dx + dy * dy);
            const f32 falloff = std::max(0.0f, 1.0f - r);
            const f32 glow = falloff * falloff;
            const u8 a = static_cast<u8>(std::min(255.0f, glow * 255.0f));
            const std::size_t idx = (static_cast<std::size_t>(y) * sz + static_cast<std::size_t>(x)) * 4;
            pixels[idx + 0] = 255;
            pixels[idx + 1] = 255;
            pixels[idx + 2] = 255;
            pixels[idx + 3] = a;
        }
    }

    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

bool Texture2D::create_empty(i32 width, i32 height, GLenum internal_format, GLenum format, GLenum type, bool linear, bool clamp) {
    destroy();
    width_ = width;
    height_ = height;
    is_hdr_ = (type == GL_FLOAT);
    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexImage2D(GL_TEXTURE_2D, 0, internal_format, width, height, 0, format, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

void Texture2D::destroy() {
    if (id_ != 0) {
        glDeleteTextures(1, &id_);
        id_ = 0;
    }
}

void Texture2D::bind(u32 slot) const {
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, id_);
}

void Texture2D::unbind(u32 slot) {
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, 0);
}

} // namespace tessel

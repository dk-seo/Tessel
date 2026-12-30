#pragma once

#include "tessel/core/types.hpp"
#include "tessel/platform/gl.hpp"

#include <string>

namespace tessel {

class Texture2D {
public:
    Texture2D() = default;
    ~Texture2D();

    Texture2D(const Texture2D&) = delete;
    Texture2D& operator=(const Texture2D&) = delete;
    Texture2D(Texture2D&& other) noexcept;
    Texture2D& operator=(Texture2D&& other) noexcept;

    bool load_from_file(const std::string& path, bool generate_mipmaps = true);
    bool load_hdr_from_file(const std::string& path, bool generate_mipmaps = true);
    bool create_solid(u8 r, u8 g, u8 b, u8 a = 255);
    bool create_checkerboard(i32 size = 128, i32 cells = 8, u8 c1 = 215, u8 c2 = 165);
    bool create_radial_glow(i32 size = 64);
    bool create_empty(i32 width, i32 height, GLenum internal_format, GLenum format, GLenum type, bool linear = true, bool clamp = true);
    void destroy();

    void bind(u32 slot = 0) const;
    static void unbind(u32 slot = 0);

    bool valid() const { return id_ != 0; }
    GLuint id() const { return id_; }
    i32 width() const { return width_; }
    i32 height() const { return height_; }
    bool is_hdr() const { return is_hdr_; }

private:
    GLuint id_ = 0;
    i32 width_ = 0;
    i32 height_ = 0;
    bool is_hdr_ = false;
};

} // namespace tessel

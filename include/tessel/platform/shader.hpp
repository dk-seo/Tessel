#pragma once

#include "tessel/core/types.hpp"
#include "tessel/platform/gl.hpp"

#include <string>
#include <unordered_map>

namespace tessel {

class Shader {
public:
    Shader() = default;
    ~Shader();

    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;
    Shader(Shader&& other) noexcept;
    Shader& operator=(Shader&& other) noexcept;

    bool load_from_files(const std::string& vert_path, const std::string& frag_path);
    bool load_from_source(const std::string& vert_src, const std::string& frag_src, const std::string& debug_name = "inline");
    bool reload();
    void destroy();

    void bind() const;
    static void unbind();
    bool valid() const { return program_ != 0; }
    GLuint id() const { return program_; }

    void set_int(const std::string& name, i32 value) const;
    void set_float(const std::string& name, f32 value) const;
    void set_vec2(const std::string& name, const Vec2& value) const;
    void set_vec3(const std::string& name, const Vec3& value) const;
    void set_vec4(const std::string& name, const Vec4& value) const;
    void set_mat3(const std::string& name, const Mat3& value) const;
    void set_mat4(const std::string& name, const Mat4& value) const;

private:
    GLint uniform_location(const std::string& name) const;
    static GLuint compile_stage(GLenum stage, const std::string& src, const std::string& debug_name);

    GLuint program_ = 0;
    std::string vert_path_;
    std::string frag_path_;
    mutable std::unordered_map<std::string, GLint> uniform_cache_;
};

} // namespace tessel

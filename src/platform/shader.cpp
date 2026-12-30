#include "tessel/platform/shader.hpp"

#include <fstream>
#include <sstream>
#include <vector>

namespace tessel {

namespace {

bool read_file_text(const std::string& path, std::string& out) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    out = oss.str();
    return true;
}

} // namespace

Shader::~Shader() {
    destroy();
}

Shader::Shader(Shader&& other) noexcept
    : program_(other.program_)
    , vert_path_(std::move(other.vert_path_))
    , frag_path_(std::move(other.frag_path_))
    , uniform_cache_(std::move(other.uniform_cache_)) {
    other.program_ = 0;
}

Shader& Shader::operator=(Shader&& other) noexcept {
    if (this != &other) {
        destroy();
        program_ = other.program_;
        vert_path_ = std::move(other.vert_path_);
        frag_path_ = std::move(other.frag_path_);
        uniform_cache_ = std::move(other.uniform_cache_);
        other.program_ = 0;
    }
    return *this;
}

GLuint Shader::compile_stage(GLenum stage, const std::string& src, const std::string& debug_name) {
    GLuint shader = glCreateShader(stage);
    const char* cstr = src.c_str();
    glShaderSource(shader, 1, &cstr, nullptr);
    glCompileShader(shader);

    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        GLint log_len = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &log_len);
        std::string info(static_cast<std::size_t>(std::max(log_len, 1)), '\0');
        glGetShaderInfoLog(shader, log_len, nullptr, info.data());
        log_msg(LogLevel::Error, "Shader compile error (" + debug_name + "): " + info);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

bool Shader::load_from_files(const std::string& vert_path, const std::string& frag_path) {
    std::string vert_src;
    std::string frag_src;
    if (!read_file_text(vert_path, vert_src)) {
        log_msg(LogLevel::Error, "Failed to read vertex shader: " + vert_path);
        return false;
    }
    if (!read_file_text(frag_path, frag_src)) {
        log_msg(LogLevel::Error, "Failed to read fragment shader: " + frag_path);
        return false;
    }

    const std::string old_vert = vert_path_;
    const std::string old_frag = frag_path_;
    vert_path_ = vert_path;
    frag_path_ = frag_path;

    if (!load_from_source(vert_src, frag_src, vert_path + " + " + frag_path)) {
        vert_path_ = old_vert;
        frag_path_ = old_frag;
        return false;
    }
    return true;
}

bool Shader::load_from_source(const std::string& vert_src, const std::string& frag_src, const std::string& debug_name) {
    GLuint vs = compile_stage(GL_VERTEX_SHADER, vert_src, debug_name + " [VS]");
    if (!vs) return false;

    GLuint fs = compile_stage(GL_FRAGMENT_SHADER, frag_src, debug_name + " [FS]");
    if (!fs) {
        glDeleteShader(vs);
        return false;
    }

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        GLint log_len = 0;
        glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &log_len);
        std::string info(static_cast<std::size_t>(std::max(log_len, 1)), '\0');
        glGetProgramInfoLog(prog, log_len, nullptr, info.data());
        log_msg(LogLevel::Error, "Shader link error (" + debug_name + "): " + info);
        glDeleteProgram(prog);
        return false;
    }

    if (program_ != 0) {
        glDeleteProgram(program_);
    }
    program_ = prog;
    uniform_cache_.clear();
    return true;
}

bool Shader::reload() {
    if (vert_path_.empty() || frag_path_.empty()) {
        return false;
    }
    return load_from_files(vert_path_, frag_path_);
}

void Shader::destroy() {
    if (program_ != 0) {
        glDeleteProgram(program_);
        program_ = 0;
    }
    uniform_cache_.clear();
}

void Shader::bind() const {
    glUseProgram(program_);
}

void Shader::unbind() {
    glUseProgram(0);
}

GLint Shader::uniform_location(const std::string& name) const {
    auto it = uniform_cache_.find(name);
    if (it != uniform_cache_.end()) {
        return it->second;
    }
    const GLint loc = glGetUniformLocation(program_, name.c_str());
    uniform_cache_[name] = loc;
    return loc;
}

void Shader::set_int(const std::string& name, i32 value) const {
    const GLint loc = uniform_location(name);
    if (loc >= 0) glUniform1i(loc, value);
}

void Shader::set_float(const std::string& name, f32 value) const {
    const GLint loc = uniform_location(name);
    if (loc >= 0) glUniform1f(loc, value);
}

void Shader::set_vec2(const std::string& name, const Vec2& value) const {
    const GLint loc = uniform_location(name);
    if (loc >= 0) glUniform2fv(loc, 1, glm::value_ptr(value));
}

void Shader::set_vec3(const std::string& name, const Vec3& value) const {
    const GLint loc = uniform_location(name);
    if (loc >= 0) glUniform3fv(loc, 1, glm::value_ptr(value));
}

void Shader::set_vec4(const std::string& name, const Vec4& value) const {
    const GLint loc = uniform_location(name);
    if (loc >= 0) glUniform4fv(loc, 1, glm::value_ptr(value));
}

void Shader::set_mat3(const std::string& name, const Mat3& value) const {
    const GLint loc = uniform_location(name);
    if (loc >= 0) glUniformMatrix3fv(loc, 1, GL_FALSE, glm::value_ptr(value));
}

void Shader::set_mat4(const std::string& name, const Mat4& value) const {
    const GLint loc = uniform_location(name);
    if (loc >= 0) glUniformMatrix4fv(loc, 1, GL_FALSE, glm::value_ptr(value));
}

} // namespace tessel

#pragma once

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace tessel {

using i8 = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using f32 = float;
using f64 = double;

using Vec2 = glm::vec2;
using Vec3 = glm::vec3;
using Vec4 = glm::vec4;
using Mat3 = glm::mat3;
using Mat4 = glm::mat4;
using Quat = glm::quat;

enum class LogLevel {
    Info,
    Warn,
    Error
};

inline void log_msg(LogLevel level, std::string_view message) {
    switch (level) {
        case LogLevel::Info:
            std::cout << "[INFO] " << message << '\n';
            break;
        case LogLevel::Warn:
            std::cerr << "[WARN] " << message << '\n';
            break;
        case LogLevel::Error:
            std::cerr << "[ERROR] " << message << '\n';
            break;
    }
}

inline std::string to_lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return out;
}

} // namespace tessel

#ifndef NDEBUG
#define TESSEL_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "[ASSERT] " << __FILE__ << ":" << __LINE__ \
                      << " (" << #cond << "): " << (msg) << '\n'; \
            std::abort(); \
        } \
    } while (0)
#else
#define TESSEL_ASSERT(cond, msg) \
    do { \
        (void)sizeof(cond); \
    } while (0)
#endif

#define TESSEL_VERIFY(cond, msg) \
    ([&]() -> bool { \
        const bool _tessel_ok = static_cast<bool>(cond); \
        if (!_tessel_ok) { \
            std::cerr << "[VERIFY] " << __FILE__ << ":" << __LINE__ \
                      << " (" << #cond << "): " << (msg) << '\n'; \
        } \
        return _tessel_ok; \
    }())

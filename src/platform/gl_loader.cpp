#include "tessel/platform/gl.hpp"

#include "tessel/core/types.hpp"

namespace tessel {

bool init_gl_loader() {
#if defined(__APPLE__)
    return true;
#else
    return true;
#endif
}

const char* gl_error_string(GLenum err) {
    switch (err) {
        case GL_NO_ERROR: return "GL_NO_ERROR";
        case GL_INVALID_ENUM: return "GL_INVALID_ENUM";
        case GL_INVALID_VALUE: return "GL_INVALID_VALUE";
        case GL_INVALID_OPERATION: return "GL_INVALID_OPERATION";
        case GL_OUT_OF_MEMORY: return "GL_OUT_OF_MEMORY";
        case GL_INVALID_FRAMEBUFFER_OPERATION: return "GL_INVALID_FRAMEBUFFER_OPERATION";
        default: return "GL_UNKNOWN_ERROR";
    }
}

bool check_gl_errors(const char* context) {
    bool ok = true;
    while (GLenum err = glGetError()) {
        if (err == GL_NO_ERROR) break;
        ok = false;
        log_msg(LogLevel::Error, std::string("OpenGL error in ") + context + ": " + gl_error_string(err));
    }
    return ok;
}

} // namespace tessel

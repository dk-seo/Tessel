#pragma once

#if defined(__APPLE__)
    #ifndef GL_SILENCE_DEPRECATION
        #define GL_SILENCE_DEPRECATION
    #endif
    #include <OpenGL/gl3.h>
#else
    #define GL_GLEXT_PROTOTYPES 1
    #if defined(_WIN32)
        #define WIN32_LEAN_AND_MEAN
        #ifndef NOMINMAX
            #define NOMINMAX
        #endif
        #include <windows.h>
    #endif
    #include <GL/gl.h>
    #include <GL/glext.h>
#endif

namespace tessel {

bool init_gl_loader();
const char* gl_error_string(GLenum err);
bool check_gl_errors(const char* context);

} // namespace tessel

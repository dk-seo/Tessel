cmake_minimum_required(VERSION 3.20)
project(Tessel VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

enable_testing()

include(FetchContent)

# ---------------------------------------------------------------------------
# Dependencies
# ---------------------------------------------------------------------------
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE
    FIND_PACKAGE_ARGS 3.3
)

FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.1
    GIT_SHALLOW TRUE
    FIND_PACKAGE_ARGS
)

set(tinyxml2_BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    tinyxml2
    GIT_REPOSITORY https://github.com/leethomason/tinyxml2.git
    GIT_TAG 10.0.0
    GIT_SHALLOW TRUE
    FIND_PACKAGE_ARGS
)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.5
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    ufbx
    GIT_REPOSITORY https://github.com/ufbx/ufbx.git
    GIT_TAG v0.16.0
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG master
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG 0.11.21
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    lua
    GIT_REPOSITORY https://github.com/lua/lua.git
    GIT_TAG v5.4.7
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(glfw glm tinyxml2 imgui ufbx stb miniaudio lua)

# ---------------------------------------------------------------------------
# Helper targets for non-CMake dependencies
# ---------------------------------------------------------------------------
if(NOT TARGET ufbx)
    add_library(ufbx STATIC ${ufbx_SOURCE_DIR}/ufbx.c)
    target_include_directories(ufbx PUBLIC ${ufbx_SOURCE_DIR})
    if(MSVC)
        target_compile_options(ufbx PRIVATE /W0)
    else()
        target_compile_options(ufbx PRIVATE -w)
    endif()
endif()

if(NOT TARGET lua_core)
    file(GLOB TESSEL_LUA_SOURCES "${lua_SOURCE_DIR}/*.c")
    list(FILTER TESSEL_LUA_SOURCES EXCLUDE REGEX "/(lua|luac|onelua|ltests)\\.c$")
    add_library(lua_core STATIC ${TESSEL_LUA_SOURCES})
    target_include_directories(lua_core PUBLIC ${lua_SOURCE_DIR})
    if(UNIX)
        target_compile_definitions(lua_core PUBLIC LUA_USE_POSIX)
    endif()
    if(MSVC)
        target_compile_options(lua_core PRIVATE /W0)
    else()
        target_compile_options(lua_core PRIVATE -w)
    endif()
endif()

add_library(imgui_glfw_gl3 STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui_glfw_gl3 PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui_glfw_gl3 PUBLIC glfw)
if(APPLE)
    target_compile_definitions(imgui_glfw_gl3 PUBLIC
        GL_SILENCE_DEPRECATION
    )
endif()

find_package(OpenGL REQUIRED)
find_package(Threads REQUIRED)

set(TESSEL_PLATFORM_LIBS OpenGL::GL Threads::Threads)
set(TESSEL_PLATFORM_DEFS "")
if(APPLE)
    list(APPEND TESSEL_PLATFORM_LIBS
        "-framework Cocoa"
        "-framework IOKit"
        "-framework CoreVideo"
        "-framework CoreAudio"
        "-framework AudioToolbox"
        "-framework CoreFoundation"
    )
    list(APPEND TESSEL_PLATFORM_DEFS GL_SILENCE_DEPRECATION)
elseif(UNIX)
    list(APPEND TESSEL_PLATFORM_LIBS ${CMAKE_DL_LIBS} m)
endif()

set(TESSEL_DEFAULT_SHADERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
set(TESSEL_DEFAULT_SCRIPTS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/scripts")

# ---------------------------------------------------------------------------
# Common interface settings
# ---------------------------------------------------------------------------
add_library(tessel_warnings INTERFACE)
if(MSVC)
    target_compile_options(tessel_warnings INTERFACE /W4 /permissive-)
else()
    target_compile_options(tessel_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# tessel_core
# ---------------------------------------------------------------------------
add_library(tessel_core STATIC
    src/core/clock.cpp
    src/core/memory.cpp
    src/core/string_id.cpp
    src/core/state_machine.cpp
    src/core/reflection.cpp
    src/core/job_system.cpp
    src/core/profiler.cpp
    src/core/system_manager.cpp
    src/core/collision.cpp
    src/core/ecs.cpp
    src/core/xml_loader.cpp
    src/core/audio_impl.cpp
    src/core/audio.cpp
)
target_include_directories(tessel_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${stb_SOURCE_DIR}
    ${miniaudio_SOURCE_DIR}
)
target_link_libraries(tessel_core PUBLIC glm::glm tinyxml2::tinyxml2 Threads::Threads)
target_link_libraries(tessel_core PRIVATE tessel_warnings)
target_compile_definitions(tessel_core PUBLIC
    TESSEL_DEFAULT_SHADERS_DIR="${TESSEL_DEFAULT_SHADERS_DIR}"
)
if(APPLE)
    target_link_libraries(tessel_core PUBLIC
        "-framework CoreAudio"
        "-framework AudioToolbox"
        "-framework CoreFoundation"
    )
elseif(UNIX)
    target_link_libraries(tessel_core PUBLIC ${CMAKE_DL_LIBS} m)
endif()

# ---------------------------------------------------------------------------
# tessel_platform
# ---------------------------------------------------------------------------
add_library(tessel_platform STATIC
    src/platform/gl_loader.cpp
    src/platform/stb_image_impl.cpp
    src/platform/window.cpp
    src/platform/input.cpp
    src/platform/shader.cpp
    src/platform/texture.cpp
    src/platform/framebuffer.cpp
    src/platform/mesh.cpp
)
target_include_directories(tessel_platform PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${stb_SOURCE_DIR}
)
target_link_libraries(tessel_platform PUBLIC tessel_core glfw ufbx ${TESSEL_PLATFORM_LIBS})
target_link_libraries(tessel_platform PRIVATE tessel_warnings)
target_compile_definitions(tessel_platform PUBLIC ${TESSEL_PLATFORM_DEFS})

# ---------------------------------------------------------------------------
# tessel_render
# ---------------------------------------------------------------------------
add_library(tessel_render STATIC
    src/render/camera.cpp
    src/render/material.cpp
    src/render/asset_manager.cpp
    src/render/deferred_renderer.cpp
)
target_include_directories(tessel_render PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tessel_render PUBLIC tessel_platform)
target_link_libraries(tessel_render PRIVATE tessel_warnings)

# ---------------------------------------------------------------------------
# tessel_editor
# ---------------------------------------------------------------------------
add_library(tessel_editor STATIC
    src/editor/editor_ui.cpp
)
target_include_directories(tessel_editor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tessel_editor PUBLIC tessel_render imgui_glfw_gl3)
target_link_libraries(tessel_editor PRIVATE tessel_warnings)

# ---------------------------------------------------------------------------
# tessel_engine (generic ECS components)
# ---------------------------------------------------------------------------
add_library(tessel_engine STATIC
    src/engine/components.cpp
)
target_include_directories(tessel_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tessel_engine PUBLIC tessel_render)
target_link_libraries(tessel_engine PRIVATE tessel_warnings)

# ---------------------------------------------------------------------------
# tessel_script (language-agnostic scripting runtime + Lua 5.4 backend)
# ---------------------------------------------------------------------------
add_library(tessel_script STATIC
    src/script/script_manager.cpp
    src/script/script_component.cpp
    src/script/lua_backend.cpp
)
target_include_directories(tessel_script PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tessel_script PUBLIC tessel_engine)
target_link_libraries(tessel_script PRIVATE lua_core tessel_warnings)
target_compile_definitions(tessel_script PUBLIC
    TESSEL_DEFAULT_SCRIPTS_DIR="${TESSEL_DEFAULT_SCRIPTS_DIR}"
)

# ---------------------------------------------------------------------------
# tessel_samples (procedural sample games + host)
# ---------------------------------------------------------------------------
add_library(tessel_samples STATIC
    samples/arena_dodger.cpp
    samples/brick_breaker.cpp
    samples/ray_pick_shooter.cpp
    samples/lua_sample_game.cpp
    samples/sample_host.cpp
)
target_include_directories(tessel_samples PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tessel_samples PUBLIC tessel_script tessel_editor)
target_link_libraries(tessel_samples PRIVATE tessel_warnings)

# ---------------------------------------------------------------------------
# Main executable
# ---------------------------------------------------------------------------
add_executable(Tessel src/main.cpp)
target_link_libraries(Tessel PRIVATE tessel_samples tessel_warnings)

# ---------------------------------------------------------------------------
# Unit & Sample Integration Tests (modular TDD suites mirroring src/)
# ---------------------------------------------------------------------------
add_executable(tessel_tests
    tests/test_main.cpp
    tests/core/clock.cpp
    tests/core/memory.cpp
    tests/core/string_id.cpp
    tests/core/handle.cpp
    tests/core/event_bus.cpp
    tests/core/job_system.cpp
    tests/core/profiler.cpp
    tests/core/system_manager.cpp
    tests/core/ecs.cpp
    tests/core/reflection.cpp
    tests/core/xml_loader.cpp
    tests/core/state_machine.cpp
    tests/core/collision.cpp
    tests/core/audio.cpp
    tests/platform/input.cpp
    tests/platform/mesh.cpp
    tests/render/camera.cpp
    tests/render/material.cpp
    tests/engine/components.cpp
    tests/script/script_manager.cpp
    tests/script/lua_backend.cpp
    tests/samples/arena_dodger.cpp
    tests/samples/brick_breaker.cpp
    tests/samples/ray_pick_shooter.cpp
    tests/samples/lua_sample_game.cpp
)
target_include_directories(tessel_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
target_link_libraries(tessel_tests PRIVATE tessel_samples tessel_warnings)

foreach(TESSEL_TEST_SUITE
    core.clock
    core.memory
    core.string_id
    core.handle
    core.event_bus
    core.job_system
    core.profiler
    core.system_manager
    core.ecs
    core.reflection
    core.xml
    core.state
    core.collision
    core.audio
    platform.input
    platform.mesh
    render.camera
    render.material
    engine.components
    script.manager
    script.lua
    samples.arena
    samples.breakout
    samples.gallery
    samples.lua
)
    add_test(NAME tessel_tests.${TESSEL_TEST_SUITE} COMMAND tessel_tests --suite ${TESSEL_TEST_SUITE})
endforeach()

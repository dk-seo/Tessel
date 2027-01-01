cmake_minimum_required(VERSION 3.20)
project(Tessel VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

enable_testing()
include(FetchContent)

FetchContent_Declare(glm GIT_REPOSITORY https://github.com/g-truc/glm.git GIT_TAG 1.0.1 GIT_SHALLOW TRUE FIND_PACKAGE_ARGS)
set(tinyxml2_BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_Declare(tinyxml2 GIT_REPOSITORY https://github.com/leethomason/tinyxml2.git GIT_TAG 10.0.0 GIT_SHALLOW TRUE FIND_PACKAGE_ARGS)
FetchContent_Declare(stb GIT_REPOSITORY https://github.com/nothings/stb.git GIT_TAG master GIT_SHALLOW TRUE)
FetchContent_Declare(miniaudio GIT_REPOSITORY https://github.com/mackron/miniaudio.git GIT_TAG 0.11.21 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(glm tinyxml2 stb miniaudio)
find_package(Threads REQUIRED)

add_library(tessel_warnings INTERFACE)
if(MSVC)
    target_compile_options(tessel_warnings INTERFACE /W4 /permissive-)
else()
    target_compile_options(tessel_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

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
if(APPLE)
    target_link_libraries(tessel_core PUBLIC
        "-framework CoreAudio"
        "-framework AudioToolbox"
        "-framework CoreFoundation"
    )
elseif(UNIX)
    target_link_libraries(tessel_core PUBLIC ${CMAKE_DL_LIBS} m)
endif()

add_executable(Tessel src/main.cpp)
target_link_libraries(Tessel PRIVATE tessel_core tessel_warnings)

add_executable(tessel_tests tests/test_main.cpp)
target_link_libraries(tessel_tests PRIVATE tessel_core tessel_warnings)
add_test(NAME tessel_tests COMMAND tessel_tests)

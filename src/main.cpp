#include "tessel/core/clock.hpp"
#include "tessel/platform/gl.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/platform/mesh.hpp"
#include "tessel/platform/shader.hpp"
#include "tessel/platform/window.hpp"
#include "tessel/render/camera.hpp"

#include <GLFW/glfw3.h>
#include <cstring>
#include <iostream>

int main(int argc, char** argv) {
    bool headless = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--headless-smoke") == 0) headless = true;
    }

    tessel::Window window;
    if (!window.init({1280, 720, "Tessel Lesson 07 — OpenGL 4.1 Meshes", !headless, !headless, false})) {
        return 1;
    }
    tessel::EventBus bus;
    tessel::Input input;
    input.attach(window, &bus);

    tessel::Shader shader;
    const std::string sd = TESSEL_DEFAULT_SHADERS_DIR;
    if (!shader.load_from_files(sd + "/geometry.vert", sd + "/forward_demo.frag")) {
        return 1;
    }

    auto cube = tessel::Mesh::create_cube();
    auto sphere = tessel::Mesh::create_sphere(16, 24);
    auto torus = tessel::Mesh::create_torus(0.5f, 0.14f, 32, 16);

    tessel::Camera camera;
    camera.set_perspective(45.0f, window.aspect_ratio(), 0.5f, 100.0f);
    window.on_framebuffer_resize = [&](tessel::i32 fbw, tessel::i32 fbh) {
        if (fbw > 0 && fbh > 0) camera.set_perspective(45.0f, window.aspect_ratio(), 0.5f, 100.0f);
    };
    camera.set_position({0.0f, 3.0f, 8.0f});
    camera.set_target({0.0f, 0.0f, 0.0f});
    camera.update_view();
    tessel::DebugCamera debug_cam;

    tessel::Clock clock(1.0 / 60.0);
    tessel::f32 angle = 0.0f;
    int frames = 0;

    while (!window.should_close() && (!headless || frames < 3)) {
        input.begin_frame();
        window.poll_events();
        const tessel::f32 dt = headless ? (1.0f / 60.0f) : clock.tick();
        if (input.consume_key_trigger(GLFW_KEY_ESCAPE)) window.request_close();
        angle += dt * 45.0f;
        debug_cam.update(camera, input, dt, !headless);

        glViewport(0, 0, window.framebuffer_width(), window.framebuffer_height());
        glClearColor(0.08f, 0.10f, 0.16f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);

        shader.bind();
        shader.set_mat4("uView", camera.view());
        shader.set_mat4("uProjection", camera.projection());
        shader.set_vec3("uLightDir", {-0.4f, -0.8f, -0.5f});

        auto draw_one = [&](const tessel::Mesh& mesh, const tessel::Vec3& pos, const tessel::Vec3& color) {
            tessel::Mat4 m = glm::translate(tessel::Mat4(1.0f), pos);
            m = glm::rotate(m, glm::radians(angle), {0.3f, 1.0f, 0.1f});
            shader.set_mat4("uModel", m);
            shader.set_mat3("uNormalMatrix", glm::transpose(glm::inverse(tessel::Mat3(m))));
            shader.set_vec3("uColor", color);
            mesh.draw();
        };

        draw_one(cube,   {-2.5f, 0.0f, 0.0f}, {0.95f, 0.35f, 0.35f});
        draw_one(sphere, { 0.0f, 0.0f, 0.0f}, {0.25f, 0.85f, 1.00f});
        draw_one(torus,  { 2.5f, 0.0f, 0.0f}, {1.00f, 0.72f, 0.22f});

        window.swap_buffers();
        input.clear_triggers();
        ++frames;
    }

    const bool ok = tessel::check_gl_errors("lesson07");
    cube.destroy();
    sphere.destroy();
    torus.destroy();
    shader.destroy();
    window.shutdown();
    return ok ? 0 : 1;
}

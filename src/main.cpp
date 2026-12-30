#include "tessel/core/clock.hpp"
#include "tessel/core/ecs.hpp"
#include "tessel/editor/editor_ui.hpp"
#include "tessel/engine/components.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/platform/window.hpp"
#include "tessel/render/asset_manager.hpp"
#include "tessel/render/camera.hpp"
#include "tessel/render/deferred_renderer.hpp"

#include <GLFW/glfw3.h>
#include <cstring>

int main(int argc, char** argv) {
    bool headless = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--headless-smoke") == 0) headless = true;
    }

    tessel::register_engine_components();
    tessel::Window window;
    if (!window.init({1280, 720, "Tessel Lesson 12 — Dear ImGui Editor (F1)", !headless, !headless, false})) return 1;

    tessel::EventBus bus;
    tessel::Input input;
    input.attach(window, &bus);

    tessel::AssetManager assets;
    assets.init_procedural();

    tessel::DeferredRenderer renderer;
    if (!renderer.init(window.framebuffer_width(), window.framebuffer_height(), assets.shaders_dir(), assets)) return 1;

    tessel::Camera camera;
    camera.set_perspective(45.0f, window.aspect_ratio(), 0.5f, 100.0f);
    window.on_framebuffer_resize = [&](tessel::i32 fbw, tessel::i32 fbh) {
        if (fbw > 0 && fbh > 0) {
            renderer.resize(fbw, fbh);
            camera.set_perspective(45.0f, window.aspect_ratio(), 0.5f, 100.0f);
        }
    };
    camera.set_position({0.0f, 6.0f, 12.0f});
    camera.set_target({0.0f, 1.0f, 0.0f});
    camera.update_view();
    tessel::DebugCamera debug_cam;

    tessel::World world;
    auto spawn = [&](const char* name, const char* mesh, const char* mat, tessel::Vec3 pos, tessel::Vec3 scale) {
        auto* e = world.create_entity(name);
        auto* tc = e->add_component<tessel::TransformComponent>();
        tc->position = pos; tc->scale = scale;
        auto* mr = e->add_component<tessel::MeshRendererComponent>(&renderer, &assets);
        mr->mesh_name = mesh; mr->material_name = mat;
        return e;
    };
    spawn("Floor", "Cube", "FloorGrid", {0, -0.5f, 0}, {16, 1, 16});
    spawn("Cube", "Cube", "BrickCoral", {-3.0f, 1.0f, 0}, {2, 2, 2});
    spawn("Sphere", "Sphere", "PlayerCyan", {0.0f, 1.2f, 0}, {2.2f, 2.2f, 2.2f});
    spawn("Torus", "Torus", "AccretionOrange", {3.2f, 1.4f, 0}, {2.6f, 2.6f, 2.6f});
    auto* light_e = world.create_entity("KeyLight", "Light");
    light_e->add_component<tessel::TransformComponent>()->position = {0, 5.5f, 3.0f};
    light_e->add_component<tessel::PointLightComponent>(&renderer)->color = {1.0f, 0.85f, 0.55f, 4.5f};
    world.init_all();

    tessel::EditorUI editor;
    if (!headless) editor.init(window);

    tessel::EditorSampleInfo info{{"Editor Sandbox"}, 0, "Editor Sandbox",
                                  "Inspect reflected components, debug views, and profiler.",
                                  "RMB/MMB/Scroll: Camera"};
    tessel::EditorCallbacks cb;
    cb.on_reload_shaders = [&]() { renderer.reload_shaders(); };
    cb.on_reset_camera = [&]() {
        camera.set_position({0.0f, 6.0f, 12.0f});
        camera.set_target({0.0f, 1.0f, 0.0f});
        camera.update_view();
    };

    tessel::Clock clock(1.0 / 60.0);
    int frames = 0;
    while (!window.should_close() && (!headless || frames < 3)) {
        input.begin_frame();
        window.poll_events();
        const tessel::f32 dt = headless ? (1.0f / 60.0f) : clock.tick();
        if (input.consume_key_trigger(GLFW_KEY_F1)) editor.toggle_visible();
        if (!editor.wants_keyboard_capture()) {
            if (input.consume_key_trigger(GLFW_KEY_ESCAPE)) window.request_close();
            if (input.consume_key_trigger(GLFW_KEY_F6)) {
                auto& s = renderer.settings();
                s.debug_view = (s.debug_view == tessel::DebugView::GBuffers) ? tessel::DebugView::Final : tessel::DebugView::GBuffers;
            }
            if (input.consume_key_trigger(GLFW_KEY_F7)) {
                auto& s = renderer.settings();
                s.debug_view = (s.debug_view == tessel::DebugView::ShadowMap) ? tessel::DebugView::Final : tessel::DebugView::ShadowMap;
            }
            if (input.consume_key_trigger(GLFW_KEY_F8)) {
                auto& s = renderer.settings();
                s.debug_view = (s.debug_view == tessel::DebugView::BlurredShadow) ? tessel::DebugView::Final : tessel::DebugView::BlurredShadow;
            }
            if (input.consume_key_trigger(GLFW_KEY_F9)) renderer.reload_shaders();
        }
        debug_cam.update(camera, input, dt, !editor.wants_mouse_capture(), !editor.wants_keyboard_capture());

        renderer.begin_frame();
        world.draw_all(dt);
        renderer.render(camera, assets);

        if (!headless) {
            editor.begin_frame();
            editor.draw(world, renderer, camera, clock.fps(), info, cb);
            editor.end_frame();
        }
        window.swap_buffers();
        input.clear_triggers();
        ++frames;
    }

    const bool ok = tessel::check_gl_errors("lesson12");
    editor.shutdown();
    world.clear();
    renderer.shutdown();
    assets.shutdown();
    window.shutdown();
    return ok ? 0 : 1;
}

#include "tessel/samples/sample_host.hpp"
#include "tessel/core/profiler.hpp"
#include "tessel/engine/components.hpp"
#include "tessel/samples/arena_dodger.hpp"
#include "tessel/samples/brick_breaker.hpp"
#include "tessel/samples/lua_sample_game.hpp"
#include "tessel/samples/python_sample_game.hpp"
#include "tessel/samples/ray_pick_shooter.hpp"
#include "tessel/script/lua_backend.hpp"
#include "tessel/script/script_component.hpp"
#ifdef TESSEL_HAS_PYTHON
#include "tessel/script/python_backend.hpp"
#endif

#include <GLFW/glfw3.h>

namespace tessel {

std::size_t SampleHost::find_sample_index(const std::string& selector) const {
    if (selector == "1") return 0;
    if (selector == "2" && samples_.size() > 1) return 1;
    if (selector == "3" && samples_.size() > 2) return 2;
    if (selector == "4" && samples_.size() > 3) return 3;
    if (selector == "5" && samples_.size() > 4) return 4;

    const std::string key = to_lower(selector);
    for (std::size_t i = 0; i < samples_.size(); ++i) {
        if (to_lower(samples_[i]->id()) == key) {
            return i;
        }
    }
    return 0;
}

bool SampleHost::init(const HostOptions& options) {
    options_ = options;
    register_engine_components();
    register_script_components();

    WindowConfig wcfg;
    wcfg.width = 1280;
    wcfg.height = 720;
    wcfg.title = "Tessel — Procedural Sample Games (C++20 / OpenGL 4.1)";
    wcfg.visible = !options_.headless_smoke;
    wcfg.vsync = !options_.headless_smoke;

    if (!window_.init(wcfg)) {
        return false;
    }

    input_.attach(window_, &event_bus_);
    assets_.init_procedural();

    if (!renderer_.init(window_.framebuffer_width(), window_.framebuffer_height(), assets_.shaders_dir(), assets_)) {
        log_msg(LogLevel::Error, "Failed to initialize DeferredRenderer");
        return false;
    }

    window_.on_framebuffer_resize = [this](i32 fbw, i32 fbh) {
        renderer_.resize(fbw, fbh);
        camera_.set_perspective(45.0f, window_.aspect_ratio(), 0.5f, 1000.0f);
    };
    camera_.set_perspective(45.0f, window_.aspect_ratio(), 0.5f, 1000.0f);

    ctx_.world = &world_;
    ctx_.assets = &assets_;
    ctx_.renderer = &renderer_;
    ctx_.camera = &camera_;
    ctx_.input = &input_;
    ctx_.events = &event_bus_;
    ctx_.window = &window_;

    comp_ctx_.set(&renderer_);
    comp_ctx_.set(&assets_);
    comp_ctx_.set(&world_);
    comp_ctx_.set(&script_manager_);

    script_manager_.register_backend(std::make_unique<LuaBackend>());
#ifdef TESSEL_HAS_PYTHON
    script_manager_.register_backend(std::make_unique<PythonBackend>());
#endif
    ScriptHostContext sctx;
    sctx.world = &world_;
    sctx.events = &event_bus_;
    sctx.input = &input_;
    sctx.renderer = &renderer_;
    sctx.assets = &assets_;
    sctx.comp_ctx = &comp_ctx_;
    sctx.state = &script_state_;
    sctx.scripts = &script_manager_;
    sctx.ui_captures_keyboard = &ctx_.ui_captures_keyboard;
    sctx.ui_captures_mouse = &ctx_.ui_captures_mouse;
    script_manager_.init_all(sctx);

    ctx_.script_manager = &script_manager_;
    ctx_.script_state = &script_state_;

    samples_.push_back(std::make_unique<ArenaDodgerSample>());
    samples_.push_back(std::make_unique<BrickBreakerSample>());
    samples_.push_back(std::make_unique<RayPickShooterSample>());
    samples_.push_back(std::make_unique<LuaSampleGame>());
    samples_.push_back(std::make_unique<PythonSampleGame>());

    active_index_ = find_sample_index(options_.initial_sample);
    if (!options_.headless_smoke) {
        switch_sample(active_index_);
        editor_ui_.init(window_);
        editor_ui_.set_visible(options_.show_editor);
    }

    clock_.reset();
    return check_gl_errors("SampleHost::init");
}

void SampleHost::switch_sample(std::size_t index) {
    if (index >= samples_.size()) return;
    if (active_index_ < samples_.size() && !world_.entities().empty()) {
        samples_[active_index_]->on_exit();
    }
    world_.clear();
    active_index_ = index;
    samples_[active_index_]->on_enter(ctx_);
    window_.set_title("Tessel — " + samples_[active_index_]->name());
    log_msg(LogLevel::Info, "Loaded sample game: " + samples_[active_index_]->name() +
                                " (" + std::to_string(world_.entities().size()) + " entities)");
}

void SampleHost::restart_sample() {
    switch_sample(active_index_);
}

void SampleHost::handle_shortcuts() {
    if (input_.consume_key_trigger(GLFW_KEY_F6)) {
        auto& s = renderer_.settings();
        s.debug_view = (s.debug_view == DebugView::GBuffers) ? DebugView::Final : DebugView::GBuffers;
    }
    if (input_.consume_key_trigger(GLFW_KEY_F7)) {
        auto& s = renderer_.settings();
        s.debug_view = (s.debug_view == DebugView::ShadowMap) ? DebugView::Final : DebugView::ShadowMap;
    }
    if (input_.consume_key_trigger(GLFW_KEY_F8)) {
        auto& s = renderer_.settings();
        s.debug_view = (s.debug_view == DebugView::BlurredShadow) ? DebugView::Final : DebugView::BlurredShadow;
    }
    if (input_.consume_key_trigger(GLFW_KEY_F9)) {
        renderer_.reload_shaders();
    }
    if (input_.consume_key_trigger(GLFW_KEY_F10)) {
        script_manager_.reload_all_files();
    }
    if (input_.consume_key_trigger(GLFW_KEY_R)) {
        restart_sample();
    }
    if (input_.consume_key_trigger(GLFW_KEY_ESCAPE)) {
        window_.request_close();
    }

    for (std::size_t i = 0; i < samples_.size() && i < 9; ++i) {
        if (input_.consume_key_trigger(GLFW_KEY_1 + static_cast<i32>(i))) {
            switch_sample(i);
        }
    }
}

int SampleHost::run() {
    if (options_.headless_smoke) {
        bool all_ok = true;
        for (std::size_t si = 0; si < samples_.size(); ++si) {
            switch_sample(si);
            for (int frame = 0; frame < 3; ++frame) {
                const f32 dt = 1.0f / 60.0f;
                samples_[active_index_]->on_update(dt);
                world_.update_all(dt);
                renderer_.update_particles(dt);

                renderer_.begin_frame();
                samples_[active_index_]->on_draw(dt);
                world_.draw_all(dt);
                renderer_.render(camera_, assets_);
                window_.swap_buffers();
            }
            const bool gl_ok = check_gl_errors(samples_[active_index_]->id().c_str());
            log_msg(LogLevel::Info, "Smoke [" + samples_[active_index_]->id() + "]: entities=" +
                                        std::to_string(world_.entities().size()) +
                                        " meshes=" + std::to_string(renderer_.draw_calls_meshes()) +
                                        " gl_ok=" + (gl_ok ? "true" : "false"));
            all_ok &= gl_ok && (renderer_.draw_calls_meshes() > 0);
        }
        return all_ok ? 0 : 1;
    }

    EditorSampleInfo info;
    for (const auto& s : samples_) {
        info.sample_names.push_back(s->name());
    }

    EditorCallbacks cb;
    cb.on_select_sample = [this](std::size_t idx) { switch_sample(idx); };
    cb.on_restart_sample = [this]() { restart_sample(); };
    cb.on_reload_shaders = [this]() { renderer_.reload_shaders(); };
    cb.on_reload_scripts = [this]() { script_manager_.reload_all_files(); };
    cb.on_eval_script = [this](int lang_idx, const std::string& code) -> std::pair<bool, std::string> {
        const ScriptLanguage lang = (lang_idx == 1) ? ScriptLanguage::Python : ScriptLanguage::Lua;
        std::string output;
        const bool ok = script_manager_.eval(lang, code, &output);
        return {ok, output};
    };
    cb.on_reset_camera = [this]() { samples_[active_index_]->reset_camera(); };
    cb.on_draw_game_hud = [this]() { samples_[active_index_]->on_draw_hud(); };

    while (!window_.should_close()) {
        input_.begin_frame();
        window_.poll_events();

        const f32 dt = clock_.tick();
        if (input_.consume_key_trigger(GLFW_KEY_F1)) {
            editor_ui_.toggle_visible();
        }
        if (!editor_ui_.wants_keyboard_capture()) {
            handle_shortcuts();
        }

        ctx_.viewport_size = Vec2{static_cast<f32>(window_.width()), static_cast<f32>(window_.height())};
        ctx_.ui_captures_mouse = editor_ui_.wants_mouse_capture();
        ctx_.ui_captures_keyboard = editor_ui_.wants_keyboard_capture();
        while (clock_.consume_fixed_step()) {
            const f32 fdt = clock_.fixed_dt();
            samples_[active_index_]->on_update(fdt);
            world_.update_all(fdt);
            renderer_.update_particles(fdt);
            input_.clear_triggers();
        }

        debug_camera_.update(camera_, input_, dt, !ctx_.ui_captures_mouse, !ctx_.ui_captures_keyboard);

        renderer_.begin_frame();
        samples_[active_index_]->on_draw(dt);
        world_.draw_all(dt);
        renderer_.render(camera_, assets_);

        info.active_index = active_index_;
        info.active_name = samples_[active_index_]->name();
        info.description = samples_[active_index_]->description();
        info.controls_hint = samples_[active_index_]->controls_hint();

        editor_ui_.begin_frame();
        editor_ui_.draw(world_, renderer_, camera_, clock_.fps(), info, cb, &comp_ctx_);
        editor_ui_.end_frame();

        window_.swap_buffers();
    }

    return 0;
}

void SampleHost::shutdown() {
    if (active_index_ < samples_.size()) {
        samples_[active_index_]->on_exit();
    }
    editor_ui_.shutdown();
    world_.clear();
    script_manager_.shutdown_all();
    renderer_.shutdown();
    assets_.shutdown();
    window_.shutdown();
}

} // namespace tessel

#pragma once

#include "tessel/core/clock.hpp"
#include "tessel/core/ecs.hpp"
#include "tessel/core/event_bus.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/editor/editor_ui.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/platform/window.hpp"
#include "tessel/render/asset_manager.hpp"
#include "tessel/render/camera.hpp"
#include "tessel/render/deferred_renderer.hpp"
#include "tessel/samples/sample_game.hpp"
#include "tessel/script/script_manager.hpp"

#include <memory>
#include <string>
#include <vector>

namespace tessel {

struct HostOptions {
    std::string initial_sample = "arena";
    bool headless_smoke = false;
    bool show_editor = true;
};

class SampleHost {
public:
    bool init(const HostOptions& options);
    int run();
    void shutdown();

private:
    void switch_sample(std::size_t index);
    void restart_sample();
    void handle_shortcuts();
    std::size_t find_sample_index(const std::string& selector) const;

    HostOptions options_;
    Window window_;
    EventBus event_bus_;
    Input input_;
    Clock clock_{1.0 / 60.0};
    AssetManager assets_;
    DeferredRenderer renderer_;
    Camera camera_;
    DebugCamera debug_camera_;
    // Script runtime MUST outlive world_ so ScriptComponent::on_shutdown()
    // executes while Lua/Python VMs are still alive.
    ComponentContext comp_ctx_;
    ScriptStateStore script_state_;
    ScriptManager script_manager_;
    World world_;
    EditorUI editor_ui_;
    SampleContext ctx_;

    std::vector<std::unique_ptr<ISampleGame>> samples_;
    std::size_t active_index_ = 0;
};

} // namespace tessel

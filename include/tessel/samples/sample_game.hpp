#pragma once

#include "tessel/core/types.hpp"

#include <string>

namespace tessel {

class AssetManager;
class Camera;
class DeferredRenderer;
class EventBus;
class Input;
class ScriptManager;
class ScriptStateStore;
class Window;
class World;

struct SampleScoreEvent {
    std::string sample_id;
    i32 delta = 0;
    i32 total = 0;
};

struct SampleContext {
    World* world = nullptr;
    AssetManager* assets = nullptr;
    DeferredRenderer* renderer = nullptr;
    Camera* camera = nullptr;
    Input* input = nullptr;
    EventBus* events = nullptr;
    Window* window = nullptr;
    ScriptManager* script_manager = nullptr;
    ScriptStateStore* script_state = nullptr;
    Vec2 viewport_size{0.0f};
    bool ui_captures_mouse = false;
    bool ui_captures_keyboard = false;
};

class ISampleGame {
public:
    virtual ~ISampleGame() = default;

    virtual std::string id() const = 0;
    virtual std::string name() const = 0;
    virtual std::string description() const = 0;
    virtual std::string controls_hint() const = 0;

    virtual void on_enter(SampleContext& ctx) = 0;
    virtual void on_update(f32 dt) = 0;
    virtual void on_draw(f32 /*dt*/) {}
    virtual void on_draw_hud() {}
    virtual void on_exit() {}
    virtual void reset_camera() {}
};

} // namespace tessel

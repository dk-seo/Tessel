#pragma once

#include "tessel/core/ecs.hpp"
#include "tessel/core/event_bus.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/engine/components.hpp"
#include "tessel/platform/input.hpp"
#include "tessel/script/lua_backend.hpp"
#ifdef TESSEL_HAS_PYTHON
#include "tessel/script/python_backend.hpp"
#endif
#include "tessel/script/script_component.hpp"
#include "tessel/script/script_manager.hpp"

#include <memory>

namespace tessel::test {

// RAII test fixture owning World + ScriptManager in safe destruction order
// (World clears ScriptComponents BEFORE ScriptManager shuts down backends).
struct ScriptTestFixture {
    ComponentContext comp_ctx;
    ScriptStateStore state;
    EventBus events;
    Input input;
    ScriptManager mgr;
    World world;
    bool ui_captures_keyboard = false;
    bool ui_captures_mouse = false;
    LuaBackend* lua_ptr = nullptr;
#ifdef TESSEL_HAS_PYTHON
    PythonBackend* python_ptr = nullptr;
#endif

    ScriptTestFixture() {
        register_engine_components();
        register_script_components();
        comp_ctx.set(&world);
        comp_ctx.set(&mgr);
    }

    ~ScriptTestFixture() {
        world.clear();
        mgr.shutdown_all();
    }

    ScriptTestFixture(const ScriptTestFixture&) = delete;
    ScriptTestFixture& operator=(const ScriptTestFixture&) = delete;

    bool init_lua(u32 instruction_limit = 2000000) {
        auto lua = std::make_unique<LuaBackend>();
        lua->set_instruction_limit(instruction_limit);
        lua_ptr = lua.get();
        mgr.register_backend(std::move(lua));
        return init_host();
    }

#ifdef TESSEL_HAS_PYTHON
    bool init_python() {
        auto py = std::make_unique<PythonBackend>();
        python_ptr = py.get();
        mgr.register_backend(std::move(py));
        return init_host();
    }

    bool init_both(u32 lua_instruction_limit = 2000000) {
        auto lua = std::make_unique<LuaBackend>();
        lua->set_instruction_limit(lua_instruction_limit);
        lua_ptr = lua.get();
        mgr.register_backend(std::move(lua));

        auto py = std::make_unique<PythonBackend>();
        python_ptr = py.get();
        mgr.register_backend(std::move(py));
        return init_host();
    }
#endif

    bool init_host() {
        ScriptHostContext sctx;
        sctx.world = &world;
        sctx.events = &events;
        sctx.input = &input;
        sctx.comp_ctx = &comp_ctx;
        sctx.state = &state;
        sctx.scripts = &mgr;
        sctx.ui_captures_keyboard = &ui_captures_keyboard;
        sctx.ui_captures_mouse = &ui_captures_mouse;
        return mgr.init_all(sctx);
    }
};

} // namespace tessel::test

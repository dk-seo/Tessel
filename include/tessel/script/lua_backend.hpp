#pragma once

#include "tessel/script/script_backend.hpp"

#include <memory>

namespace tessel {

// Embedded Lua 5.4 scripting backend driven automatically by TypeRegistry v2.
// Keeps Lua headers completely private inside src/script/lua_backend.cpp.
class LuaBackend : public IScriptBackend {
public:
    LuaBackend();
    ~LuaBackend() override;

    LuaBackend(const LuaBackend&) = delete;
    LuaBackend& operator=(const LuaBackend&) = delete;

    ScriptLanguage language() const override { return ScriptLanguage::Lua; }
    bool init(const ScriptHostContext& ctx) override;
    void shutdown() override;

    ScriptInstanceHandle create_from_file(const std::string& path, u32 entity_id) override;
    ScriptInstanceHandle create_from_string(const std::string& source,
                                            const std::string& debug_name,
                                            u32 entity_id) override;
    void destroy_instance(ScriptInstanceHandle handle) override;
    bool reload_instance(ScriptInstanceHandle handle, const std::string& new_source) override;

    bool call_init(ScriptInstanceHandle handle) override;
    bool call_update(ScriptInstanceHandle handle, f32 dt) override;
    bool call_draw(ScriptInstanceHandle handle, f32 dt) override;
    bool call_shutdown(ScriptInstanceHandle handle) override;

    bool eval(const std::string& code, std::string* output = nullptr) override;

    const std::optional<ScriptError>& last_error() const override;
    void clear_error() override;

    // Abort runaway Lua scripts after N VM instructions (0 = unlimited).
    void set_instruction_limit(u32 max_instructions);
    u32 instruction_limit() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace tessel

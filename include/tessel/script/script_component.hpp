#pragma once

#include "tessel/core/ecs.hpp"
#include "tessel/script/script_backend.hpp"

#include <string>

namespace tessel {

class ScriptManager;

class ScriptComponent : public Component {
public:
    explicit ScriptComponent(ScriptManager* manager = nullptr) : manager_(manager) {}

    std::string type_name() const override { return "ScriptComponent"; }
    void on_init() override;
    void on_update(f32 dt) override;
    void on_draw(f32 dt) override;
    void on_shutdown() override;

    bool reload();
    bool is_loaded() const { return handle_.valid(); }
    ScriptInstanceHandle handle() const { return handle_; }

    std::string script_path;
    std::string inline_source;
    ScriptLanguage language = ScriptLanguage::Lua;
    bool auto_reload = true;
    std::string last_error_msg;

private:
    ScriptManager* manager_ = nullptr;
    ScriptInstanceHandle handle_{};
};

void register_script_components();

} // namespace tessel

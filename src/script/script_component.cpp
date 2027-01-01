#include "tessel/script/script_component.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/script/script_manager.hpp"

namespace tessel {

void ScriptComponent::on_init() {
    if (!manager_ || !owner()) return;

    if (handle_.valid()) {
        manager_->call_shutdown(handle_);
        manager_->destroy_instance(handle_);
        handle_ = {};
    }

    last_error_msg.clear();

    if (!script_path.empty()) {
        language = ScriptManager::detect_language(script_path);
        handle_ = manager_->create_from_file(script_path, owner()->id(), language);
    } else if (!inline_source.empty()) {
        handle_ = manager_->create_from_string(
            inline_source,
            owner()->name() + ".inline",
            owner()->id(),
            language);
    } else {
        return;
    }

    if (!handle_.valid()) {
        if (auto err = manager_->last_error(language)) {
            last_error_msg = err->message;
        }
        return;
    }

    if (!manager_->call_init(handle_)) {
        if (auto err = manager_->last_error(language)) {
            last_error_msg = err->message;
        }
    }
}

void ScriptComponent::on_update(f32 dt) {
    if (!manager_ || !handle_.valid()) return;
    if (!manager_->call_update(handle_, dt)) {
        if (auto err = manager_->last_error(handle_.language)) {
            last_error_msg = err->message;
        }
    }
}

void ScriptComponent::on_draw(f32 dt) {
    if (!manager_ || !handle_.valid()) return;
    if (!manager_->call_draw(handle_, dt)) {
        if (auto err = manager_->last_error(handle_.language)) {
            last_error_msg = err->message;
        }
    }
}

void ScriptComponent::on_shutdown() {
    if (!manager_ || !handle_.valid()) return;
    manager_->call_shutdown(handle_);
    manager_->destroy_instance(handle_);
    handle_ = {};
}

bool ScriptComponent::reload() {
    if (!manager_) return false;
    last_error_msg.clear();
    if (!handle_.valid()) {
        on_init();
        return handle_.valid();
    }
    const bool ok = !script_path.empty()
        ? manager_->reload_instance(handle_)
        : manager_->reload_instance_source(handle_, inline_source);
    if (!ok) {
        if (auto err = manager_->last_error(handle_.language)) {
            last_error_msg = err->message;
        }
    }
    return ok;
}

void register_script_components() {
    auto& reg = TypeRegistry::instance();

    reg.register_enum("ScriptLanguage", {
        {"Lua", static_cast<i32>(ScriptLanguage::Lua)},
        {"Python", static_cast<i32>(ScriptLanguage::Python)}
    });

    if (auto& t = reg.register_type<ScriptComponent>("ScriptComponent"); t.fields.empty()) {
        FieldAttributes path_attr;
        path_attr.hint = FieldHint::AssetPath;
        path_attr.tooltip = "Relative or absolute path to .lua or .py script";

        FieldAttributes err_attr;
        err_attr.read_only = true;
        err_attr.serializable = false;
        err_attr.tooltip = "Most recent runtime error for this script instance";

        t.fields.push_back(TypeRegistry::make_field("ScriptPath", &ScriptComponent::script_path, path_attr));
        t.fields.push_back(TypeRegistry::make_enum_field("Language", &ScriptComponent::language, "ScriptLanguage"));
        t.fields.push_back(TypeRegistry::make_field("AutoReload", &ScriptComponent::auto_reload));
        t.fields.push_back(TypeRegistry::make_field("LastError", &ScriptComponent::last_error_msg, err_attr));

        t.methods.push_back(TypeRegistry::make_method("reload", &ScriptComponent::reload));
        t.factory = TypeRegistry::make_component_factory<ScriptComponent>(
            [](Entity& e, const ComponentContext& ctx) -> Component* {
                return e.add_component<ScriptComponent>(ctx.get<ScriptManager>());
            });
    }
}

} // namespace tessel

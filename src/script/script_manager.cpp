#include "tessel/script/script_manager.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace tessel {

const char* script_language_name(ScriptLanguage lang) {
    switch (lang) {
        case ScriptLanguage::Lua:    return "Lua";
        case ScriptLanguage::Python: return "Python";
    }
    return "Unknown";
}

void ScriptManager::register_backend(std::unique_ptr<IScriptBackend> backend) {
    if (!backend) return;
    backends_[backend->language()] = std::move(backend);
}

IScriptBackend* ScriptManager::get_backend(ScriptLanguage lang) const {
    auto it = backends_.find(lang);
    return (it == backends_.end()) ? nullptr : it->second.get();
}

bool ScriptManager::has_backend(ScriptLanguage lang) const {
    return backends_.find(lang) != backends_.end();
}

bool ScriptManager::init_all(const ScriptHostContext& ctx) {
    host_ctx_ = ctx;
    host_ctx_.scripts = this;
    bool all_ok = true;
    for (auto& [_, backend] : backends_) {
        if (!backend->init(host_ctx_)) {
            all_ok = false;
        }
    }
    return all_ok;
}

void ScriptManager::shutdown_all() {
    watched_files_.clear();
    instance_paths_.clear();
    for (auto& [_, backend] : backends_) {
        backend->shutdown();
    }
}

std::string ScriptManager::resolve_script_path(const std::string& path) const {
    namespace fs = std::filesystem;
    if (path.empty()) return "";
    const fs::path p(path);
    if (p.is_absolute() && fs::exists(p)) {
        return p.string();
    }
    if (fs::exists(p)) {
        return fs::absolute(p).string();
    }
    if (!scripts_dir_.empty()) {
        const fs::path joined = fs::path(scripts_dir_) / p;
        if (fs::exists(joined)) {
            return joined.string();
        }
    }
    return path;
}

bool ScriptManager::read_text_file(const std::string& path, std::string& out) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    out = oss.str();
    return true;
}

ScriptLanguage ScriptManager::detect_language(const std::string& path) {
    const std::string lower = to_lower(path);
    if (lower.size() >= 3 && lower.compare(lower.size() - 3, 3, ".py") == 0) {
        return ScriptLanguage::Python;
    }
    return ScriptLanguage::Lua;
}

std::string ScriptManager::default_scripts_dir() {
#ifdef TESSEL_DEFAULT_SCRIPTS_DIR
    return TESSEL_DEFAULT_SCRIPTS_DIR;
#else
    return "scripts";
#endif
}

ScriptInstanceHandle ScriptManager::create_from_file(const std::string& path,
                                                     u32 entity_id,
                                                     ScriptLanguage lang) {
    IScriptBackend* backend = get_backend(lang);
    if (!backend) {
        log_msg(LogLevel::Warn, std::string("No script backend registered for ") + script_language_name(lang));
        return {};
    }

    const std::string resolved = resolve_script_path(path);
    ScriptInstanceHandle handle = backend->create_from_file(resolved, entity_id);
    if (handle.valid()) {
        instance_paths_[handle] = resolved;
        auto& wf = watched_files_[resolved];
        std::error_code ec;
        wf.last_write = std::filesystem::last_write_time(resolved, ec);
        wf.instances.push_back(handle);
    }
    return handle;
}

ScriptInstanceHandle ScriptManager::create_from_string(const std::string& source,
                                                       const std::string& debug_name,
                                                       u32 entity_id,
                                                       ScriptLanguage lang) {
    IScriptBackend* backend = get_backend(lang);
    if (!backend) {
        log_msg(LogLevel::Warn, std::string("No script backend registered for ") + script_language_name(lang));
        return {};
    }
    return backend->create_from_string(source, debug_name, entity_id);
}

void ScriptManager::destroy_instance(ScriptInstanceHandle handle) {
    if (!handle.valid()) return;

    auto pit = instance_paths_.find(handle);
    if (pit != instance_paths_.end()) {
        auto wit = watched_files_.find(pit->second);
        if (wit != watched_files_.end()) {
            auto& vec = wit->second.instances;
            vec.erase(std::remove(vec.begin(), vec.end(), handle), vec.end());
            if (vec.empty()) {
                watched_files_.erase(wit);
            }
        }
        instance_paths_.erase(pit);
    }

    if (IScriptBackend* backend = get_backend(handle.language)) {
        backend->destroy_instance(handle);
    }
}

bool ScriptManager::reload_instance(ScriptInstanceHandle handle) {
    if (!handle.valid()) return false;
    auto pit = instance_paths_.find(handle);
    if (pit == instance_paths_.end()) return false;

    std::string source;
    if (!read_text_file(pit->second, source)) {
        log_msg(LogLevel::Warn, "Failed to read script for reload: " + pit->second);
        return false;
    }
    return reload_instance_source(handle, source);
}

bool ScriptManager::reload_instance_source(ScriptInstanceHandle handle, const std::string& new_source) {
    if (!handle.valid()) return false;
    IScriptBackend* backend = get_backend(handle.language);
    if (!backend) return false;
    return backend->reload_instance(handle, new_source);
}

bool ScriptManager::call_init(ScriptInstanceHandle handle) {
    IScriptBackend* backend = get_backend(handle.language);
    return backend ? backend->call_init(handle) : false;
}

bool ScriptManager::call_update(ScriptInstanceHandle handle, f32 dt) {
    IScriptBackend* backend = get_backend(handle.language);
    return backend ? backend->call_update(handle, dt) : false;
}

bool ScriptManager::call_draw(ScriptInstanceHandle handle, f32 dt) {
    IScriptBackend* backend = get_backend(handle.language);
    return backend ? backend->call_draw(handle, dt) : false;
}

bool ScriptManager::call_shutdown(ScriptInstanceHandle handle) {
    IScriptBackend* backend = get_backend(handle.language);
    return backend ? backend->call_shutdown(handle) : false;
}

bool ScriptManager::eval(ScriptLanguage lang, const std::string& code, std::string* output) {
    IScriptBackend* backend = get_backend(lang);
    if (!backend) {
        if (output) {
            *output = std::string("Backend not available: ") + script_language_name(lang);
        }
        return false;
    }
    return backend->eval(code, output);
}

u32 ScriptManager::reload_all_files() {
    struct ReloadBatch {
        std::string source;
        std::vector<ScriptInstanceHandle> instances;
    };
    std::vector<ReloadBatch> batches;
    batches.reserve(watched_files_.size());
    for (auto& [path, wf] : watched_files_) {
        std::string source;
        if (!read_text_file(path, source)) {
            continue;
        }
        std::error_code ec;
        wf.last_write = std::filesystem::last_write_time(path, ec);
        batches.push_back(ReloadBatch{std::move(source), wf.instances});
    }

    u32 reloaded = 0;
    for (const auto& batch : batches) {
        for (const ScriptInstanceHandle& h : batch.instances) {
            if (reload_instance_source(h, batch.source)) {
                ++reloaded;
            }
        }
    }
    if (reloaded > 0) {
        log_msg(LogLevel::Info, "Reloaded " + std::to_string(reloaded) + " script instance(s)");
    }
    return reloaded;
}

u32 ScriptManager::poll_hot_reload() {
    struct ReloadBatch {
        std::string source;
        std::vector<ScriptInstanceHandle> instances;
    };
    std::vector<ReloadBatch> batches;
    for (auto& [path, wf] : watched_files_) {
        std::error_code ec;
        const auto now_time = std::filesystem::last_write_time(path, ec);
        if (ec || now_time == wf.last_write) {
            continue;
        }
        std::string source;
        if (!read_text_file(path, source)) {
            continue;
        }
        wf.last_write = now_time;
        batches.push_back(ReloadBatch{std::move(source), wf.instances});
    }

    u32 reloaded = 0;
    for (const auto& batch : batches) {
        for (const ScriptInstanceHandle& h : batch.instances) {
            if (reload_instance_source(h, batch.source)) {
                ++reloaded;
            }
        }
    }
    return reloaded;
}

std::optional<ScriptError> ScriptManager::last_error(ScriptLanguage lang) const {
    if (IScriptBackend* backend = get_backend(lang)) {
        return backend->last_error();
    }
    return std::nullopt;
}

} // namespace tessel

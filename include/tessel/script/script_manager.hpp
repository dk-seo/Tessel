#pragma once

#include "tessel/script/script_backend.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace tessel {

class ScriptManager {
public:
    void register_backend(std::unique_ptr<IScriptBackend> backend);
    IScriptBackend* get_backend(ScriptLanguage lang) const;
    bool has_backend(ScriptLanguage lang) const;

    bool init_all(const ScriptHostContext& ctx);
    void shutdown_all();

    ScriptInstanceHandle create_from_file(const std::string& path,
                                          u32 entity_id,
                                          ScriptLanguage lang);
    ScriptInstanceHandle create_from_string(const std::string& source,
                                            const std::string& debug_name,
                                            u32 entity_id,
                                            ScriptLanguage lang);
    void destroy_instance(ScriptInstanceHandle handle);
    bool reload_instance(ScriptInstanceHandle handle);
    bool reload_instance_source(ScriptInstanceHandle handle, const std::string& new_source);

    bool call_init(ScriptInstanceHandle handle);
    bool call_update(ScriptInstanceHandle handle, f32 dt);
    bool call_draw(ScriptInstanceHandle handle, f32 dt);
    bool call_shutdown(ScriptInstanceHandle handle);

    bool eval(ScriptLanguage lang, const std::string& code, std::string* output = nullptr);
    u32 reload_all_files();
    u32 poll_hot_reload();

    std::optional<ScriptError> last_error(ScriptLanguage lang) const;
    std::string resolve_script_path(const std::string& path) const;

    void set_scripts_dir(std::string dir) { scripts_dir_ = std::move(dir); }
    const std::string& scripts_dir() const { return scripts_dir_; }

    static ScriptLanguage detect_language(const std::string& path);
    static std::string default_scripts_dir();
    static bool read_text_file(const std::string& path, std::string& out);

private:
    struct WatchedFile {
        std::filesystem::file_time_type last_write{};
        std::vector<ScriptInstanceHandle> instances;
    };

    std::unordered_map<ScriptLanguage, std::unique_ptr<IScriptBackend>> backends_;
    std::unordered_map<std::string, WatchedFile> watched_files_;
    std::unordered_map<ScriptInstanceHandle, std::string, ScriptInstanceHandleHash> instance_paths_;
    ScriptHostContext host_ctx_{};
    std::string scripts_dir_ = default_scripts_dir();
};

} // namespace tessel

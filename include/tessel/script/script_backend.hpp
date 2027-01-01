#pragma once

#include "tessel/core/types.hpp"

#include <optional>
#include <string>
#include <unordered_map>

namespace tessel {

class AssetManager;
class ComponentContext;
class DeferredRenderer;
class EventBus;
class Input;
class ScriptManager;
class World;

enum class ScriptLanguage : i32 {
    Lua = 0,
    Python = 1
};

const char* script_language_name(ScriptLanguage lang);

struct ScriptError {
    std::string script_name;
    int line = 0;
    std::string message;
};

struct ScriptEvent {
    std::string name;
    f64 number_value = 0.0;
    std::string string_value;
};

// Simple shared key/value state store so scripted games can report HUD data
// and C++ hosts/tests can observe it without language-specific plumbing.
class ScriptStateStore {
public:
    void set_number(const std::string& key, f64 value) { numbers_[key] = value; }
    f64 get_number(const std::string& key, f64 fallback = 0.0) const {
        auto it = numbers_.find(key);
        return (it == numbers_.end()) ? fallback : it->second;
    }

    void set_string(const std::string& key, const std::string& value) { strings_[key] = value; }
    std::string get_string(const std::string& key, const std::string& fallback = "") const {
        auto it = strings_.find(key);
        return (it == strings_.end()) ? fallback : it->second;
    }

    bool has_number(const std::string& key) const { return numbers_.find(key) != numbers_.end(); }
    bool has_string(const std::string& key) const { return strings_.find(key) != strings_.end(); }

    void clear() {
        numbers_.clear();
        strings_.clear();
    }

private:
    std::unordered_map<std::string, f64> numbers_;
    std::unordered_map<std::string, std::string> strings_;
};

struct ScriptHostContext {
    World* world = nullptr;
    EventBus* events = nullptr;
    Input* input = nullptr;
    DeferredRenderer* renderer = nullptr;
    AssetManager* assets = nullptr;
    ComponentContext* comp_ctx = nullptr;
    ScriptStateStore* state = nullptr;
    ScriptManager* scripts = nullptr;
    bool* ui_captures_keyboard = nullptr;
    bool* ui_captures_mouse = nullptr;
};

struct ScriptInstanceHandle {
    u64 id = 0;
    ScriptLanguage language = ScriptLanguage::Lua;

    bool valid() const { return id != 0; }
    bool operator==(const ScriptInstanceHandle& other) const = default;
};

struct ScriptInstanceHandleHash {
    std::size_t operator()(const ScriptInstanceHandle& h) const noexcept {
        const std::size_t h1 = std::hash<u64>{}(h.id);
        const std::size_t h2 = std::hash<i32>{}(static_cast<i32>(h.language));
        return h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6) + (h1 >> 2));
    }
};

class IScriptBackend {
public:
    virtual ~IScriptBackend() = default;

    virtual ScriptLanguage language() const = 0;
    virtual bool init(const ScriptHostContext& ctx) = 0;
    virtual void shutdown() = 0;

    virtual ScriptInstanceHandle create_from_file(const std::string& path, u32 entity_id) = 0;
    virtual ScriptInstanceHandle create_from_string(const std::string& source,
                                                    const std::string& debug_name,
                                                    u32 entity_id) = 0;
    virtual void destroy_instance(ScriptInstanceHandle handle) = 0;
    virtual bool reload_instance(ScriptInstanceHandle handle, const std::string& new_source) = 0;

    virtual bool call_init(ScriptInstanceHandle handle) = 0;
    virtual bool call_update(ScriptInstanceHandle handle, f32 dt) = 0;
    virtual bool call_draw(ScriptInstanceHandle handle, f32 dt) = 0;
    virtual bool call_shutdown(ScriptInstanceHandle handle) = 0;

    virtual bool eval(const std::string& code, std::string* output = nullptr) = 0;

    virtual const std::optional<ScriptError>& last_error() const = 0;
    virtual void clear_error() = 0;
};

} // namespace tessel

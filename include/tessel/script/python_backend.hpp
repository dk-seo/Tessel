#pragma once

#include "tessel/script/script_backend.hpp"

#include <memory>

namespace tessel {

// Embedded Python 3 scripting backend (pybind11) driven automatically by TypeRegistry v2.
// Keeps Python / pybind11 headers completely private inside src/script/python_backend.cpp.
class PythonBackend : public IScriptBackend {
public:
    PythonBackend();
    ~PythonBackend() override;

    PythonBackend(const PythonBackend&) = delete;
    PythonBackend& operator=(const PythonBackend&) = delete;

    ScriptLanguage language() const override { return ScriptLanguage::Python; }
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

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace tessel

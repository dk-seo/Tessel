#include "tessel/core/reflection.hpp"

namespace tessel {

TypeRegistry& TypeRegistry::instance() {
    static TypeRegistry reg;
    return reg;
}

TypeInfo& TypeRegistry::register_type(const std::string& name) {
    auto [it, inserted] = types_.try_emplace(name, TypeInfo{name, {}});
    return it->second;
}

const TypeInfo* TypeRegistry::find_type(const std::string& name) const {
    auto it = types_.find(name);
    return (it == types_.end()) ? nullptr : &it->second;
}

TypeInfo* TypeRegistry::find_type(const std::string& name) {
    auto it = types_.find(name);
    return (it == types_.end()) ? nullptr : &it->second;
}

} // namespace tessel

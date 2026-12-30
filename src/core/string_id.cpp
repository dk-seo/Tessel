#include "tessel/core/string_id.hpp"

namespace tessel {

StringInterner& StringInterner::instance() {
    static StringInterner interner;
    return interner;
}

StringId StringInterner::intern(std::string_view sv) {
    const StringId id(sv);
    if (id.empty()) {
        return id;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = table_.find(id.value());
    if (it == table_.end()) {
        table_.emplace(id.value(), std::string(sv));
    }
    return id;
}

std::string StringInterner::resolve(StringId id) const {
    if (id.empty()) {
        return {};
    }
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = table_.find(id.value());
    return (it != table_.end()) ? it->second : std::string{};
}

bool StringInterner::contains(StringId id) const {
    if (id.empty()) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    return table_.find(id.value()) != table_.end();
}

std::size_t StringInterner::count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return table_.size();
}

} // namespace tessel

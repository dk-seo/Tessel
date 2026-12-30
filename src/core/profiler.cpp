#include "tessel/core/profiler.hpp"

#include <algorithm>

namespace tessel {

Profiler& Profiler::instance() {
    static Profiler p;
    return p;
}

void Profiler::record(const std::string& name, f64 ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& entry = entries_[name];
    entry.name = name;
    entry.last_ms = ms;
    entry.max_ms = std::max(entry.max_ms, ms);
    if (entry.samples == 0) {
        entry.avg_ms = ms;
    } else {
        entry.avg_ms = entry.avg_ms * 0.9 + ms * 0.1;
    }
    ++entry.samples;
}

void Profiler::begin_frame() {
    // Keep rolling averages; nothing to clear unless reset() is called
}

std::optional<ProfileEntry> Profiler::find(const std::string& name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(name);
    if (it == entries_.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::vector<ProfileEntry> Profiler::entries() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<ProfileEntry> out;
    out.reserve(entries_.size());
    for (const auto& [_, entry] : entries_) {
        out.push_back(entry);
    }
    std::sort(out.begin(), out.end(),
              [](const ProfileEntry& a, const ProfileEntry& b) { return a.name < b.name; });
    return out;
}

void Profiler::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.clear();
}

ProfileScope::ProfileScope(std::string name)
    : name_(std::move(name))
    , start_(std::chrono::steady_clock::now()) {}

ProfileScope::~ProfileScope() {
    const auto end = std::chrono::steady_clock::now();
    const f64 ms = std::chrono::duration<f64, std::milli>(end - start_).count();
    Profiler::instance().record(name_, ms);
}

} // namespace tessel

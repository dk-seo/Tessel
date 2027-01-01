#pragma once

#include "tessel/core/types.hpp"

#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace tessel {

struct ProfileEntry {
    std::string name;
    f64 last_ms = 0.0;
    f64 avg_ms = 0.0;
    f64 max_ms = 0.0;
    u64 samples = 0;
};

class Profiler {
public:
    static Profiler& instance();

    void record(const std::string& name, f64 ms);
    void begin_frame();
    std::optional<ProfileEntry> find(const std::string& name) const;
    std::vector<ProfileEntry> entries() const;
    void reset();

private:
    mutable std::mutex mutex_;
    std::unordered_map<std::string, ProfileEntry> entries_;
};

class ProfileScope {
public:
    explicit ProfileScope(std::string name);
    ~ProfileScope();

    ProfileScope(const ProfileScope&) = delete;
    ProfileScope& operator=(const ProfileScope&) = delete;

private:
    std::string name_;
    std::chrono::steady_clock::time_point start_;
};

} // namespace tessel

#define TESSEL_CONCAT_INNER(a, b) a##b
#define TESSEL_CONCAT(a, b) TESSEL_CONCAT_INNER(a, b)
#define TESSEL_PROFILE_SCOPE(name) ::tessel::ProfileScope TESSEL_CONCAT(_tessel_prof_, __LINE__)(name)

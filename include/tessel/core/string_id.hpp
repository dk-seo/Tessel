#pragma once

#include "tessel/core/types.hpp"

#include <compare>
#include <cstddef>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace tessel {

// 64-bit FNV-1a hash — constexpr so string keys hash at compile time.
constexpr u64 fnv1a_64(std::string_view sv) noexcept {
    u64 hash = 14695981039346656037ULL;
    for (char ch : sv) {
        hash ^= static_cast<u8>(ch);
        hash *= 1099511628211ULL;
    }
    return hash;
}

class StringId {
public:
    constexpr StringId() noexcept = default;
    constexpr explicit StringId(u64 raw) noexcept : hash_(raw) {}
    constexpr StringId(std::string_view sv) noexcept
        : hash_(sv.empty() ? 0 : fnv1a_64(sv)) {}

    constexpr u64 value() const noexcept { return hash_; }
    constexpr bool empty() const noexcept { return hash_ == 0; }

    constexpr bool operator==(const StringId& other) const noexcept = default;
    constexpr auto operator<=>(const StringId& other) const noexcept = default;

private:
    u64 hash_ = 0;
};

namespace literals {
constexpr StringId operator""_sid(const char* str, std::size_t len) noexcept {
    return StringId(std::string_view(str, len));
}
} // namespace literals

// Thread-safe debug/tooling table mapping StringId hashes back to strings.
class StringInterner {
public:
    static StringInterner& instance();

    StringId intern(std::string_view sv);
    std::string resolve(StringId id) const;
    bool contains(StringId id) const;
    std::size_t count() const;

private:
    mutable std::mutex mutex_;
    std::unordered_map<u64, std::string> table_;
};

inline StringId intern_string(std::string_view sv) {
    return StringInterner::instance().intern(sv);
}

} // namespace tessel

namespace std {
template <>
struct hash<tessel::StringId> {
    std::size_t operator()(const tessel::StringId& id) const noexcept {
        return std::hash<tessel::u64>{}(id.value());
    }
};
} // namespace std

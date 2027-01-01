#pragma once

#include "tessel/core/types.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace tessel::test {

struct TestAbortException {};

struct TestCase {
    std::string suite;
    std::string name;
    void (*fn)();
};

class TestRegistry {
public:
    static TestRegistry& instance() {
        static TestRegistry reg;
        return reg;
    }

    bool add(const char* suite, const char* name, void (*fn)()) {
        cases_.push_back(TestCase{suite, name, fn});
        return true;
    }

    const std::vector<TestCase>& cases() const { return cases_; }

private:
    std::vector<TestCase> cases_;
};

struct TestRunState {
    int current_failures = 0;
    int total_failures = 0;

    static TestRunState& instance() {
        static TestRunState state;
        return state;
    }

    void record_failure(const char* file, int line, const std::string& message) {
        std::cerr << "[FAIL] " << file << ":" << line << ": " << message << '\n';
        ++current_failures;
        ++total_failures;
    }
};

namespace detail {

template <typename T, typename = void>
struct is_ostreamable : std::false_type {};

template <typename T>
struct is_ostreamable<T, std::void_t<decltype(std::declval<std::ostream&>() << std::declval<const T&>())>>
    : std::true_type {};

template <typename T>
inline std::string format_value(const T& value) {
    using Decayed = std::decay_t<T>;
    if constexpr (std::is_same_v<Decayed, bool>) {
        return value ? "true" : "false";
    } else if constexpr (std::is_same_v<Decayed, std::nullptr_t>) {
        return "nullptr";
    } else if constexpr (std::is_same_v<Decayed, std::string>) {
        return "\"" + value + "\"";
    } else if constexpr (std::is_same_v<Decayed, std::string_view>) {
        return "\"" + std::string(value) + "\"";
    } else if constexpr (std::is_same_v<Decayed, const char*> || std::is_same_v<Decayed, char*>) {
        return value ? ("\"" + std::string(value) + "\"") : "nullptr";
    } else if constexpr (std::is_same_v<Decayed, tessel::Vec2>) {
        std::ostringstream oss;
        oss << "Vec2(" << value.x << ", " << value.y << ")";
        return oss.str();
    } else if constexpr (std::is_same_v<Decayed, tessel::Vec3>) {
        std::ostringstream oss;
        oss << "Vec3(" << value.x << ", " << value.y << ", " << value.z << ")";
        return oss.str();
    } else if constexpr (std::is_same_v<Decayed, tessel::Vec4>) {
        std::ostringstream oss;
        oss << "Vec4(" << value.x << ", " << value.y << ", " << value.z << ", " << value.w << ")";
        return oss.str();
    } else if constexpr (std::is_same_v<Decayed, tessel::Quat>) {
        std::ostringstream oss;
        oss << "Quat(" << value.w << ", " << value.x << ", " << value.y << ", " << value.z << ")";
        return oss.str();
    } else if constexpr (std::is_enum_v<Decayed>) {
        return std::to_string(static_cast<long long>(value));
    } else if constexpr (is_ostreamable<Decayed>::value) {
        std::ostringstream oss;
        oss << value;
        return oss.str();
    } else {
        return "<value>";
    }
}

template <typename A, typename B>
inline void check_eq(const char* file, int line, const char* expr_a, const char* expr_b,
                     const A& a, const B& b, bool fatal) {
    if (!(a == b)) {
        std::ostringstream oss;
        oss << expr_a << " == " << expr_b
            << " (actual: " << format_value(a)
            << ", expected: " << format_value(b) << ")";
        TestRunState::instance().record_failure(file, line, oss.str());
        if (fatal) throw TestAbortException{};
    }
}

template <typename A, typename B>
inline void check_ne(const char* file, int line, const char* expr_a, const char* expr_b,
                     const A& a, const B& b, bool fatal) {
    if (a == b) {
        std::ostringstream oss;
        oss << expr_a << " != " << expr_b
            << " (both were: " << format_value(a) << ")";
        TestRunState::instance().record_failure(file, line, oss.str());
        if (fatal) throw TestAbortException{};
    }
}

inline void check_near(const char* file, int line, const char* expr_a, const char* expr_b,
                       double a, double b, double eps, bool fatal) {
    if (!std::isfinite(a) || !std::isfinite(b) || std::abs(a - b) > eps) {
        std::ostringstream oss;
        oss << expr_a << " ~= " << expr_b
            << " (actual: " << a << ", expected: " << b << ", eps: " << eps << ")";
        TestRunState::instance().record_failure(file, line, oss.str());
        if (fatal) throw TestAbortException{};
    }
}

inline void check_contains(const char* file, int line, const char* expr_h, const char* expr_n,
                           std::string_view haystack, std::string_view needle, bool fatal) {
    if (haystack.find(needle) == std::string_view::npos) {
        std::ostringstream oss;
        oss << expr_h << " contains " << expr_n
            << " (haystack: \"" << haystack << "\", needle: \"" << needle << "\")";
        TestRunState::instance().record_failure(file, line, oss.str());
        if (fatal) throw TestAbortException{};
    }
}

} // namespace detail

// RAII temporary file guard that deletes the file even if REQUIRE_* aborts.
class TempFileGuard {
public:
    explicit TempFileGuard(const std::string& filename)
        : path_((std::filesystem::temp_directory_path() / filename).string()) {
        std::remove(path_.c_str());
    }

    TempFileGuard(const std::string& filename, std::string_view initial_contents)
        : TempFileGuard(filename) {
        write(initial_contents);
    }

    ~TempFileGuard() {
        std::remove(path_.c_str());
    }

    TempFileGuard(const TempFileGuard&) = delete;
    TempFileGuard& operator=(const TempFileGuard&) = delete;

    const std::string& path() const { return path_; }

    void write(std::string_view contents) const {
        std::ofstream ofs(path_, std::ios::binary | std::ios::trunc);
        ofs.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    }

    void remove() const {
        std::remove(path_.c_str());
    }

private:
    std::string path_;
};

inline bool is_finite_mat4(const tessel::Mat4& m) {
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            if (!std::isfinite(m[c][r])) return false;
        }
    }
    return true;
}

inline bool is_finite_vec3(const tessel::Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

} // namespace tessel::test

#define TESSEL_TEST(SuiteStr, CaseIdent) \
    static void tessel_test_fn_##CaseIdent(); \
    [[maybe_unused]] static const bool tessel_test_reg_##CaseIdent = \
        ::tessel::test::TestRegistry::instance().add(SuiteStr, #CaseIdent, &tessel_test_fn_##CaseIdent); \
    static void tessel_test_fn_##CaseIdent()

#define EXPECT_TRUE(cond) \
    do { \
        if (!static_cast<bool>(cond)) { \
            ::tessel::test::TestRunState::instance().record_failure(__FILE__, __LINE__, #cond); \
        } \
    } while (0)

#define EXPECT_FALSE(cond) \
    do { \
        if (static_cast<bool>(cond)) { \
            ::tessel::test::TestRunState::instance().record_failure(__FILE__, __LINE__, "!(" #cond ")"); \
        } \
    } while (0)

#define EXPECT_EQ(actual, expected) \
    ::tessel::test::detail::check_eq(__FILE__, __LINE__, #actual, #expected, (actual), (expected), false)

#define EXPECT_NE(actual, unexpected) \
    ::tessel::test::detail::check_ne(__FILE__, __LINE__, #actual, #unexpected, (actual), (unexpected), false)

#define EXPECT_NEAR(actual, expected, eps) \
    ::tessel::test::detail::check_near(__FILE__, __LINE__, #actual, #expected, \
                                       static_cast<double>(actual), static_cast<double>(expected), \
                                       static_cast<double>(eps), false)

#define EXPECT_CONTAINS(haystack, needle) \
    ::tessel::test::detail::check_contains(__FILE__, __LINE__, #haystack, #needle, (haystack), (needle), false)

#define REQUIRE_TRUE(cond) \
    do { \
        if (!static_cast<bool>(cond)) { \
            ::tessel::test::TestRunState::instance().record_failure(__FILE__, __LINE__, #cond); \
            throw ::tessel::test::TestAbortException{}; \
        } \
    } while (0)

#define REQUIRE_NOT_NULL(ptr) \
    do { \
        if ((ptr) == nullptr) { \
            ::tessel::test::TestRunState::instance().record_failure(__FILE__, __LINE__, #ptr " != nullptr"); \
            throw ::tessel::test::TestAbortException{}; \
        } \
    } while (0)

#define REQUIRE_EQ(actual, expected) \
    ::tessel::test::detail::check_eq(__FILE__, __LINE__, #actual, #expected, (actual), (expected), true)

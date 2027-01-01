#include "test_harness.hpp"

#include <cstring>
#include <exception>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    std::string suite_filter;
    std::string text_filter;
    bool list_only = false;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--suite") == 0 && i + 1 < argc) {
            suite_filter = argv[++i];
        } else if (std::strcmp(argv[i], "--filter") == 0 && i + 1 < argc) {
            text_filter = argv[++i];
        } else if (std::strcmp(argv[i], "--list") == 0) {
            list_only = true;
        } else if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            std::cout << "Usage: tessel_tests [--suite <exact>] [--filter <substring>] [--list]\n";
            return 0;
        }
    }

    const auto& cases = tessel::test::TestRegistry::instance().cases();
    if (list_only) {
        for (const auto& tc : cases) {
            std::cout << tc.suite << '.' << tc.name << '\n';
        }
        return 0;
    }

    auto& state = tessel::test::TestRunState::instance();
    int executed = 0;
    int passed = 0;

    for (const auto& tc : cases) {
        if (!suite_filter.empty() && tc.suite != suite_filter) {
            continue;
        }
        const std::string full_name = tc.suite + "." + tc.name;
        if (!text_filter.empty() && full_name.find(text_filter) == std::string::npos) {
            continue;
        }

        ++executed;
        state.current_failures = 0;
        try {
            tc.fn();
        } catch (const tessel::test::TestAbortException&) {
            // Fatal REQUIRE_* failure already recorded.
        } catch (const std::exception& ex) {
            state.record_failure(tc.suite.c_str(), 0, std::string("Unexpected exception: ") + ex.what());
        } catch (...) {
            state.record_failure(tc.suite.c_str(), 0, "Unexpected non-std exception");
        }

        if (state.current_failures == 0) {
            ++passed;
            std::cout << "[PASS] " << full_name << '\n';
        } else {
            std::cout << "[FAIL] " << full_name << '\n';
        }
    }

    if (executed == 0) {
        std::cerr << "No tests matched selection";
        if (!suite_filter.empty()) std::cerr << " (suite=" << suite_filter << ")";
        if (!text_filter.empty()) std::cerr << " (filter=" << text_filter << ")";
        std::cerr << '\n';
        return 1;
    }

    if (state.total_failures == 0) {
        std::cout << "Passed " << passed << "/" << executed << " test(s).\n";
        return 0;
    }
    std::cerr << state.total_failures << " assertion(s) failed across "
              << (executed - passed) << "/" << executed << " test(s).\n";
    return 1;
}

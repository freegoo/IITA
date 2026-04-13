#pragma once

#include <cmath>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace testfw {

using TestFn = std::function<void()>;

struct TestCase {
    std::string name;
    TestFn fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

struct Registrar {
    Registrar(const std::string& name, TestFn fn) {
        registry().push_back({name, std::move(fn)});
    }
};

inline void require(bool cond, const std::string& message) {
    if (!cond) {
        throw std::runtime_error(message);
    }
}

inline void require_close(double a, double b, double tol, const std::string& message) {
    if (std::abs(a - b) > tol) {
        throw std::runtime_error(message);
    }
}

}  // namespace testfw

#define TEST_CASE(name) \
    static void name(); \
    static testfw::Registrar name##_registrar(#name, name); \
    static void name()

#define REQUIRE(cond) testfw::require((cond), #cond)
#define REQUIRE_CLOSE(a, b, tol) testfw::require_close((a), (b), (tol), #a " ~= " #b)

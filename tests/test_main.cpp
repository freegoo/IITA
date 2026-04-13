#include <exception>
#include <iostream>

#include "test_framework.hpp"

int main() {
    int failed = 0;
    for (const auto& test : testfw::registry()) {
        try {
            test.fn();
            std::cout << "[PASS] " << test.name << "\n";
        } catch (const std::exception& ex) {
            ++failed;
            std::cerr << "[FAIL] " << test.name << ": " << ex.what() << "\n";
        }
    }
    return failed == 0 ? 0 : 1;
}

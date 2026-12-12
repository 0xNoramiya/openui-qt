// SPDX-License-Identifier: MIT
// Runs every unit test (ports of lang-core's vitest suites). `openui-unit-tests [filter]`.
#include <cstring>

#include "test.hpp"

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0, failed = 0;
    for (const auto& c : openui_test::registry()) {
        if (filter && !std::strstr(c.name, filter)) continue;
        ++run;
        openui_test::currentFailed() = false;
        try {
            c.fn();
        } catch (const std::exception& e) {
            openui_test::fail(c.file, 0, std::string("uncaught exception: ") + e.what());
        }
        if (openui_test::currentFailed()) {
            ++failed;
            std::cout << "FAIL " << c.name << "\n";
        }
    }
    std::cout << (run - failed) << "/" << run << " unit tests pass\n";
    return failed ? 1 : 0;
}

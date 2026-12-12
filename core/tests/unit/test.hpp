// SPDX-License-Identifier: MIT
// A minimal test framework (no dependencies): TEST(name) { CHECK(...); CHECK_EQ(a, b); }.
// Tests register themselves; main() runs them all (or those matching argv[1]) and exits non-zero
// on any failure.
#pragma once

#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace openui_test {

struct Case {
    const char* name;
    const char* file;
    std::function<void()> fn;
};
inline std::vector<Case>& registry() {
    static std::vector<Case> r;
    return r;
}
struct Registrar {
    Registrar(const char* name, const char* file, std::function<void()> fn) {
        registry().push_back({name, file, std::move(fn)});
    }
};
inline int& failures() {
    static int f = 0;
    return f;
}
inline bool& currentFailed() {
    static bool f = false;
    return f;
}
inline void fail(const char* file, int line, const std::string& what) {
    currentFailed() = true;
    ++failures();
    std::cout << "    " << file << ":" << line << ": " << what << "\n";
}
template <typename T>
std::string show(const T& v) {
    if constexpr (requires(std::ostream& o) { o << v; }) {
        std::ostringstream s;
        s << v;
        return s.str();
    } else {
        return "<value>";
    }
}

}  // namespace openui_test

#define OPENUI_CAT2(a, b) a##b
#define OPENUI_CAT(a, b) OPENUI_CAT2(a, b)
#define TEST(name)                                                                                                  \
    static void OPENUI_CAT(test_fn_, __LINE__)();                                                                   \
    static openui_test::Registrar OPENUI_CAT(test_reg_, __LINE__)(name, __FILE__, &OPENUI_CAT(test_fn_, __LINE__)); \
    static void OPENUI_CAT(test_fn_, __LINE__)()

#define CHECK(cond)                                                                              \
    do {                                                                                         \
        if (!(cond)) openui_test::fail(__FILE__, __LINE__, std::string("CHECK(") + #cond + ")"); \
    } while (0)

#define CHECK_EQ(a, b)                                                                                     \
    do {                                                                                                   \
        const auto& va_ = (a);                                                                             \
        const auto& vb_ = (b);                                                                             \
        if (!(va_ == vb_))                                                                                 \
            openui_test::fail(__FILE__, __LINE__,                                                          \
                              std::string("CHECK_EQ(") + #a + ", " + #b + ")\n      got:      " +          \
                                  openui_test::show(va_) + "\n      expected: " + openui_test::show(vb_)); \
    } while (0)

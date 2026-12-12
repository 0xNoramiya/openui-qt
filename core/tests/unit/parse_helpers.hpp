// SPDX-License-Identifier: MIT
// Shared helpers for the parser-side unit tests (ports of lang-core parser/__tests__).
#pragma once

#include <algorithm>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "openui/json.hpp"
#include "openui/parser.hpp"
#include "test.hpp"

namespace openui_test {

/// JSON text → Value; aborts on a syntax error in the test source.
inline openui::Value J(std::string_view text) {
    std::string err;
    auto v = openui::json::parse(text, &err);
    if (!v) {
        std::cerr << "bad JSON in test: " << err << "\n" << text << "\n";
        std::abort();
    }
    return *v;
}

inline std::string S(const openui::Value& v) {
    return openui::json::stringify(v);
}

inline std::vector<std::string> codesOf(const openui::ParseResult& r) {
    std::vector<std::string> out;
    for (const auto& e : r.meta.errors) out.push_back(e.code);
    return out;
}

inline bool has(const std::vector<std::string>& v, std::string_view s) {
    return std::find(v.begin(), v.end(), s) != v.end();
}

inline bool contains(std::string_view hay, std::string_view needle) {
    return hay.find(needle) != std::string_view::npos;
}

}  // namespace openui_test

/// `expect(value).toEqual(<json>)`: structural (key-order-insensitive) equality of the JSON form.
#define CHECK_JSON(value, expected)                                                                                   \
    do {                                                                                                              \
        const openui::Value cj_got_ = (value);                                                                        \
        const openui::Value cj_exp_ = openui_test::J(expected);                                                       \
        if (!cj_got_.deepEquals(cj_exp_))                                                                             \
            openui_test::fail(__FILE__, __LINE__,                                                                     \
                              std::string("CHECK_JSON(") + #value + ")\n      got:      " + openui_test::S(cj_got_) + \
                                  "\n      expected: " + openui_test::S(cj_exp_));                                    \
    } while (0)

/// `expect(s).toContain(sub)` on strings.
#define CHECK_CONTAINS(hay, needle)                                                                                  \
    do {                                                                                                             \
        const std::string cc_h_ = (hay);                                                                             \
        const std::string cc_n_ = (needle);                                                                          \
        if (!openui_test::contains(cc_h_, cc_n_))                                                                    \
            openui_test::fail(__FILE__, __LINE__,                                                                    \
                              std::string("CHECK_CONTAINS(") + #hay + ", " + #needle + ")\n      in:     " + cc_h_ + \
                                  "\n      wanted: " + cc_n_);                                                       \
    } while (0)

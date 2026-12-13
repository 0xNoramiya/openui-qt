// SPDX-License-Identifier: MIT
// Batch parse of arbitrary bytes: no crash, the result serializes, and its JSON round-trips.
#include <algorithm>

#include "common.hpp"

namespace {
// json::parse refuses input nested deeper than 512 levels (json.cpp), a guard for untrusted text.
// A parse result can print deeper than that: the expression parser takes 2000 levels (syntax.cpp)
// and each one is several JSON levels in the AST. Nothing reads a ParseResult back, so the round
// trip is checked up to the guard.
constexpr int kJsonParseDepth = 512;

// The deepest nesting of arrays and objects in `json`, outside strings.
int nestingDepth(std::string_view json) {
    int depth = 0, deepest = 0;
    bool inString = false, escaped = false;
    for (const char c : json) {
        if (inString) {
            if (escaped)
                escaped = false;
            else if (c == '\\')
                escaped = true;
            else if (c == '"')
                inString = false;
        } else if (c == '"') {
            inString = true;
        } else if (c == '[' || c == '{') {
            deepest = std::max(deepest, ++depth);
        } else if (c == ']' || c == '}') {
            --depth;
        }
    }
    return deepest;
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string text(reinterpret_cast<const char*>(data), size);
    openui::Parser parser(libraryShared(), "Stack");
    auto result = parser.parse(text);
    FUZZ_ASSERT(result != nullptr);

    // The memo is exact: with lang-core's alone the result is the same (materialize.hpp).
    const auto parse = [&] { return parser.parse(text); };
    auto [full, reference] = bothMemos(parse, parse);
    if (withinBudget(*reference))
        FUZZ_ASSERT(openui::json::samePrintedForm(openui::toValue(*full), openui::toValue(*reference)));

    const auto out = printed(openui::toValue(*result));
    if (!out) return 0;
    auto back = openui::json::parse(*out);
    if (!back) {
        // Only the depth guard may refuse it.
        FUZZ_ASSERT(nestingDepth(*out) > kJsonParseDepth);
        return 0;
    }
    FUZZ_ASSERT(openui::json::stringify(*back) == *out);
    return 0;
}

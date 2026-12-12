// SPDX-License-Identifier: MIT
// Batch parse of arbitrary bytes: no crash, the result serializes, and its JSON round-trips.
#include "common.hpp"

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
    FUZZ_ASSERT(back.has_value());
    FUZZ_ASSERT(openui::json::stringify(*back) == *out);
    return 0;
}

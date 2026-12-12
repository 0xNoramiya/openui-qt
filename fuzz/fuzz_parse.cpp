// SPDX-License-Identifier: MIT
// Batch parse of arbitrary bytes: no crash, the result serializes, and its JSON round-trips.
#include "common.hpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string text(reinterpret_cast<const char*>(data), size);
    openui::Parser parser(libraryShared(), "Stack");
    auto result = parser.parse(text);
    FUZZ_ASSERT(result != nullptr);
    const openui::Value v = openui::toValue(*result);
    if (!smallTree(v)) return 0;
    const std::string out = openui::json::stringify(v);
    auto back = openui::json::parse(out);
    FUZZ_ASSERT(back.has_value());
    FUZZ_ASSERT(openui::json::stringify(*back) == out);
    return 0;
}

// SPDX-License-Identifier: MIT
// The JSON reader and writer: whatever parses re-serializes to a fixed point.
#include "common.hpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string text(reinterpret_cast<const char*>(data), size);
    auto v = openui::json::parse(text);
    if (!v) return 0;
    const std::string once = openui::json::stringify(*v);
    auto again = openui::json::parse(once);
    FUZZ_ASSERT(again.has_value());
    FUZZ_ASSERT(openui::json::stringify(*again) == once);
    return 0;
}

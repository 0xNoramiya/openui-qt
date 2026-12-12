// SPDX-License-Identifier: MIT
// Edit mode: mergeStatements(existing, patch) on arbitrary pairs (split at the first 0x00), and a
// merged program parses.
#include "common.hpp"
#include "openui/edit.hpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string all(reinterpret_cast<const char*>(data), size);
    const auto cut = all.find('\0');
    const std::string existing = all.substr(0, cut);
    const std::string patch = cut == std::string::npos ? std::string() : all.substr(cut + 1);
    const std::string merged = openui::mergeStatements(existing, patch);
    openui::Parser parser(libraryShared(), "Stack");
    FUZZ_ASSERT(parser.parse(merged) != nullptr);
    (void)openui::completeStatements(patch);
    return 0;
}

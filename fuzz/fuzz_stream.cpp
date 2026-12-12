// SPDX-License-Identifier: MIT
// Streaming parse with fuzz-chosen chunk boundaries. When the batch parser sees the text as
// complete, the final streamed result equals it (meta.statementCount aside: docs/SPEC_NOTES.md D11).
#include "common.hpp"

namespace {
std::string withoutCount(openui::Value v) {
    openui::Object o = v.asObject();
    openui::Object meta = o.get("meta").asObject();
    meta.set("statementCount", 0);
    o.set("meta", openui::makeObject(std::move(meta)));
    return openui::json::stringify(openui::makeObject(std::move(o)));
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 2) return 0;
    // First byte: chunk-size seed; the rest: the program.
    const unsigned seed = data[0];
    const std::string text(reinterpret_cast<const char*>(data + 1), size - 1);
    openui::StreamParser stream(libraryShared(), "Stack");
    std::size_t i = 0, k = 0;
    while (i < text.size()) {
        const std::size_t n = 1 + (seed * 31 + k++ * 17) % 13;
        stream.push(std::string_view(text).substr(i, n));
        i += n;
    }
    auto streamed = stream.result(true);
    FUZZ_ASSERT(streamed != nullptr);
    openui::Parser batch(libraryShared(), "Stack");
    auto once = batch.parse(text);
    if (!once->meta.incomplete && !text.empty() && text.back() == '\n' && smallTree(openui::toValue(*once)))
        FUZZ_ASSERT(withoutCount(openui::toValue(*streamed)) == withoutCount(openui::toValue(*once)));
    return 0;
}

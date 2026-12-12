// SPDX-License-Identifier: MIT
// Streaming parse with fuzz-chosen chunk boundaries. When the batch parser sees the text as
// complete, the final streamed result equals it (meta.statementCount aside: docs/SPEC_NOTES.md D11),
// and every streamed prefix is the same with lang-core's memo alone (materialize.hpp, D17).
#include <vector>

#include "common.hpp"

namespace {
openui::Value withoutCount(const openui::Value& v) {
    openui::Object o = v.asObject();
    openui::Object meta = o.get("meta").asObject();
    meta.set("statementCount", 0);
    o.set("meta", openui::makeObject(std::move(meta)));
    return openui::makeObject(std::move(o));
}

// Every chunk of `text`, as the seed cuts it.
template <class Fn>
void chunks(unsigned seed, const std::string& text, const Fn& fn) {
    std::size_t i = 0, k = 0;
    while (i < text.size()) {
        const std::size_t n = 1 + (seed * 31 + k++ * 17) % 13;
        fn(std::string_view(text).substr(i, n));
        i += n;
    }
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 2) return 0;
    // First byte: chunk-size seed; the rest: the program.
    const unsigned seed = data[0];
    const std::string text(reinterpret_cast<const char*>(data + 1), size - 1);
    // Every push may materialize up to the budget (D17), so a long input costs budget x pushes;
    // a smaller one keeps each input fast under the sanitizers (fuzz_parse uses the default).
    std::optional<Budget> budget{std::in_place, 20000};
    openui::StreamParser stream(libraryShared(), "Stack");
    chunks(seed, text, [&](std::string_view c) { stream.push(c); });
    auto streamed = stream.result(true);
    FUZZ_ASSERT(streamed != nullptr);
    openui::Parser batch(libraryShared(), "Stack");
    auto once = batch.parse(text);
    if (!once->meta.incomplete && !text.empty() && text.back() == '\n')
        FUZZ_ASSERT(openui::json::samePrintedForm(withoutCount(openui::toValue(*streamed)),
                                                  withoutCount(openui::toValue(*once))));

    budget.reset();

    // Streamed prefixes come out the same with lang-core's memo alone (materialize.hpp): while
    // streaming, the newest statements refer to ones not here yet, which lang-core materializes
    // again at every use. At most 24 chunk boundaries, the last included, keep this affordable.
    std::vector<std::size_t> ends;
    std::size_t end = 0;
    chunks(seed, text, [&](std::string_view c) { ends.push_back(end += c.size()); });
    const std::size_t stride = (ends.size() + 23) / 24;
    openui::StreamParser full(libraryShared(), "Stack"), reference(libraryShared(), "Stack");
    for (std::size_t i = 0; i < ends.size(); ++i) {
        if (i % stride != 0 && i + 1 != ends.size()) continue;
        const std::string_view prefix = std::string_view(text).substr(0, ends[i]);
        auto [a, b] = bothMemos([&] { return full.set(prefix); }, [&] { return reference.set(prefix); });
        if (withinBudget(*b)) FUZZ_ASSERT(openui::json::samePrintedForm(openui::toValue(*a), openui::toValue(*b)));
    }
    return 0;
}

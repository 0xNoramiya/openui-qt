// SPDX-License-Identifier: MIT
#pragma once

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <string>

#include "materialize.hpp"
#include "openui/json.hpp"
#include "openui/parser.hpp"

/// The react-ui library's schema, compiled once.
inline const openui::CompiledSchema& librarySchema() {
    static const std::shared_ptr<const openui::CompiledSchema> s = [] {
        std::ifstream f(OPENUI_LIBRARY_JSON);
        const std::string text((std::istreambuf_iterator<char>(f)), {});
        auto lib = openui::json::parse(text);
        if (!lib) std::abort();
        return openui::compileSchema(lib->asObject().get("schema"));
    }();
    return *s;
}
inline std::shared_ptr<const openui::CompiledSchema> libraryShared() {
    static const std::shared_ptr<const openui::CompiledSchema> s(&librarySchema(),
                                                                 [](const openui::CompiledSchema*) {});
    return s;
}

/// `v` as JSON, or nullopt past `maxBytes`. A short program can stand for an exponentially long
/// text (a materialized expression shares subtrees, as lang-core's does): printing one is slow,
/// not a bug, so the checks that need the text skip it (docs/SPEC_NOTES.md D16).
inline std::optional<std::string> printed(const openui::Value& v, std::size_t maxBytes = std::size_t{1} << 20) {
    std::ostringstream out;
    openui::json::StringifyOptions o;
    o.maxBytes = maxBytes;
    if (!openui::json::write(out, v, o)) return std::nullopt;
    return std::move(out).str();
}

/// The comparisons against lang-core's own memo (materialize.hpp) run under this budget, which
/// keeps the reference affordable under the sanitizers.
inline constexpr std::size_t kReferenceBudget = 5000;

/// Parses on this thread run under `budget` (MatCtx::maxWork) while this lives.
struct Budget {
    explicit Budget(std::size_t budget) { openui::detail::tMaxWork = budget; }
    ~Budget() { openui::detail::tMaxWork = openui::detail::kMaxMaterializedNodes; }
    Budget(const Budget&) = delete;
    Budget& operator=(const Budget&) = delete;
};

/// Runs `withFull` with the full memo, then `withReference` with lang-core's alone, both under
/// kReferenceBudget, and returns both results.
template <class Full, class Reference>
auto bothMemos(const Full& withFull, const Reference& withReference) {
    struct Restore {
        ~Restore() {
            openui::detail::tReferenceMemo = false;
            openui::detail::tMaxWork = openui::detail::kMaxMaterializedNodes;
        }
    } restore;
    openui::detail::tMaxWork = kReferenceBudget;
    auto full = withFull();
    openui::detail::tReferenceMemo = true;
    auto reference = withReference();
    return std::make_pair(full, reference);
}

/// Whether `r` stayed within its budget: past it, what is left out depends on the memo (D17).
inline bool withinBudget(const openui::ParseResult& r) {
    for (const auto& e : r.meta.errors)
        if (e.code == "program-too-large") return false;
    return true;
}

#define FUZZ_ASSERT(cond)                                                                      \
    do {                                                                                       \
        if (!(cond)) {                                                                         \
            std::fprintf(stderr, "invariant failed: %s (%s:%d)\n", #cond, __FILE__, __LINE__); \
            std::abort();                                                                      \
        }                                                                                      \
    } while (0)

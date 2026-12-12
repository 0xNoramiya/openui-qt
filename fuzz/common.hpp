// SPDX-License-Identifier: MIT
#pragma once

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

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

/// True when `v` has at most `limit` nodes. Values share structure, so a short program can
/// describe an exponentially large tree; serializing one is slow but not a bug. Stops counting
/// at the limit.
inline bool smallTree(const openui::Value& v, std::size_t limit = 200000) {
    std::size_t n = 0;
    auto walk = [&](auto&& self, const openui::Value& x) -> bool {
        if (++n > limit) return false;
        if (x.isArray()) {
            for (const auto& c : x.asArray())
                if (!self(self, c)) return false;
        } else if (x.isObject()) {
            for (const auto& [k, c] : x.asObject().entries())
                if (!self(self, c)) return false;
        } else if (x.isElement()) {
            for (const auto& [k, c] : x.asElement().props.entries())
                if (!self(self, c)) return false;
        }
        return true;
    };
    return walk(walk, v);
}

#define FUZZ_ASSERT(cond)                                                                      \
    do {                                                                                       \
        if (!(cond)) {                                                                         \
            std::fprintf(stderr, "invariant failed: %s (%s:%d)\n", #cond, __FILE__, __LINE__); \
            std::abort();                                                                      \
        }                                                                                      \
    } while (0)

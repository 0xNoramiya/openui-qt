// SPDX-License-Identifier: MIT
// Helpers shared by the runtime-side unit tests (store, query manager, actions, functions,
// message, validation, response, runtime).
#pragma once

#include <stdexcept>
#include <string>
#include <string_view>

#include "openui/json.hpp"
#include "openui/value.hpp"

namespace openui_test {

/// `JSON.parse`, throwing on a syntax error (a broken test literal).
inline openui::Value J(std::string_view text) {
    std::string error;
    auto v = openui::json::parse(text, &error);
    if (!v) throw std::runtime_error("bad JSON in test: " + error + ": " + std::string(text));
    return *v;
}

/// The value as sorted-key JSON: what `toEqual` compares (undefined object members dropped).
inline std::string S(const openui::Value& v) {
    if (v.isUndefined()) return "undefined";
    openui::json::StringifyOptions o;
    o.sortKeys = true;
    return openui::json::stringify(v, o);
}

/// A JSON literal normalized like S().
inline std::string N(std::string_view json) {
    return S(J(json));
}

}  // namespace openui_test

// SPDX-License-Identifier: MIT
// JSON with JavaScript semantics: `JSON.parse` (objects in JS key order) and `JSON.stringify`.
#pragma once

#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include "openui/value.hpp"

namespace openui::json {

/// `JSON.parse`. Returns nullopt on a syntax error (where JavaScript throws).
std::optional<Value> parse(std::string_view text, std::string* error = nullptr);

struct StringifyOptions {
    /// 0 for compact output, else the indent width (`JSON.stringify(v, null, indent)`).
    int indent = 0;
    /// Sort object keys at every level (lang-core's `stableStringify`).
    bool sortKeys = false;
    /// How non-JSON kinds print. The default mirrors what JSON.stringify does with lang-core's
    /// objects: elements as their `{type:"element",...}` shape, AST nodes as their object shape,
    /// plans as `{steps:[...]}`, bindings as `{__reactive:"assign",...}`.
    bool internalShapes = true;
};

/// `JSON.stringify`. Undefined at top level gives "undefined" (callers check).
std::string stringify(const Value& value, const StringifyOptions& options = {});
/// The same, written to `out` in pieces: memory stays flat however large the output (a program
/// whose references fan out materializes to a tree exponentially larger than its text).
void write(std::ostream& out, const Value& value, const StringifyOptions& options = {});
/// JSON string literal for `s` (JSON.stringify of a string).
std::string quote(std::string_view s);

}  // namespace openui::json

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
    /// write() only: stop once the output passes this many bytes (0: no limit). A materialized
    /// expression shares subtrees, so its text can be exponentially longer than the program;
    /// lang-core's JSON.stringify throws a RangeError on those.
    std::size_t maxBytes = 0;
};

/// `JSON.stringify`. Undefined at top level gives "undefined" (callers check).
std::string stringify(const Value& value, const StringifyOptions& options = {});
/// The same, written to `out` in pieces: memory stays linear in the value however large the text
/// (a program whose references fan out materializes to a tree exponentially larger than itself).
/// False when the text passed `options.maxBytes`; what was written is then incomplete.
bool write(std::ostream& out, const Value& value, const StringifyOptions& options = {});
/// True when stringify(value, options) is at most `maxBytes` long, decided without keeping the
/// text and stopping at the limit.
bool printsWithin(const Value& value, std::size_t maxBytes, const StringifyOptions& options = {});
/// The limit this library puts on JSON it makes from values that can share parts (plans and
/// AST print exponentially long in the worst case): 16 MiB. Past it a query fails, an action is
/// not sent, and so on (docs/SPEC_NOTES.md D16).
inline constexpr std::size_t kMaxSharedText = std::size_t{16} << 20;
/// True when stringify(a) == stringify(b), decided without building either string: shared parts
/// are compared once, so this stays fast when the text would be exponentially long.
bool samePrintedForm(const Value& a, const Value& b);
/// JSON string literal for `s` (JSON.stringify of a string).
std::string quote(std::string_view s);

}  // namespace openui::json

// SPDX-License-Identifier: MIT
// ECMAScript semantics the language spec requires (language.md §3.1): ToNumber, Number::toString,
// IsLooselyEqual, ToBoolean, String(), plus the UTF-16 view JavaScript strings have.
#pragma once

#include <string>
#include <string_view>

#include "openui/value.hpp"

namespace openui::js {

/// `Number::toString(x)` (shortest round trip, "1e+21", "1e-7", "NaN", "Infinity").
std::string numberToString(double value);
/// `Number(text)`: StringToNumber, NaN when the text is not a numeric literal.
double stringToNumber(std::string_view text);
/// `parseFloat(text)`.
double parseFloat(std::string_view text);
/// lang-core's `toNumber`: numbers as is, strings via Number() with NaN → 0, true → 1, else 0.
double toNumber(const Value& value);
/// `ToNumber` for loose equality (NaN stays NaN; objects go through ToPrimitive).
double toNumberStrict(const Value& value);
/// ToBoolean.
bool truthy(const Value& value);
/// `String(value)` (arrays join with ",", plain objects "[object Object]").
std::string toString(const Value& value);
/// IsLooselyEqual (`==`).
bool looseEquals(const Value& a, const Value& b);
/// `typeof value` as lang-core's validators read it ("string", "number", "boolean", "object",
/// "undefined").
std::string_view typeOf(const Value& value);

/// JavaScript `.length` of a UTF-8 string (UTF-16 code units).
std::size_t utf16Length(std::string_view utf8);
/// `s[i]` / `s.charAt(i)` on the UTF-16 view, re-encoded as UTF-8; empty when out of range.
std::string utf16At(std::string_view utf8, std::size_t index);
/// True for a code point in ECMAScript WhiteSpace or LineTerminator.
bool isJsSpace(char32_t cp);
/// `String.prototype.trim` / `trimStart` / `trimEnd` with the ECMAScript whitespace set.
std::string_view trim(std::string_view s);
std::string_view trimStart(std::string_view s);
std::string_view trimEnd(std::string_view s);
/// `a.localeCompare(b)` with no locale (ICU root collation, approximated; see SPEC_NOTES §13).
int localeCompare(std::string_view a, std::string_view b);
/// `s.toUpperCase()` (ASCII and Latin-1/Greek/Cyrillic basics).
std::string toUpperCase(std::string_view s);

/// Decode one UTF-8 code point starting at `i`; advances `i`. Invalid bytes decode as U+FFFD.
char32_t decodeUtf8(std::string_view s, std::size_t& i);
void appendUtf8(std::string& out, char32_t cp);
/// The UTF-16 code unit of a WTF-8 surrogate (ED A0..BF 80..BF) at `s[i]`, or 0 if there is none.
char16_t surrogateAt(std::string_view s, std::size_t i);
/// `out += s` as JavaScript joins strings: a high surrogate that ends `out` and a low surrogate
/// that starts `s` become the one character they make together.
void concat(std::string& out, std::string_view s);

}  // namespace openui::js

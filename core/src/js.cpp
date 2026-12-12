// SPDX-License-Identifier: MIT
#include "openui/js.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <cstring>
#include <limits>
#ifdef OPENUI_DECIMAL_STRTOD
#include <cerrno>
#include <clocale>
#include <cstdlib>
#include <string>
#if defined(__APPLE__)
#include <xlocale.h>
#endif
#endif

#include "openui/ast.hpp"

namespace openui::js {

// ── UTF-8 ──

char32_t decodeUtf8(std::string_view s, std::size_t& i) {
    const auto b0 = static_cast<unsigned char>(s[i]);
    if (b0 < 0x80) {
        ++i;
        return b0;
    }
    auto cont = [&](std::size_t k) -> int {
        if (i + k >= s.size()) return -1;
        const auto b = static_cast<unsigned char>(s[i + k]);
        return (b & 0xC0) == 0x80 ? (b & 0x3F) : -1;
    };
    if ((b0 & 0xE0) == 0xC0) {
        const int c1 = cont(1);
        if (c1 >= 0 && b0 >= 0xC2) {
            i += 2;
            return static_cast<char32_t>(((b0 & 0x1F) << 6) | c1);
        }
    } else if ((b0 & 0xF0) == 0xE0) {
        const int c1 = cont(1);
        const int c2 = cont(2);
        if (c1 >= 0 && c2 >= 0) {
            const char32_t cp = static_cast<char32_t>(((b0 & 0x0F) << 12) | (c1 << 6) | c2);
            if (cp >= 0x800) {
                i += 3;
                return cp;
            }
        }
    } else if ((b0 & 0xF8) == 0xF0) {
        const int c1 = cont(1);
        const int c2 = cont(2);
        const int c3 = cont(3);
        if (c1 >= 0 && c2 >= 0 && c3 >= 0) {
            const char32_t cp = static_cast<char32_t>(((b0 & 0x07) << 18) | (c1 << 12) | (c2 << 6) | c3);
            if (cp >= 0x10000 && cp <= 0x10FFFF) {
                i += 4;
                return cp;
            }
        }
    }
    ++i;
    return 0xFFFD;
}

char16_t surrogateAt(std::string_view s, std::size_t i) {
    if (i + 2 >= s.size() || static_cast<unsigned char>(s[i]) != 0xED) return 0;
    const auto b1 = static_cast<unsigned char>(s[i + 1]);
    const auto b2 = static_cast<unsigned char>(s[i + 2]);
    if ((b1 & 0xE0) != 0xA0 || (b2 & 0xC0) != 0x80) return 0;
    return static_cast<char16_t>(0xD000u | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu));
}

void concat(std::string& out, std::string_view s) {
    if (out.size() >= 3 && s.size() >= 3) {
        const char16_t hi = surrogateAt(out, out.size() - 3);
        const char16_t lo = surrogateAt(s, 0);
        if (hi >= 0xD800 && hi <= 0xDBFF && lo >= 0xDC00) {
            out.resize(out.size() - 3);
            appendUtf8(out, 0x10000 + ((char32_t{hi} - 0xD800) << 10) + (char32_t{lo} - 0xDC00));
            out.append(s.substr(3));
            return;
        }
    }
    out.append(s);
}

void appendUtf8(std::string& out, char32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::size_t utf16Length(std::string_view s) {
    std::size_t n = 0;
    for (std::size_t i = 0; i < s.size();) {
        const char32_t cp = decodeUtf8(s, i);
        n += cp >= 0x10000 ? 2 : 1;
    }
    return n;
}

std::string utf16At(std::string_view s, std::size_t index) {
    std::size_t n = 0;
    for (std::size_t i = 0; i < s.size();) {
        const std::size_t start = i;
        const char32_t cp = decodeUtf8(s, i);
        const std::size_t width = cp >= 0x10000 ? 2 : 1;
        if (index < n + width) {
            if (width == 1) return std::string(s.substr(start, i - start));
            // One half of a surrogate pair, as a WTF-8 lone surrogate (what s[i] gives in JS).
            const char32_t half = index == n ? 0xD800 + ((cp - 0x10000) >> 10) : 0xDC00 + ((cp - 0x10000) & 0x3FF);
            std::string out;
            appendUtf8(out, half);
            return out;
        }
        n += width;
    }
    return {};
}

bool isJsSpace(char32_t cp) {
    switch (cp) {
        case 0x09:
        case 0x0A:
        case 0x0B:
        case 0x0C:
        case 0x0D:
        case 0x20:
        case 0xA0:
        case 0x1680:
        case 0x2028:
        case 0x2029:
        case 0x202F:
        case 0x205F:
        case 0x3000:
        case 0xFEFF:
            return true;
        default:
            return cp >= 0x2000 && cp <= 0x200A;
    }
}

std::string_view trimStart(std::string_view s) {
    std::size_t i = 0;
    while (i < s.size()) {
        std::size_t j = i;
        if (!isJsSpace(decodeUtf8(s, j))) break;
        i = j;
    }
    return s.substr(i);
}

std::string_view trimEnd(std::string_view s) {
    std::size_t end = s.size();
    while (end > 0) {
        std::size_t start = end - 1;
        while (start > 0 && (static_cast<unsigned char>(s[start]) & 0xC0) == 0x80) --start;
        std::size_t j = start;
        const char32_t cp = decodeUtf8(s, j);
        if (j != end || !isJsSpace(cp)) break;
        end = start;
    }
    return s.substr(0, end);
}

std::string_view trim(std::string_view s) {
    return trimEnd(trimStart(s));
}

// ── numbers ──

std::string numberToString(double x) {
    if (std::isnan(x)) return "NaN";
    if (x == 0) return "0";
    if (std::isinf(x)) return x < 0 ? "-Infinity" : "Infinity";
    if (x < 0) return "-" + numberToString(-x);
    std::array<char, 64> buf{};
    auto res = std::to_chars(buf.data(), buf.data() + buf.size(), x, std::chars_format::scientific);
    std::string sci(buf.data(), res.ptr);
    // "d.ddde+XX" → digits and exponent
    const auto epos = sci.find('e');
    std::string digits;
    for (std::size_t i = 0; i < epos; ++i)
        if (sci[i] != '.') digits.push_back(sci[i]);
    while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
    const int e = std::stoi(sci.substr(epos + 1));
    const int k = static_cast<int>(digits.size());
    const int n = e + 1;
    std::string out;
    if (k <= n && n <= 21) {
        out = digits + std::string(static_cast<std::size_t>(n - k), '0');
    } else if (0 < n && n <= 21) {
        out = digits.substr(0, static_cast<std::size_t>(n)) + "." + digits.substr(static_cast<std::size_t>(n));
    } else if (-6 < n && n <= 0) {
        out = "0." + std::string(static_cast<std::size_t>(-n), '0') + digits;
    } else {
        const int exp = n - 1;
        out = digits.substr(0, 1);
        if (k > 1) out += "." + digits.substr(1);
        out += exp < 0 ? "e-" : "e+";
        out += std::to_string(exp < 0 ? -exp : exp);
    }
    return out;
}

namespace {

bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

/// Length of the StrUnsignedDecimalLiteral at the start of `s` (0 if none). `strict` requires
/// digits (no "Infinity").
std::size_t decimalPrefix(std::string_view s, bool allowInfinity) {
    if (allowInfinity && s.substr(0, 8) == "Infinity") return 8;
    std::size_t i = 0;
    std::size_t intDigits = 0;
    while (i < s.size() && isDigit(s[i])) ++i, ++intDigits;
    std::size_t fracDigits = 0;
    if (i < s.size() && s[i] == '.') {
        std::size_t j = i + 1;
        while (j < s.size() && isDigit(s[j])) ++j, ++fracDigits;
        if (intDigits + fracDigits == 0) return 0;
        i = j;
    }
    if (intDigits + fracDigits == 0) return 0;
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
        std::size_t j = i + 1;
        if (j < s.size() && (s[j] == '+' || s[j] == '-')) ++j;
        std::size_t expDigits = 0;
        while (j < s.size() && isDigit(s[j])) ++j, ++expDigits;
        if (expDigits > 0) i = j;
    }
    return i;
}

// The nearest double to the decimal literal `s`; `outOfRange` when it rounds to 0 or overflows.
double parseDecimal(std::string_view s, bool& outOfRange) {
    double out = 0;
#ifdef OPENUI_DECIMAL_STRTOD
    static const locale_t c = newlocale(LC_ALL_MASK, "C", nullptr);  // POSIX; MSVC has from_chars
    const std::string z(s);
    errno = 0;
    out = strtod_l(z.c_str(), nullptr, c);
    // strtod also flags a subnormal result; from_chars, like JavaScript, keeps it.
    outOfRange = errno == ERANGE && (out == 0 || std::isinf(out));
#else
    const auto res = std::from_chars(s.data(), s.data() + s.size(), out, std::chars_format::general);
    outOfRange = res.ec == std::errc::result_out_of_range;
#endif
    return out;
}

double convertDecimal(std::string_view s, bool negative) {
    if (s == "Infinity") return negative ? -INFINITY : INFINITY;
    bool outOfRange = false;
    double out = parseDecimal(s, outOfRange);
    if (outOfRange) {
        // Decide overflow versus underflow from the decimal exponent.
        long exp10 = 0;
        const auto epos = s.find_first_of("eE");
        const std::string_view mant = s.substr(0, epos);
        if (epos != std::string_view::npos) {
            std::string_view ex = s.substr(epos + 1);
            bool neg = false;
            if (!ex.empty() && (ex[0] == '+' || ex[0] == '-')) {
                neg = ex[0] == '-';
                ex.remove_prefix(1);
            }
            for (char c : ex) {
                exp10 = exp10 * 10 + (c - '0');
                if (exp10 > 100000) break;
            }
            if (neg) exp10 = -exp10;
        }
        const auto dot = mant.find('.');
        const std::string_view ip = mant.substr(0, dot);
        std::size_t lead = 0;
        while (lead < ip.size() && ip[lead] == '0') ++lead;
        const bool big = (ip.size() - lead) > 0 ? (static_cast<long>(ip.size() - lead) + exp10 > 0) : false;
        out = big ? INFINITY : 0.0;
    }
    return negative ? -out : out;
}

}  // namespace

double stringToNumber(std::string_view text) {
    std::string_view s = trim(text);
    if (s.empty()) return 0;
    if (s.size() > 2 && s[0] == '0' &&
        (s[1] == 'x' || s[1] == 'X' || s[1] == 'o' || s[1] == 'O' || s[1] == 'b' || s[1] == 'B')) {
        const int base = (s[1] == 'x' || s[1] == 'X') ? 16 : (s[1] == 'o' || s[1] == 'O') ? 8 : 2;
        double v = 0;
        for (std::size_t i = 2; i < s.size(); ++i) {
            const char c = s[i];
            int d = -1;
            if (isDigit(c))
                d = c - '0';
            else if (c >= 'a' && c <= 'f')
                d = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F')
                d = c - 'A' + 10;
            if (d < 0 || d >= base) return NAN;
            v = v * base + d;
        }
        return v;
    }
    bool negative = false;
    if (s[0] == '+' || s[0] == '-') {
        negative = s[0] == '-';
        s.remove_prefix(1);
    }
    const std::size_t n = decimalPrefix(s, true);
    if (n == 0 || n != s.size()) return NAN;
    return convertDecimal(s, negative);
}

double parseFloat(std::string_view text) {
    std::string_view s = trimStart(text);
    bool negative = false;
    if (!s.empty() && (s[0] == '+' || s[0] == '-')) {
        negative = s[0] == '-';
        s.remove_prefix(1);
    }
    const std::size_t n = decimalPrefix(s, true);
    if (n == 0) return NAN;
    return convertDecimal(s.substr(0, n), negative);
}

double toNumber(const Value& v) {
    if (v.isNumber()) return v.asNumber();
    if (v.isString()) {
        const double n = stringToNumber(v.asString());
        return std::isnan(n) ? 0 : n;
    }
    if (v.isBool()) return v.asBool() ? 1 : 0;
    return 0;
}

std::string toString(const Value& v) {
    if (v.isUndefined()) return "undefined";
    if (v.isNull()) return "null";
    if (v.isBool()) return v.asBool() ? "true" : "false";
    if (v.isNumber()) return numberToString(v.asNumber());
    if (v.isString()) return v.asString();
    if (v.isArray()) {
        std::string out;
        bool first = true;
        for (const auto& e : v.asArray()) {
            if (!first) out.push_back(',');
            first = false;
            if (!e.isNullish()) out += toString(e);
        }
        return out;
    }
    return "[object Object]";
}

double toNumberStrict(const Value& v) {
    if (v.isNumber()) return v.asNumber();
    if (v.isString()) return stringToNumber(v.asString());
    if (v.isBool()) return v.asBool() ? 1 : 0;
    if (v.isNull()) return 0;
    if (v.isUndefined()) return NAN;
    return stringToNumber(toString(v));
}

bool truthy(const Value& v) {
    if (v.isNullish()) return false;
    if (v.isBool()) return v.asBool();
    if (v.isNumber()) {
        const double d = v.asNumber();
        return !(d == 0 || std::isnan(d));
    }
    if (v.isString()) return !v.asString().empty();
    return true;
}

std::string_view typeOf(const Value& v) {
    if (v.isUndefined()) return "undefined";
    if (v.isBool()) return "boolean";
    if (v.isNumber()) return "number";
    if (v.isString()) return "string";
    return "object";
}

bool looseEquals(const Value& a, const Value& b) {
    if (a.index() == b.index()) {
        if (a.isNullish()) return true;
        if (a.isNumber()) return a.asNumber() == b.asNumber();
        return a.strictEquals(b);
    }
    if (a.isNullish() || b.isNullish()) return a.isNullish() && b.isNullish();
    if (a.isNumber() && b.isString()) return a.asNumber() == stringToNumber(b.asString());
    if (a.isString() && b.isNumber()) return stringToNumber(a.asString()) == b.asNumber();
    if (a.isBool()) return looseEquals(Value(a.asBool() ? 1.0 : 0.0), b);
    if (b.isBool()) return looseEquals(a, Value(b.asBool() ? 1.0 : 0.0));
    if (a.isObjectLike() && (b.isNumber() || b.isString())) return looseEquals(Value(toString(a)), b);
    if (b.isObjectLike() && (a.isNumber() || a.isString())) return looseEquals(a, Value(toString(b)));
    return false;
}

// ── collation (approximation of ICU root, see SPEC_NOTES §13) ──

namespace {

struct Key {
    std::uint32_t primary;
    std::uint8_t secondary;  // accent
    std::uint8_t tertiary;   // 0 lower / uncased, 1 upper
};

char32_t baseLatin(char32_t cp, std::uint8_t* accent) {
    // Latin-1 letters with diacritics fold to their base letter with a secondary difference.
    static const char* const map = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    if (cp >= 0xC0 && cp <= 0xFF) {
        const char m = map[cp - 0xC0];
        if (m != '*' && m != '/') {
            *accent = static_cast<std::uint8_t>(1 + (cp & 0x7));
            return static_cast<unsigned char>(m);
        }
    }
    return cp;
}

Key collationKey(char32_t cp) {
    static const std::string_view order = "\t\n\v\f\r _-,;:!?.'\"()[]{}@*/\\&#%`^+<=>|~$0123456789";
    std::uint8_t accent = 0;
    cp = baseLatin(cp, &accent);
    if (cp < 0x80) {
        const char c = static_cast<char>(cp);
        if (c >= 'a' && c <= 'z') return {200u + static_cast<std::uint32_t>(c - 'a'), accent, 0};
        if (c >= 'A' && c <= 'Z') return {200u + static_cast<std::uint32_t>(c - 'A'), accent, 1};
        const auto pos = order.find(c);
        if (pos != std::string_view::npos) return {10u + static_cast<std::uint32_t>(pos), 0, 0};
        return {1, 0, 0};  // other controls: nearly ignorable
    }
    return {1000u + static_cast<std::uint32_t>(cp), accent, 0};
}

std::vector<Key> keysOf(std::string_view s) {
    std::vector<Key> out;
    for (std::size_t i = 0; i < s.size();) out.push_back(collationKey(decodeUtf8(s, i)));
    return out;
}

}  // namespace

int localeCompare(std::string_view a, std::string_view b) {
    const auto ka = keysOf(a);
    const auto kb = keysOf(b);
    const std::size_t n = std::min(ka.size(), kb.size());
    for (std::size_t i = 0; i < n; ++i)
        if (ka[i].primary != kb[i].primary) return ka[i].primary < kb[i].primary ? -1 : 1;
    if (ka.size() != kb.size()) return ka.size() < kb.size() ? -1 : 1;
    for (std::size_t i = 0; i < n; ++i)
        if (ka[i].secondary != kb[i].secondary) return ka[i].secondary < kb[i].secondary ? -1 : 1;
    for (std::size_t i = 0; i < n; ++i)
        if (ka[i].tertiary != kb[i].tertiary) return ka[i].tertiary < kb[i].tertiary ? -1 : 1;
    if (a != b) return a < b ? -1 : 1;
    return 0;
}

std::string toUpperCase(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        char32_t cp = decodeUtf8(s, i);
        if (cp >= 'a' && cp <= 'z')
            cp -= 0x20;
        else if (cp == 0xDF) {
            out += "SS";
            continue;
        } else if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7)
            cp -= 0x20;
        else if (cp == 0xFF)
            cp = 0x178;
        else if (cp >= 0x3B1 && cp <= 0x3C9 && cp != 0x3C2)
            cp -= 0x20;
        else if (cp == 0x3C2)
            cp = 0x3A3;
        else if (cp >= 0x430 && cp <= 0x44F)
            cp -= 0x20;
        else if (cp >= 0x450 && cp <= 0x45F)
            cp -= 0x50;
        appendUtf8(out, cp);
    }
    return out;
}

}  // namespace openui::js

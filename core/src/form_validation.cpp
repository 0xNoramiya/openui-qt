// SPDX-License-Identifier: MIT
#include "openui/form_validation.hpp"

#include <cmath>
#include <regex>

#include "openui/js.hpp"

namespace openui {

namespace {

bool isNumericRule(const std::string& t) {
    return t == "min" || t == "max" || t == "minLength" || t == "maxLength";
}

bool isEmpty(const Value& v) {
    if (v.isNullish()) return true;
    if (v.isString() && v.asString().empty()) return true;
    if (v.isArray() && v.asArray().empty()) return true;
    if (v.isObject()) {
        const Object& o = v.asObject();
        if (const Value* inner = o.find("value")) return isEmpty(*inner);
        if (o.size() == 0) return true;
    }
    return false;
}

/// JavaScript `parseFloat(String(value))`.
double parseFloatOf(const Value& v) {
    return js::parseFloat(js::toString(v));
}

std::string fmt(double n) {
    return js::numberToString(n);
}

/// /^[^\s@]+@[^\s@]+\.[^\s@]+$/
bool isEmail(const std::string& s) {
    std::vector<char32_t> cps;
    for (std::size_t i = 0; i < s.size();) cps.push_back(js::decodeUtf8(s, i));
    for (char32_t c : cps)
        if (js::isJsSpace(c)) return false;
    std::size_t at = 0, ats = 0;
    for (std::size_t i = 0; i < cps.size(); ++i)
        if (cps[i] == U'@') {
            at = i;
            ++ats;
        }
    if (ats != 1 || at == 0) return false;
    // After '@': [^@]+ '.' [^@]+ with backtracking means some '.' that is not first or last.
    const std::size_t n = cps.size();
    for (std::size_t i = at + 2; i + 1 < n; ++i)
        if (cps[i] == U'.') return true;
    return false;
}

/// An approximation of `new URL(value)` succeeding: a scheme, and for the special schemes a host.
bool isUrl(const std::string& raw) {
    const std::string s(js::trim(raw));
    std::size_t i = 0;
    auto alpha = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    if (s.empty() || !alpha(s[0])) return false;
    while (i < s.size() && (alpha(s[i]) || (s[i] >= '0' && s[i] <= '9') || s[i] == '+' || s[i] == '-' || s[i] == '.'))
        ++i;
    if (i >= s.size() || s[i] != ':') return false;
    std::string scheme = s.substr(0, i);
    for (auto& c : scheme) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const std::string rest = s.substr(i + 1);
    const bool special = scheme == "http" || scheme == "https" || scheme == "ws" || scheme == "wss" || scheme == "ftp";
    if (scheme == "file") return true;
    if (!special) return true;
    std::size_t p = 0;
    while (p < rest.size() && (rest[p] == '/' || rest[p] == '\\')) ++p;
    std::size_t end = rest.find_first_of("/\\?#", p);
    std::string authority = rest.substr(p, end == std::string::npos ? std::string::npos : end - p);
    if (const auto atPos = authority.rfind('@'); atPos != std::string::npos) authority = authority.substr(atPos + 1);
    std::string host = authority;
    if (!host.empty() && host[0] == '[') {
        const auto close = host.find(']');
        if (close == std::string::npos) return false;
        return true;
    }
    if (const auto colon = host.rfind(':'); colon != std::string::npos) {
        const std::string port = host.substr(colon + 1);
        for (char c : port)
            if (c < '0' || c > '9') return false;
        if (!port.empty() && std::stoul(port.size() > 6 ? std::string("999999") : port) > 65535) return false;
        host = host.substr(0, colon);
    }
    if (host.empty()) return false;
    for (char c : host)
        if (c == ' ' || c == '<' || c == '>' || c == '^' || c == '|' || c == '%' || c == '#') return false;
    return true;
}

ValidatorMap makeBuiltins() {
    ValidatorMap m;
    m["required"] = [](const Value& v, const Value&) -> std::optional<std::string> {
        if (isEmpty(v)) return "This field is required";
        if (v.isObject()) {
            const Object& o = v.asObject();
            bool allBool = o.size() > 0, any = false;
            for (const auto& [k, x] : o.entries()) {
                if (!x.isBool())
                    allBool = false;
                else if (x.asBool())
                    any = true;
            }
            if (allBool && !any) return "At least one option is required";
        }
        return std::nullopt;
    };
    m["email"] = [](const Value& v, const Value&) -> std::optional<std::string> {
        if (isEmpty(v)) return std::nullopt;
        if (!v.isString() || !isEmail(v.asString())) return "Please enter a valid email";
        return std::nullopt;
    };
    m["url"] = [](const Value& v, const Value&) -> std::optional<std::string> {
        if (isEmpty(v)) return std::nullopt;
        if (!v.isString() || !isUrl(v.asString())) return "Please enter a valid URL";
        return std::nullopt;
    };
    m["numeric"] = [](const Value& v, const Value&) -> std::optional<std::string> {
        if (isEmpty(v)) return std::nullopt;
        if (v.isNumber() && !std::isnan(v.asNumber())) return std::nullopt;
        if (v.isString() && !std::isnan(js::parseFloat(v.asString())) && !js::trim(v.asString()).empty())
            return std::nullopt;
        return "Must be a number";
    };
    m["min"] = [](const Value& v, const Value& arg) -> std::optional<std::string> {
        if (isEmpty(v)) return std::nullopt;
        const double n = v.isNumber() ? v.asNumber() : parseFloatOf(v);
        if (std::isnan(n)) return std::nullopt;
        const double min = js::toNumberStrict(arg);
        if (n >= min) return std::nullopt;
        return "Must be at least " + fmt(min);
    };
    m["max"] = [](const Value& v, const Value& arg) -> std::optional<std::string> {
        if (isEmpty(v)) return std::nullopt;
        const double n = v.isNumber() ? v.asNumber() : parseFloatOf(v);
        if (std::isnan(n)) return std::nullopt;
        const double max = js::toNumberStrict(arg);
        if (n <= max) return std::nullopt;
        return "Must be no more than " + fmt(max);
    };
    m["minLength"] = [](const Value& v, const Value& arg) -> std::optional<std::string> {
        if (isEmpty(v) || !v.isString()) return std::nullopt;
        const double min = js::toNumberStrict(arg);
        if (static_cast<double>(js::utf16Length(v.asString())) >= min) return std::nullopt;
        return "Must be at least " + fmt(min) + " characters";
    };
    m["maxLength"] = [](const Value& v, const Value& arg) -> std::optional<std::string> {
        if (isEmpty(v) || !v.isString()) return std::nullopt;
        const double max = js::toNumberStrict(arg);
        if (static_cast<double>(js::utf16Length(v.asString())) <= max) return std::nullopt;
        return "Must be no more than " + fmt(max) + " characters";
    };
    m["pattern"] = [](const Value& v, const Value& arg) -> std::optional<std::string> {
        if (isEmpty(v) || !v.isString() || !arg.isString()) return std::nullopt;
        try {
            const std::regex re(arg.asString(), std::regex::ECMAScript);
            if (std::regex_search(v.asString(), re)) return std::nullopt;
            return "Invalid format";
        } catch (const std::regex_error&) {
            return std::nullopt;
        }
    };
    return m;
}

}  // namespace

ParsedRule parseRule(const std::string& rule) {
    const auto colon = rule.find(':');
    if (colon == std::string::npos) return {rule, Value()};
    ParsedRule r{rule.substr(0, colon), Value()};
    const std::string raw = rule.substr(colon + 1);
    const double n = js::stringToNumber(raw);
    if (isNumericRule(r.type) && !std::isnan(n))
        r.arg = n;
    else
        r.arg = raw;
    return r;
}

std::vector<ParsedRule> parseRules(const Value& rules) {
    std::vector<ParsedRule> out;
    if (!rules.isArray()) return out;
    for (const auto& r : rules.asArray())
        if (r.isString()) out.push_back(parseRule(r.asString()));
    return out;
}

std::vector<ParsedRule> parseStructuredRules(const Value& rules) {
    std::vector<ParsedRule> out;
    if (!rules.isObject()) return out;
    for (const auto& [k, v] : rules.asObject().entries()) {
        if (v.isNullish() || (v.isBool() && !v.asBool())) continue;
        if (v.isBool())
            out.push_back({k, Value()});
        else
            out.push_back({k, v});
    }
    return out;
}

const ValidatorMap& builtInValidators() {
    static const ValidatorMap m = makeBuiltins();
    return m;
}

std::optional<std::string> validate(const Value& value, const std::vector<ParsedRule>& rules,
                                    const ValidatorMap* custom) {
    for (const auto& rule : rules) {
        const ValidatorFn* fn = nullptr;
        if (custom) {
            auto it = custom->find(rule.type);
            if (it != custom->end()) fn = &it->second;
        }
        if (!fn) {
            auto it = builtInValidators().find(rule.type);
            if (it != builtInValidators().end()) fn = &it->second;
        }
        if (!fn) continue;
        if (auto err = (*fn)(value, rule.arg)) return err;
    }
    return std::nullopt;
}

}  // namespace openui

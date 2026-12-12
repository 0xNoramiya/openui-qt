// SPDX-License-Identifier: MIT
#include "openui/message.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "openui/js.hpp"
#include "openui/json.hpp"

namespace openui {

namespace {

constexpr std::string_view PREFIX = "]]>openui:";
constexpr std::string_view CONTENT_MARKER = "]]>openui:content";

bool startsWith(std::string_view s, std::string_view p) {
    return s.substr(0, p.size()) == p;
}

std::vector<std::string> splitLines(std::string_view s) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (true) {
        const auto nl = s.find('\n', start);
        if (nl == std::string_view::npos) {
            out.emplace_back(s.substr(start));
            return out;
        }
        out.emplace_back(s.substr(start, nl - start));
        start = nl + 1;
    }
}

std::string_view stripCr(std::string_view s) {
    if (!s.empty() && s.back() == '\r') s.remove_suffix(1);
    return s;
}

/// MARKER = /^\]\]>openui:([a-z]+)(?:\?(.*))?$/
bool matchMarker(std::string_view line, std::string& kind, std::optional<std::string>& query) {
    if (!startsWith(line, PREFIX)) return false;
    std::size_t i = PREFIX.size();
    const std::size_t start = i;
    while (i < line.size() && line[i] >= 'a' && line[i] <= 'z') ++i;
    if (i == start) return false;
    kind = std::string(line.substr(start, i - start));
    if (i == line.size()) {
        query.reset();
        return true;
    }
    if (line[i] != '?') return false;
    query = std::string(line.substr(i + 1));
    return true;
}

Object readAttributes(const std::string& query) {
    Object out;
    std::size_t start = 0;
    while (true) {
        const auto amp = query.find('&', start);
        const std::string pair = query.substr(start, amp == std::string::npos ? std::string::npos : amp - start);
        const auto eq = pair.find('=');
        const std::string key = decodeAttribute(eq == std::string::npos ? pair : pair.substr(0, eq));
        if (!key.empty()) out.set(key, eq == std::string::npos ? std::string() : decodeAttribute(pair.substr(eq + 1)));
        if (amp == std::string::npos) break;
        start = amp + 1;
    }
    return out;
}

/// RETRY: /([^\n])(?=\]\]>openui:content(?:\?|\r?\n|$))/g → "$1\n"
std::string applyRetry(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (std::size_t i = 0; i < text.size(); ++i) {
        out.push_back(text[i]);
        if (text[i] == '\n') continue;
        const std::string_view rest = text.substr(i + 1);
        if (!startsWith(rest, CONTENT_MARKER)) continue;
        const std::string_view after = rest.substr(CONTENT_MARKER.size());
        if (after.empty() || after[0] == '?' || after[0] == '\n' || startsWith(after, "\r\n")) out.push_back('\n');
    }
    return out;
}

int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

}  // namespace

std::string encodeAttribute(std::string_view s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '*') {
            out.push_back(static_cast<char>(c));
        } else if (c == ' ') {
            out.push_back('+');
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0xF]);
        }
    }
    return out;
}

std::string decodeAttribute(std::string_view raw) {
    std::string s(raw);
    std::replace(s.begin(), s.end(), '+', ' ');
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '%') {
            out.push_back(s[i]);
            continue;
        }
        if (i + 2 >= s.size()) return std::string(raw);
        const int hi = hexVal(s[i + 1]);
        const int lo = hexVal(s[i + 2]);
        if (hi < 0 || lo < 0) return std::string(raw);
        out.push_back(static_cast<char>(hi * 16 + lo));
        i += 2;
    }
    // decodeURIComponent throws on malformed UTF-8 (and on encoded surrogates).
    for (std::size_t i = 0; i < out.size();) {
        const std::size_t before = i;
        const char32_t cp = js::decodeUtf8(out, i);
        const bool replaced = cp == 0xFFFD && !(i - before == 3 && static_cast<unsigned char>(out[before]) == 0xEF);
        if (replaced || (cp >= 0xD800 && cp <= 0xDFFF)) return std::string(raw);
    }
    return out;
}

ParsedMessage parseMessage(std::string_view raw, bool streaming) {
    ParsedMessage result;
    if (raw.find("]]>") == std::string_view::npos) {
        const auto nl = raw.rfind('\n');
        const std::string_view last = nl == std::string_view::npos ? raw : raw.substr(nl + 1);
        const bool held = streaming && !last.empty() && startsWith(PREFIX, last);
        if (held) {
            std::string_view kept = nl == std::string_view::npos ? std::string_view() : raw.substr(0, nl);
            result.content = std::string(stripCr(kept));
        } else {
            result.content = std::string(raw);
        }
        return result;
    }
    std::string text = applyRetry(raw);
    if (streaming) {
        // RETRY_CUT: /[^\n](\]\]>[a-z:]*)$/
        const auto at = text.rfind("]]>");
        if (at != std::string::npos && at > 0 && text[at - 1] != '\n') {
            const std::string tail = text.substr(at);
            const bool letters =
                std::all_of(tail.begin() + 3, tail.end(), [](char c) { return (c >= 'a' && c <= 'z') || c == ':'; });
            if (letters && startsWith(CONTENT_MARKER, tail)) text = text.substr(0, at);
        }
    }
    std::vector<std::string> lines = splitLines(text);
    const std::string& lastLine = lines.back();
    const bool held = streaming && !lastLine.empty() && (startsWith(lastLine, PREFIX) || startsWith(PREFIX, lastLine));
    if (held) lines.pop_back();

    struct Section {
        std::optional<std::string> kind;
        Object attributes;
        std::vector<std::string> lines;
    };
    std::vector<Section> sections(1);
    auto close = [&] {
        auto& body = sections.back().lines;
        if (!body.empty()) body.back() = std::string(stripCr(body.back()));
    };
    std::ptrdiff_t endAt = -1;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::string kind;
        std::optional<std::string> query;
        if (!matchMarker(stripCr(lines[i]), kind, query)) {
            sections.back().lines.push_back(lines[i]);
            continue;
        }
        close();
        if (kind == "end") {
            endAt = static_cast<std::ptrdiff_t>(sections.size()) - 1;
            if (i + 2 == lines.size() && lines[i + 1].empty()) break;
            continue;
        }
        sections.push_back({kind, readAttributes(query.value_or("")), {}});
    }
    if (held) close();

    std::ptrdiff_t win = 0, ctx = -1;
    for (std::size_t i = 0; i < sections.size(); ++i) {
        if (sections[i].kind == std::optional<std::string>("content")) win = static_cast<std::ptrdiff_t>(i);
        if (sections[i].kind == std::optional<std::string>("context")) ctx = static_cast<std::ptrdiff_t>(i);
    }
    auto join = [](const std::vector<std::string>& ls) {
        std::string out;
        for (std::size_t i = 0; i < ls.size(); ++i) {
            if (i) out.push_back('\n');
            out += ls[i];
        }
        return out;
    };
    if (ctx > win) {
        const std::string body = join(sections[static_cast<std::size_t>(ctx)].lines);
        auto parsed = json::parse(body);
        result.context = parsed ? *parsed : Value(body);
    }
    const Section& winner = sections[static_cast<std::size_t>(win)];
    result.content = join(winner.lines);
    result.attributes = winner.attributes;
    result.end = endAt >= win;
    return result;
}

std::string buildMessage(const BuildMessageInput& in) {
    std::string query;
    for (const auto& [k, v] : in.attributes.entries()) {
        if (!query.empty()) query.push_back('&');
        query += encodeAttribute(k) + "=" + encodeAttribute(js::toString(v));
    }
    std::string out = std::string(PREFIX) + "content" + (query.empty() ? "" : "?" + query) + "\n" + in.content;
    if (!in.context.isNullish())
        out += "\n" + std::string(PREFIX) + "context\n" +
               (in.context.isString() ? in.context.asString() : json::stringify(in.context));
    return in.end ? out + "\n" + std::string(PREFIX) + "end" : out;
}

// ─── Response bundle (OpenUI Cloud scripts) ───

namespace {

constexpr std::string_view SCRIPTS = "]]>openui:scripts";

/// The first `]]>` outside strings and comments.
std::ptrdiff_t markerIndex(std::string_view text) {
    if (text.find("]]>") == std::string_view::npos) return -1;
    char quote = 0;
    bool escaped = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quote) {
            if (escaped)
                escaped = false;
            else if (c == '\\')
                escaped = true;
            else if (c == quote)
                quote = 0;
        } else if (c == '#' || (c == '/' && i + 1 < text.size() && text[i + 1] == '/')) {
            const auto nl = text.find('\n', i);
            if (nl == std::string_view::npos) return -1;
            i = nl;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (startsWith(text.substr(i), "]]>")) {
            return static_cast<std::ptrdiff_t>(i);
        }
    }
    return -1;
}

struct Scripts {
    std::set<std::string> names;
    std::string revision;
};

std::optional<Scripts> readScripts(std::string_view header, std::string_view payload) {
    auto h = json::parse(header);
    auto p = json::parse(payload);
    if (!h || !p || !p->isArray()) return std::nullopt;
    const Value count = h->isObject() ? h->asObject().get("count") : Value();
    if (!count.isNumber()) return std::nullopt;
    const double n = count.asNumber();
    if (n != std::floor(n) || std::fabs(n) > 9007199254740991.0) return std::nullopt;
    if (static_cast<std::size_t>(n) != p->asArray().size() || n < 0) return std::nullopt;
    Scripts s;
    std::vector<std::pair<std::string, std::string>> entries;
    for (const auto& script : p->asArray()) {
        if (!script.isObject()) return std::nullopt;
        const Value& name = script.asObject().get("name");
        const Value& code = script.asObject().get("code");
        if (!name.isString() || name.asString().empty() || !code.isString() || s.names.count(name.asString()))
            return std::nullopt;
        s.names.insert(name.asString());
        entries.emplace_back(name.asString(), code.asString());
    }
    std::stable_sort(entries.begin(), entries.end(),
                     [](const auto& a, const auto& b) { return js::localeCompare(a.first, b.first) < 0; });
    Array arr;
    for (const auto& [name, code] : entries) {
        Object o;
        o.set("name", name);
        o.set("code", code);
        arr.push_back(makeObject(std::move(o)));
    }
    s.revision = json::stringify(makeArray(std::move(arr)));
    return s;
}

/// BARE_SCRIPTS = /^\]\]>openui:scripts(?=\?|\r?$)/gm → "$& "
std::string markBareScripts(std::string_view text) {
    std::string out;
    std::size_t start = 0;
    while (true) {
        const auto nl = text.find('\n', start);
        std::string_view line = text.substr(start, nl == std::string_view::npos ? std::string_view::npos : nl - start);
        out += line;
        if (startsWith(line, SCRIPTS)) {
            const std::string_view after = line.substr(SCRIPTS.size());
            if (after.empty() || after[0] == '?' || after == "\r") out.insert(out.size() - after.size(), " ");
        }
        if (nl == std::string_view::npos) break;
        out.push_back('\n');
        start = nl + 1;
    }
    return out;
}

}  // namespace

ResponseBundle parseResponseBundle(std::string_view text, bool streaming) {
    // CONTENT_LINE = /^\]\]>openui:content(?:\?.*)?\r?$(\n?)/m
    bool framed = false;
    {
        std::size_t start = 0;
        while (start <= text.size()) {
            const auto nl = text.find('\n', start);
            std::string_view line =
                text.substr(start, nl == std::string_view::npos ? std::string_view::npos : nl - start);
            std::string_view l = stripCr(line);
            if (startsWith(l, CONTENT_MARKER) &&
                (l.size() == CONTENT_MARKER.size() || l[CONTENT_MARKER.size()] == '?')) {
                framed = !streaming || nl != std::string_view::npos;
                break;
            }
            if (nl == std::string_view::npos) break;
            start = nl + 1;
        }
    }
    const ParsedMessage msg = parseMessage(markBareScripts(text), streaming);
    std::string program = msg.content;
    bool section = false;
    std::optional<Scripts> scripts;
    const std::ptrdiff_t at = markerIndex(program);
    if (at >= 0 && startsWith(std::string_view(program).substr(static_cast<std::size_t>(at)), SCRIPTS)) {
        section = true;
        const std::size_t a = static_cast<std::size_t>(at);
        const auto newline = program.find('\n', a);
        std::size_t to = program.size();
        if (newline != std::string::npos) {
            const std::ptrdiff_t next = markerIndex(std::string_view(program).substr(newline + 1));
            if (next >= 0) to = newline + 1 + static_cast<std::size_t>(next);
            scripts = readScripts(std::string_view(program).substr(a + SCRIPTS.size(), newline - a - SCRIPTS.size()),
                                  std::string_view(program).substr(newline + 1, to - newline - 1));
        }
        std::string before = a > 0 ? program.substr(0, a) : std::string();
        if (!before.empty() && before.back() == '\n') {
            before.pop_back();
            if (!before.empty() && before.back() == '\r') before.pop_back();
        }
        const std::string after = program.substr(to);
        program = after.empty() ? before : before + "\n" + after;
    }
    ResponseBundle b;
    b.program = std::move(program);
    if (!framed && !section && !msg.end) return b;
    if (framed && msg.attributes.has("name")) b.metadata.set("name", msg.attributes.get("name"));
    std::optional<std::string> error;
    if (section && !scripts) error = "Invalid scripts bundle";
    if (scripts) b.scripts = scripts->names;
    b.complete = !error && (msg.end || !streaming || !framed);
    b.isBundle = true;
    if (!streaming) b.error = error;
    if (scripts && !scripts->names.empty()) b.scriptRevision = scripts->revision;
    return b;
}

}  // namespace openui

// SPDX-License-Identifier: MIT
// Port of lang-core runtime/renderer/__tests__/response.test.ts.
#include <algorithm>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "openui/js.hpp"
#include "openui/json.hpp"
#include "openui/message.hpp"
#include "runtime_test_support.hpp"
#include "test.hpp"

using namespace openui;
using openui_test::J;

namespace {

const std::string program = "```openui-lang\nroot = Text(\"Hello\")\n```\n";
// The newline before a marker line is not part of the program (spec 7.2).
const std::string body = std::string(js::trimEnd(program));
const std::string script = R"x({"name":"sales_total","code":"async ({ tools }) => tools.get_sales({})"})x";

std::string scriptsSection(const std::string& values, const std::string& count = "1") {
    return "]]>openui:scripts {\"count\":" + count + "}\n" + json::stringify(J(values)) + "\n";
}

std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    for (std::size_t i = s.find(from); i != std::string::npos; i = s.find(from, i + to.size()))
        s.replace(i, from.size(), to);
    return s;
}

std::string trimEnd(const std::string& s) {
    return std::string(js::trimEnd(s));
}

using Names = std::set<std::string>;
const std::optional<std::string> noError;

/// `toEqual({ program, scripts, complete, isBundle, error })`.
void expectBundle(const ResponseBundle& b, const std::string& prog, const Names& scripts, bool complete, bool isBundle,
                  const std::optional<std::string>& error) {
    CHECK_EQ(b.program, prog);
    CHECK(b.scripts == scripts);
    CHECK_EQ(b.complete, complete);
    CHECK_EQ(b.isBundle, isBundle);
    CHECK(b.error == error);
}

const std::string invalid = "Invalid scripts bundle";

}  // namespace

// ─── plain programs ───

TEST("response: preserves an unframed response: %j") {
    // null maps to the empty string here (render passes "" for a null response).
    for (const std::string& response :
         {std::string(""), std::string("  \n"), std::string("root = Text(\"Hello\")"), program})
        for (const bool streaming : {false, true})
            expectBundle(parseResponseBundle(response, streaming), response, {}, true, false, noError);
}

// ─── content ───

TEST("response: separates the program from its envelope") {
    const std::string response =
        " \n]]>openui:content?v=2&name=Sales+%26+Growth+%E2%82%AC\n" + program + "]]>openui:end\n";
    const ResponseBundle b = parseResponseBundle(response, false);
    expectBundle(b, body, {}, true, true, noError);
}

TEST("response: accepts a bundle without scripts") {
    const ResponseBundle b = parseResponseBundle("]]>openui:content\n" + program + "]]>openui:end", false);
    CHECK_EQ(b.program, body);
    CHECK_EQ(b.complete, true);
    CHECK(b.error == noError);
}

TEST("response: handles Windows line endings") {
    const std::string response = "]]>openui:content?name=Sales\r\n" + replaceAll(program, "\n", "\r\n") +
                                 replaceAll(scriptsSection("[" + script + "]"), "\n", "\r\n") + "]]>openui:end\r\n";
    const ResponseBundle b = parseResponseBundle(response, false);
    CHECK_EQ(b.program, replaceAll(body, "\n", "\r\n"));
    CHECK(b.scripts == Names{"sales_total"});
    CHECK_EQ(b.complete, true);
    CHECK(b.error == noError);
}

TEST("response: uses the latest content section without retaining old scripts") {
    const std::string previous =
        "]]>openui:content?name=Previous\n" + program + scriptsSection("[" + script + "]") + "]]>openui:end\n";
    const std::string replacement = "root = Text(\"Updated\")\n";
    const std::string response = previous + "]]>openui:content\n" + replacement + "]]>openui:end";
    expectBundle(parseResponseBundle(response, false), trimEnd(replacement), {}, true, true, noError);
}

// ─── scripts ───

TEST("response: extracts script names without including script definitions in the program") {
    const std::string values = "[" + script + R"(, {"name": "save_sales", "code": "async () => null"}])";
    const std::string response = "]]>openui:content\n" + program + scriptsSection(values, "2") + "]]>openui:end";
    const ResponseBundle b = parseResponseBundle(response, false);
    CHECK_EQ(b.program, body);
    CHECK(b.scripts == (Names{"sales_total", "save_sales"}));
    CHECK_EQ(b.complete, true);
    CHECK(b.error == noError);
}

TEST("response: accepts an explicitly empty scripts section") {
    const std::string response = "]]>openui:content\n" + program + scriptsSection("[]", "0") + "]]>openui:end";
    const ResponseBundle b = parseResponseBundle(response, false);
    CHECK(b.scripts.empty());
    CHECK_EQ(b.complete, true);
    CHECK(b.error == noError);
}

TEST("response: accepts a legacy script bundle with end marker %j") {
    for (const char* end : {"", "]]>openui:end"}) {
        const std::string response = program + scriptsSection("[" + script + "]") + end;
        const ResponseBundle b = parseResponseBundle(response, false);
        CHECK_EQ(b.program, body);
        CHECK_EQ(b.isBundle, true);
        CHECK(b.scripts == Names{"sales_total"});
        CHECK_EQ(b.complete, true);
        CHECK(b.error == noError);
    }
}

TEST("response: rejects %s after streaming finishes") {
    struct Case {
        const char* label;
        std::string values;
        std::string count;
    };
    const std::vector<Case> cases = {
        {"non-array payload", "{}", "1"},
        {"null payload", "null", "1"},
        {"mismatched count", "[" + script + "]", "2"},
        {"string count", "[" + script + "]", "\"1\""},
        {"fractional count", "[" + script + "]", "1.5"},
        {"negative count", "[]", "-1"},
        {"null entry", "[null]", "1"},
        {"missing name", R"([{"code": "async () => null"}])", "1"},
        {"empty name", R"x([{"name": "", "code": "async ({ tools }) => tools.get_sales({})"}])x", "1"},
        {"non-string name", R"x([{"name": 42, "code": "async ({ tools }) => tools.get_sales({})"}])x", "1"},
        {"missing code", R"([{"name": "sales_total"}])", "1"},
        {"non-string code", R"([{"name": "sales_total", "code": 42}])", "1"},
        {"duplicate names", "[" + script + "," + script + "]", "2"},
    };
    for (const auto& c : cases) {
        const std::string response =
            "]]>openui:content\n" + program + scriptsSection(c.values, c.count) + "]]>openui:end";
        const ResponseBundle done = parseResponseBundle(response, false);
        if (done.program != body || done.complete || done.error != invalid) {
            std::cout << "    case: " << c.label << "\n";
            CHECK_EQ(done.program, body);
            CHECK_EQ(done.complete, false);
            CHECK(done.error == std::optional<std::string>(invalid));
        }
        const ResponseBundle streaming = parseResponseBundle(response, true);
        if (streaming.program != body || streaming.complete || streaming.error) {
            std::cout << "    case (streaming): " << c.label << "\n";
            CHECK_EQ(streaming.program, body);
            CHECK_EQ(streaming.complete, false);
            CHECK(streaming.error == noError);
        }
    }
}

TEST("response: rejects malformed script JSON: %j") {
    for (const char* section :
         {"]]>openui:scripts {invalid}\n[]\n", "]]>openui:scripts {\"count\":1}\n[{\"name\":\n"}) {
        const ResponseBundle b =
            parseResponseBundle("]]>openui:content\n" + program + section + "]]>openui:end", false);
        CHECK_EQ(b.program, body);
        CHECK_EQ(b.complete, false);
        CHECK(b.error == std::optional<std::string>(invalid));
    }
}

// ─── streaming and incomplete responses ───

TEST("response: keeps every partial chunk error-free and exposes the program progressively") {
    const std::string header = "]]>openui:content?name=Sales\n";
    const std::string response = header + program + scriptsSection("[" + script + "]") + "]]>openui:end";
    int failures = 0;
    for (std::size_t length = 1; length <= response.size() && failures < 3; ++length) {
        const ResponseBundle parsed = parseResponseBundle(response.substr(0, length), true);
        bool ok = !parsed.error;
        // A marker line, the end line included, is held back until its newline or the stream end.
        ok = ok && parsed.isBundle == (length >= header.size());
        if (parsed.isBundle) ok = ok && !parsed.complete;
        const std::size_t visible = length < header.size() ? 0 : std::min(program.size(), length - header.size());
        ok = ok && trimEnd(parsed.program) == trimEnd(program.substr(0, visible));
        if (!ok) {
            ++failures;
            CHECK(ok);
            std::cout << "    prefix length " << length << ": program " << json::quote(parsed.program) << "\n";
        }
    }
    const ResponseBundle done = parseResponseBundle(response, false);
    CHECK_EQ(done.complete, true);
    CHECK(done.error == noError);
}

TEST("response: holds back an unfinished header while streaming: %j") {
    for (const char* response : {"]]", "]]>openui:content?name=Sales"}) {
        const ResponseBundle b = parseResponseBundle(response, true);
        CHECK_EQ(b.program, std::string());
        CHECK(b.error == noError);
    }
}

TEST("response: reads a header without a body as an empty program") {
    const ResponseBundle b = parseResponseBundle("]]>openui:content?name=Sales", false);
    CHECK_EQ(b.program, std::string());
    CHECK_EQ(b.complete, true);
    CHECK(b.error == noError);
}

TEST("response: renders a stored message without an end line: %j") {
    for (const std::string& tail :
         {std::string(), scriptsSection("[" + script + "]"), std::string("]]>openui:unknown")}) {
        const std::string response = "]]>openui:content\n" + program + tail;
        const ResponseBundle b = parseResponseBundle(response, false);
        CHECK_EQ(b.program, tail.empty() ? program : body);
        CHECK_EQ(b.complete, true);
        CHECK(b.error == noError);
        // While streaming, the end line is what finishes a framed response.
        CHECK_EQ(parseResponseBundle(response, true).complete, false);
    }
}

TEST("response: rejects a scripts line without its JSON") {
    const ResponseBundle b = parseResponseBundle("]]>openui:content\n" + program + "]]>openui:scripts", false);
    CHECK_EQ(b.program, body);
    CHECK_EQ(b.complete, false);
    CHECK(b.error == std::optional<std::string>(invalid));
}

// ─── markers inside content ───

TEST("response: preserves literal markers and comments: %j") {
    for (const std::string& content : {
             std::string("root = Text(\"]]>openui:scripts\")\n"),
             std::string("root = Text(']]>openui:end')\n"),
             std::string(R"(root = Text("An escaped quote: \" and marker: ]]>openui:end"))") + "\n",
             std::string(R"(root = Text("A trailing backslash: \\"))") + "\n",
             std::string("// Ignore \"]]>openui:scripts\nroot = Text(\"Hello\")\n"),
             std::string("# Ignore ' ]]>openui:end\nroot = Text(\"Hello\")\n"),
         }) {
        const ResponseBundle plain = parseResponseBundle(content, false);
        CHECK_EQ(plain.program, content);
        CHECK_EQ(plain.isBundle, false);
        CHECK(plain.error == noError);
        const ResponseBundle framed = parseResponseBundle("]]>openui:content\n" + content + "]]>openui:end", false);
        CHECK_EQ(framed.program, trimEnd(content));
        CHECK_EQ(framed.complete, true);
        CHECK(framed.error == noError);
    }
}

TEST("response: does not treat marker text inside script code as the end of the payload") {
    Object s;
    s.set("name", "sales_total");
    s.set("code", R"(async () => "Escaped quote: \"; ]]>openui:end; ]]>openui:scripts")");
    const std::string values = json::stringify(makeArray({makeObject(std::move(s))}));
    const std::string response = "]]>openui:content\n" + program + scriptsSection(values) + "]]>openui:end";
    const ResponseBundle b = parseResponseBundle(response, false);
    CHECK_EQ(b.program, body);
    CHECK(b.scripts == Names{"sales_total"});
    CHECK_EQ(b.complete, true);
    CHECK(b.error == noError);
}

TEST("response: reads a content line that starts mid-line after a cut-off attempt") {
    const std::string header = "]]>openui:content?v=2";
    const std::string response = header + "\nroot = Text(\"Broken" + header + "\n" + program +
                                 scriptsSection("[" + script + "]") + "]]>openui:end";
    const ResponseBundle b = parseResponseBundle(response, false);
    CHECK_EQ(b.program, body);
    CHECK(b.scripts == Names{"sales_total"});
    CHECK_EQ(b.complete, true);
}

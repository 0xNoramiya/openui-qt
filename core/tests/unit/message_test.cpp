// SPDX-License-Identifier: MIT
// Port of lang-core __tests__/message.test.ts.
#include <string>

#include "openui/message.hpp"
#include "runtime_test_support.hpp"
#include "test.hpp"

using namespace openui;
using openui_test::J;
using openui_test::N;
using openui_test::S;

namespace {

std::string shape(const ParsedMessage& m) {
    Object o;
    o.set("content", m.content);
    o.set("context", m.context);
    o.set("attributes", makeObject(m.attributes));
    o.set("end", m.end);
    return S(makeObject(std::move(o)));
}

}  // namespace

TEST("message: round trips content, context, attributes, and end") {
    BuildMessageInput input;
    input.content = "root = Card([title])\ntitle = TextContent(\"a ]]>openui:end\")";
    input.context = J(R"([{"note": "rush"}])");
    input.attributes = J(R"({"library": "@acme/support@1.2.0", "note": "a b!"})").asObject();
    input.end = true;
    const std::string raw = buildMessage(input);
    // new URLSearchParams(input.attributes).toString()
    CHECK_EQ(raw.substr(0, raw.find('\n')),
             std::string("]]>openui:content?library=%40acme%2Fsupport%401.2.0&note=a+b%21"));
    Object want;
    want.set("content", input.content);
    want.set("context", input.context);
    want.set("attributes", makeObject(input.attributes));
    want.set("end", true);
    CHECK_EQ(shape(parseMessage(raw)), S(makeObject(want)));
    CHECK_EQ(parseMessage(raw + "\n").content, input.content);
}

TEST("message: keeps plain text byte for byte") {
    const std::string plain = "Hi\r\n```openui-lang\nroot = A()\n```\n";
    const ParsedMessage m = parseMessage(plain);
    CHECK_EQ(m.content, plain);
    CHECK(m.context.isNull());
    CHECK_EQ(m.end, false);
}

TEST("message: uses the last content and keeps non-JSON context as text") {
    const std::string raw =
        "]]>openui:content\nold\n]]>openui:context\n{}\n]]>openui:content?v=2\nnew\r\n]]>openui:context\n{\"a\":";
    // Outside the macro: MSVC's preprocessor misreads `\"` in a raw string inside a macro argument.
    const char* expected = R"({"content": "new", "context": "{\"a\":", "attributes": {"v": "2"}, "end": false})";
    CHECK_EQ(shape(parseMessage(raw)), N(expected));
}

TEST("message: holds back a marker line cut mid-stream") {
    const std::string raw = "]]>openui:content\nroot = A()\n]]>open";
    CHECK_EQ(parseMessage(raw, true).content, std::string("root = A()"));
    CHECK_EQ(parseMessage(raw).content, std::string("root = A()\n]]>open"));
}

TEST("message: reads a content line that starts mid-line after a cut-off attempt") {
    const std::string header = "]]>openui:content?v=2";
    const std::string raw = header + "\nroot = A(\"Broken" + header + "\nroot = B()\n]]>openui:end";
    const ParsedMessage m = parseMessage(raw);
    CHECK_EQ(m.content, std::string("root = B()"));
    CHECK_EQ(S(makeObject(m.attributes)), N(R"({"v": "2"})"));
    CHECK_EQ(m.end, true);
}

TEST("message: holds back a mid-line content line cut mid-stream") {
    const std::string raw = "]]>openui:content\nroot = A(\"Broken]]>openui:content?v=2\nroot = B()";
    const std::size_t header = raw.find("]]>", 3);
    // Chunks end inside the content line: `]]>`, `]]>openui:cont`, then the whole line.
    for (const std::size_t end : {header + 3, header + 14, raw.find("\nroot = B")})
        CHECK_EQ(parseMessage(raw.substr(0, end), true).content, std::string("root = A(\"Broken"));
    const ParsedMessage m = parseMessage(raw, true);
    CHECK_EQ(m.content, std::string("root = B()"));
    CHECK_EQ(S(makeObject(m.attributes)), N(R"({"v": "2"})"));
}

TEST("message: ignores an end line before the winning content") {
    const std::string raw = "]]>openui:context\n{\"$x\":1}\n]]>openui:end\n]]>openui:content\nroot = A()";
    const ParsedMessage m = parseMessage(raw);
    CHECK_EQ(m.content, std::string("root = A()"));
    CHECK(m.context.isNull());
    CHECK_EQ(m.end, false);
}

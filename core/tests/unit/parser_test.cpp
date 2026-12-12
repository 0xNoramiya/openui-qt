// SPDX-License-Identifier: MIT
// Port of lang-core src/parser/__tests__/parser.test.ts.
#include <functional>

#include "openui/json.hpp"
#include "openui/parser.hpp"
#include "parse_helpers.hpp"
#include "test.hpp"

using namespace openui;
using namespace openui_test;

namespace {

// Stack(children), Title(text), Table(columns, rows): the test ParamMap as a JSON Schema.
std::shared_ptr<const CompiledSchema> schema() {
    static const auto s = compileSchema(J(R"~({
      "$defs": {
        "Stack": { "properties": { "children": {} }, "required": ["children"] },
        "Title": { "properties": { "text": {} }, "required": ["text"] },
        "Table": { "properties": { "columns": {}, "rows": {} }, "required": ["columns", "rows"] }
      }
    })~"));
    return s;
}

ParseResultPtr parse(std::string_view input) {
    return Parser(schema()).parse(input);
}
std::vector<ValidationError> errors(std::string_view input) {
    return parse(input)->meta.errors;
}
std::vector<std::string> codes(std::string_view input) {
    return codesOf(*parse(input));
}

const Array& children(const ParseResult& r) {
    return r.root->props.get("children").asArray();
}

std::string textOf(const Value& el) {
    const Value& t = el.asElement().props.get("text");
    return t.isString() ? t.asString() : std::string("<not a string>");
}

}  // namespace

// ── unknown-component ──

TEST("parser: unknown-component: reports when component name is not in schema") {
    auto r = parse(R"~(root = DataTable("col"))~");
    CHECK_EQ(r->meta.errors.size(), std::size_t(1));
    CHECK_EQ(r->meta.errors[0].code, std::string("unknown-component"));
    CHECK_EQ(r->meta.errors[0].component, std::string("DataTable"));
}

TEST("parser: unknown-component: drops unknown component from tree (returns null)") {
    auto r = parse(R"~(root = DataTable("col"))~");
    CHECK(r->root == nullptr);
}

TEST("parser: unknown-component: reports all unknown components in a tree") {
    CHECK(has(codes("root = Stack([Ghost(\"a\")])\n"), "unknown-component"));
}

TEST("parser: unknown-component: does not report for known component names") {
    auto r = parse(R"~(root = Stack(["hello"]))~");
    CHECK(!has(codes(R"~(root = Stack(["hello"]))~"), "unknown-component"));
    CHECK_EQ(r->meta.errors.size(), std::size_t(0));
}

// ── excess-args ──

TEST("parser: excess-args: reports excess-args error but still renders with valid args") {
    auto r = parse(R"~(root = Title("hello", "extra"))~");
    CHECK(has(codesOf(*r), "excess-args"));
    CHECK(r->root != nullptr);
    if (r->root) CHECK_EQ(r->root->props.get("text").asString(), std::string("hello"));
}

TEST("parser: excess-args: excess-args message lists count") {
    auto errs = errors(R"~(root = Title("hello", "extra", "more"))~");
    auto it = std::find_if(errs.begin(), errs.end(), [](const auto& e) { return e.code == "excess-args"; });
    CHECK(it != errs.end());
    if (it != errs.end()) CHECK_CONTAINS(it->message, "2 excess dropped");
}

TEST("parser: excess-args: does not report when arg count matches param count") {
    CHECK(!has(codes(R"~(root = Title("hello"))~"), "excess-args"));
}

TEST("parser: excess-args: does not report when fewer args than params (handled by missing-required)") {
    CHECK(!has(codes("root = Table([], [])"), "excess-args"));
}

// ── unresolved references ──

TEST("parser: unresolved references: tracks unresolved refs in meta.unresolved (one-shot)") {
    CHECK(has(parse("root = Stack([tbl])")->meta.unresolved, "tbl"));
}

TEST("parser: unresolved references: does not produce errors for unresolved refs") {
    CHECK_EQ(parse("root = Stack([tbl])")->meta.errors.size(), std::size_t(0));
}

TEST("parser: unresolved references: clears unresolved when ref is defined") {
    CHECK_EQ(parse("root = Stack([tbl])\ntbl = Title(\"hello\")")->meta.unresolved.size(), std::size_t(0));
}

// ── unresolved references (streaming) ──

TEST("parser: unresolved references (streaming): tracks unresolved refs mid-stream without errors") {
    StreamParser sp(schema());
    auto mid = sp.push("root = Stack([tbl])\n");
    CHECK(has(mid->meta.unresolved, "tbl"));
    CHECK_EQ(mid->meta.errors.size(), std::size_t(0));
}

TEST("parser: unresolved references (streaming): resolves automatically when ref is defined in a later chunk") {
    StreamParser sp(schema());
    sp.push("root = Stack([tbl])\n");
    auto r = sp.push("tbl = Title(\"hello\")\n");
    CHECK_EQ(r->meta.unresolved.size(), std::size_t(0));
}

TEST("parser: unresolved references (streaming): keeps unresolved refs in meta.unresolved at end of stream") {
    StreamParser sp(schema());
    sp.push("root = Stack([tbl])\n");
    auto r = sp.result();
    CHECK(has(r->meta.unresolved, "tbl"));
    CHECK_EQ(r->meta.errors.size(), std::size_t(0));
}

// ── existing errors carry type and code ──

TEST("parser: existing errors carry type and code: missing-required has correct shape") {
    auto r = parse("root = Stack()");
    CHECK_EQ(r->meta.errors.size(), std::size_t(1));
    if (!r->meta.errors.empty()) {
        CHECK_EQ(r->meta.errors[0].code, std::string("missing-required"));
        CHECK_EQ(r->meta.errors[0].component, std::string("Stack"));
    }
}

TEST("parser: existing errors carry type and code: null-required has correct shape") {
    auto r = parse("root = Stack(null)");
    CHECK_EQ(r->meta.errors.size(), std::size_t(1));
    if (!r->meta.errors.empty()) {
        CHECK_EQ(r->meta.errors[0].code, std::string("null-required"));
        CHECK_EQ(r->meta.errors[0].component, std::string("Stack"));
    }
}

// ── array null-dropping ──

TEST("parser: array null-dropping: drops unresolved refs from children arrays") {
    auto r = parse("root = Stack([missing, t1])\nt1 = Title(\"ok\")");
    const Array& ch = children(*r);
    CHECK_EQ(ch.size(), std::size_t(1));
    if (ch.size() == 1) CHECK_EQ(ch[0].asElement().typeName, std::string("Title"));
}

TEST("parser: array null-dropping: drops invalid components (missing required props) from arrays") {
    auto r = parse("root = Stack([bad, good])\nbad = Title()\ngood = Title(\"ok\")");
    const Array& ch = children(*r);
    CHECK_EQ(ch.size(), std::size_t(1));
    if (ch.size() == 1) CHECK_EQ(textOf(ch[0]), std::string("ok"));
}

TEST("parser: array null-dropping: drops unknown components from arrays") {
    auto r = parse("root = Stack([u, t1])\nu = Ghost(\"x\")\nt1 = Title(\"ok\")");
    const Array& ch = children(*r);
    CHECK_EQ(ch.size(), std::size_t(1));
    if (ch.size() == 1) CHECK_EQ(ch[0].asElement().typeName, std::string("Title"));
}

TEST("parser: array null-dropping: preserves null literals in arrays") {
    auto r = parse("root = Stack([null, null])");
    CHECK_JSON(r->root->props.get("children"), "[null, null]");
}

TEST("parser: array null-dropping: streaming: unresolved refs fill in when defined later") {
    StreamParser sp(schema());
    auto p1 = sp.push("root = Stack([t1, t2])\nt1 = Title(\"first\")\n");
    CHECK_EQ(children(*p1).size(), std::size_t(1));
    auto p2 = sp.push("t2 = Title(\"second\")\n");
    CHECK_EQ(children(*p2).size(), std::size_t(2));
}

// ── orphaned statements ──

TEST("parser: orphaned statements: detects unreachable statements on complete parse") {
    auto r = parse("root = Stack([t1])\nt1 = Title(\"used\")\norphan = Title(\"unused\")");
    CHECK(has(r->meta.orphaned, "orphan"));
    CHECK(!has(r->meta.orphaned, "t1"));
    CHECK(!has(r->meta.orphaned, "root"));
}

TEST("parser: orphaned statements: no orphans when all statements are reachable") {
    auto r = parse("root = Stack([t1, t2])\nt1 = Title(\"a\")\nt2 = Title(\"b\")");
    CHECK_EQ(r->meta.orphaned.size(), std::size_t(0));
}

TEST("parser: orphaned statements: orphaned computed during streaming too") {
    StreamParser sp(schema());
    auto p1 = sp.push("root = Stack([t1])\nt1 = Title(\"a\")\norphan = Title(\"stray\")\n");
    CHECK(has(p1->meta.orphaned, "orphan"));
    CHECK(!has(p1->meta.orphaned, "t1"));
}

TEST("parser: orphaned statements: detects multiple orphaned statements") {
    auto r = parse("root = Stack([t1])\nt1 = Title(\"used\")\na = Title(\"x\")\nb = Title(\"y\")");
    CHECK(has(r->meta.orphaned, "a"));
    CHECK(has(r->meta.orphaned, "b"));
    CHECK_EQ(r->meta.orphaned.size(), std::size_t(2));
}

TEST("parser: orphaned statements: deeply nested refs are not orphaned") {
    auto r = parse("root = Stack([t1])\nt1 = Table([col], rows)\ncol = Title(\"Name\")\nrows = [[\"Alice\"]]");
    CHECK_EQ(r->meta.orphaned.size(), std::size_t(0));
}

// ── markdown fences and multiline comments in strings ──

namespace {
void checkTitle(std::string_view code, const std::string& expected) {
    auto r = parse(code);
    CHECK_EQ(r->meta.errors.size(), std::size_t(0));
    CHECK(r->root != nullptr);
    if (r->root) CHECK_EQ(r->root->props.get("text").asString(), expected);
}
}  // namespace

TEST("parser: markdown fences and multiline comments in strings: preserves js markdown fences inside strings") {
    checkTitle(R"~(root = Title("```js\nconsole.log(\"Hello World\");\n```"))~",
               "```js\nconsole.log(\"Hello World\");\n```");
}

TEST("parser: markdown fences and multiline comments in strings: preserves python fenced code blocks inside strings") {
    checkTitle(R"~(root = Title("```python\nprint('hi')\n```"))~", "```python\nprint('hi')\n```");
}

TEST("parser: markdown fences and multiline comments in strings: preserves // inside multiline strings") {
    checkTitle("root = Title(\"\nHello // World\nhttps://example.com/\n\")",
               "\nHello // World\nhttps://example.com/\n");
}

TEST("parser: markdown fences and multiline comments in strings: preserves # inside multiline strings") {
    checkTitle("root = Title(\"\nHello # World\nhttps://example.com/\n\")", "\nHello # World\nhttps://example.com/\n");
}

TEST(
    "parser: markdown fences and multiline comments in strings: does not treat apostrophes as string delimiters when "
    "stripping fences") {
    checkTitle("Here's the code:\n\n```js\nroot = Title(\"hello\")\n```", "hello");
}

// ── redefined statement IDs (parse vs stream) ──

namespace {
const char* const withNewline = "root = Stack([a])\na = Title(\"x\")\na = Title(\"y\")\n";
const char* const withoutNewline = "root = Stack([a])\na = Title(\"x\")\na = Title(\"y\")";

std::string titleText(const ParseResultPtr& r) {
    if (!r || !r->root) return "<no root>";
    const Value& ch = r->root->props.get("children");
    if (!ch.isArray() || ch.asArray().empty()) return "<no children>";
    return textOf(ch.asArray()[0]);
}

std::string pushAll(std::string_view text, const std::function<void(StreamParser&, std::string_view)>& write) {
    StreamParser sp(schema());
    write(sp, text);
    return titleText(sp.result());
}

void pushLines(StreamParser& sp, std::string_view text) {
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t nl = text.find('\n', start);
        std::size_t end = nl == std::string_view::npos ? text.size() : nl + 1;
        sp.push(text.substr(start, end - start));
        start = end;
    }
}

void pushChars(StreamParser& sp, std::string_view text) {
    for (char c : text) sp.push(std::string_view(&c, 1));
}
}  // namespace

TEST("parser: redefined statement IDs: parse() last-wins with and without a trailing newline") {
    CHECK_EQ(titleText(parse(withNewline)), std::string("y"));
    CHECK_EQ(titleText(parse(withoutNewline)), std::string("y"));
}

TEST("parser: redefined statement IDs: stream parser last-wins for a single push, matching parse()") {
    auto single = [](StreamParser& sp, std::string_view t) { sp.push(t); };
    CHECK_EQ(pushAll(withNewline, single), std::string("y"));
    CHECK_EQ(pushAll(withoutNewline, single), std::string("y"));
}

TEST("parser: redefined statement IDs: stream parser last-wins line-by-line and character-by-character") {
    CHECK_EQ(pushAll(withNewline, pushLines), std::string("y"));
    CHECK_EQ(pushAll(withNewline, pushChars), std::string("y"));
    CHECK_EQ(pushAll(withoutNewline, pushChars), std::string("y"));
}

TEST("parser: redefined statement IDs: stream parser last-wins across a two-chunk split") {
    CHECK_EQ(pushAll("",
                     [](StreamParser& sp, std::string_view) {
                         sp.push("root = Stack([a])\na = Title(\"x\")\n");
                         sp.push("a = Title(\"y\")\n");
                     }),
             std::string("y"));
    CHECK_EQ(pushAll("",
                     [](StreamParser& sp, std::string_view) {
                         sp.push("root = Stack([a])\na = Title(\"x\")\n");
                         sp.push("a = Title(\"y\")");
                     }),
             std::string("y"));
}

TEST("parser: redefined statement IDs: stream parser last-wins via set(), matching the renderer path") {
    StreamParser sp(schema());
    CHECK_EQ(titleText(sp.set(withoutNewline)), std::string("y"));
}

TEST("parser: redefined statement IDs: does not let an incomplete pending redefinition clobber a completed statement") {
    StreamParser sp(schema());
    sp.push("root = Stack([a])\na = Title(\"x\")\n");
    CHECK_EQ(titleText(sp.push("a = Title(\"y")), std::string("x"));
    CHECK_EQ(titleText(sp.push("\")\n")), std::string("y"));
}

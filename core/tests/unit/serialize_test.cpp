// SPDX-License-Identifier: MIT
// Port of lang-core src/parser/__tests__/serialize.test.ts.
#include <regex>

#include "openui/ast.hpp"
#include "openui/edit.hpp"
#include "openui/evaluator.hpp"
#include "openui/js.hpp"
#include "openui/json.hpp"
#include "openui/parser.hpp"
#include "parse_helpers.hpp"
#include "syntax.hpp"
#include "test.hpp"

using namespace openui;
using namespace openui_test;

namespace {

// The fake library's toJSONSchema(): Stack(children), Title(text), Table(columns, rows),
// Card(title, subtitle?).
std::shared_ptr<const CompiledSchema> library() {
    static const auto s = compileSchema(J(R"~({
      "$defs": {
        "Stack": { "properties": { "children": { "type": "array" } }, "required": ["children"] },
        "Title": { "properties": { "text": { "type": "string" } }, "required": ["text"] },
        "Table": {
          "properties": { "columns": { "type": "array" }, "rows": { "type": "array" } },
          "required": ["columns", "rows"]
        },
        "Card": {
          "properties": { "title": { "type": "string" }, "subtitle": { "type": "string" } },
          "required": ["title"]
        }
      }
    })~"));
    return s;
}

// The ParamMap the parse() calls use (no prop schemas).
std::shared_ptr<const CompiledSchema> schema() {
    static const auto s = compileSchema(J(R"~({
      "$defs": {
        "Stack": { "properties": { "children": {} }, "required": ["children"] },
        "Title": { "properties": { "text": {} }, "required": ["text"] },
        "Table": { "properties": { "columns": {}, "rows": {} }, "required": ["columns", "rows"] },
        "Card": { "properties": { "title": {}, "subtitle": {} }, "required": ["title"] }
      }
    })~"));
    return s;
}

ParseResultPtr parse(std::string_view input) {
    return Parser(schema()).parse(input);
}

ElementPtr el(std::string typeName, Object props, std::optional<std::string> statementId = std::nullopt,
              bool partial = false, std::optional<bool> hasDynamicProps = std::nullopt) {
    Element e;
    e.typeName = std::move(typeName);
    e.props = std::move(props);
    e.statementId = std::move(statementId);
    e.partial = partial;
    e.hasDynamicProps = hasDynamicProps;
    return makeElement(std::move(e));
}

std::string ser(const ElementPtr& node, const Object* state = nullptr) {
    return jsonToOpenUI(*node, *library(), state);
}

// ── AST builders (lang-core's { k: ... } node shapes) ──
AstPtr node(AstKind k, auto&& init) {
    auto n = std::make_shared<Ast>();
    n->k = k;
    init(*n);
    return n;
}
AstPtr stateRef(std::string n) {
    return node(AstKind::StateRef, [&](Ast& a) { a.name = n; });
}
AstPtr ref(std::string n) {
    return node(AstKind::Ref, [&](Ast& a) { a.name = n; });
}
AstPtr runtimeRef(std::string n, std::string refType) {
    return node(AstKind::RuntimeRef, [&](Ast& a) {
        a.name = n;
        a.refType = refType;
    });
}
AstPtr binOp(std::string op, AstPtr l, AstPtr r) {
    return node(AstKind::BinOp, [&](Ast& a) {
        a.op = op;
        a.a = l;
        a.b = r;
    });
}
AstPtr comp(std::string name, std::vector<AstPtr> args) {
    return node(AstKind::Comp, [&](Ast& a) {
        a.name = name;
        a.args = args;
    });
}
AstPtr arr(std::vector<AstPtr> els) {
    return node(AstKind::Arr, [&](Ast& a) { a.args = els; });
}

// stripDynamic(): the element's JSON form without `partial` / `hasDynamicProps`, recursively.
Value stripDynamic(const Value& v) {
    if (v.isArray()) {
        Array out;
        for (const auto& x : v.asArray()) out.push_back(stripDynamic(x));
        return makeArray(std::move(out));
    }
    if (v.isObject()) {
        const Object& o = v.asObject();
        const bool isEl = o.get("type").isString() && o.get("type").asString() == "element";
        Object out;
        for (const auto& [k, x] : o.entries()) {
            if (isEl && (k == "partial" || k == "hasDynamicProps")) continue;
            out.set(k, stripDynamic(x));
        }
        return makeObject(std::move(out));
    }
    return v;
}
Value stripped(const ElementPtr& e) {
    return stripDynamic(J(S(Value(e))));
}

void roundTrip(std::string_view input) {
    auto r1 = parse(input);
    CHECK(r1->root != nullptr);
    if (!r1->root) return;
    const std::string serialized = jsonToOpenUI(*r1->root, *library());
    auto r2 = parse(serialized);
    CHECK(r2->root != nullptr);
    if (!r2->root) return;
    const Value a = stripped(r2->root);
    const Value b = stripped(r1->root);
    if (!a.deepEquals(b)) fail(__FILE__, __LINE__, "round trip differs:\n      " + S(a) + "\n      " + S(b));
}

}  // namespace

TEST("serialize: jsonToOpenUI: writes @ before library functions and actions") {
    // Btn(label: any, action?: action()), function Upper(s: string), action Copy(t: string).
    auto lib = compileSchema(J(R"~({
      "properties": { "Btn": { "$ref": "#/$defs/Btn" } },
      "$defs": { "Btn": { "properties": { "label": {}, "action": {} }, "required": ["label"] } },
      "functions": {
        "Upper": { "description": "", "params": { "type": "object", "properties": { "s": { "type": "string" } }, "required": ["s"] } }
      },
      "actions": {
        "Copy": { "description": "", "params": { "type": "object", "properties": { "t": { "type": "string" } }, "required": ["t"] } }
      }
    })~"));
    const std::string src = R"~(root = Btn(@Upper($name), @Copy("x")))~";
    auto r = Parser(lib, "Btn").parse(src);
    CHECK(r->root != nullptr);
    if (r->root) CHECK_EQ(jsonToOpenUI(*r->root, *lib), src);
}

TEST("serialize: jsonToOpenUI: single component: serializes a simple component") {
    CHECK_EQ(ser(el("Title", {{"text", "Hello"}}, std::nullopt, false, false)),
             std::string(R"~(root = Title("Hello"))~"));
}

TEST("serialize: jsonToOpenUI: single component: uses statementId as root name") {
    CHECK_EQ(ser(el("Title", {{"text", "Hi"}}, "header")), std::string(R"~(header = Title("Hi"))~"));
}

TEST("serialize: jsonToOpenUI: nested components: extracts children with statementId as separate statements") {
    auto child = el("Title", {{"text", "Hello"}}, "header");
    auto root = el("Stack", {{"children", Array{Value(child)}}}, "root");
    const std::string result = ser(root);
    CHECK_CONTAINS(result, "root = Stack([header])");
    CHECK_CONTAINS(result, R"~(header = Title("Hello"))~");
}

TEST("serialize: jsonToOpenUI: nested components: inlines components without statementId") {
    auto child = el("Title", {{"text", "Inline"}});
    auto root = el("Stack", {{"children", Array{Value(child)}}});
    CHECK_EQ(ser(root), std::string(R"~(root = Stack([Title("Inline")]))~"));
}

// ── value types ──

TEST("serialize: jsonToOpenUI: value types: serializes strings with escaping") {
    // Outside the macro: MSVC's preprocessor misreads `\"` in a raw string inside a macro argument.
    const std::string expected = R"~(root = Title("Hello \"world\""))~";
    CHECK_EQ(ser(el("Title", {{"text", "Hello \"world\""}})), expected);
}

TEST("serialize: jsonToOpenUI: value types: serializes numbers") {
    const std::string r = ser(el("Table", {{"columns", J("[42]")}, {"rows", J("[[3.14]]")}}));
    CHECK_CONTAINS(r, "42");
    CHECK_CONTAINS(r, "3.14");
}

TEST("serialize: jsonToOpenUI: value types: serializes booleans") {
    const std::string r = ser(el("Table", {{"columns", J("[true]")}, {"rows", J("[[false]]")}}));
    CHECK_CONTAINS(r, "true");
    CHECK_CONTAINS(r, "false");
}

TEST("serialize: jsonToOpenUI: value types: serializes null") {
    CHECK_CONTAINS(ser(el("Table", {{"columns", J("[null]")}, {"rows", J("[[]]")}})), "null");
}

TEST("serialize: jsonToOpenUI: value types: serializes plain objects") {
    const std::string r = ser(el("Table", {{"columns", J(R"([{"name": "col1", "key": "id"}])")}, {"rows", J("[]")}}));
    CHECK_CONTAINS(r, R"~({name: "col1", key: "id"})~");
}

// ── positional arg ordering ──

TEST("serialize: jsonToOpenUI: positional arg ordering: maps props to positional args via ParamMap") {
    CHECK_EQ(ser(el("Table", {{"columns", J(R"(["A", "B"])")}, {"rows", J("[[1, 2]]")}})),
             std::string(R"~(root = Table(["A", "B"], [[1, 2]]))~"));
}

TEST("serialize: jsonToOpenUI: positional arg ordering: trims trailing optional args") {
    CHECK_EQ(ser(el("Card", {{"title", "Hello"}})), std::string(R"~(root = Card("Hello"))~"));
}

TEST("serialize: jsonToOpenUI: positional arg ordering: fills middle gaps with null") {
    CHECK_EQ(ser(el("Table", {{"rows", J("[[1, 2]]")}})), std::string("root = Table(null, [[1, 2]])"));
}

// ── AST nodes in dynamic props ──

TEST("serialize: jsonToOpenUI: AST nodes in dynamic props: serializes StateRef") {
    CHECK_EQ(ser(el("Title", {{"text", stateRef("$name")}}, std::nullopt, false, true)),
             std::string("root = Title($name)"));
}

TEST("serialize: jsonToOpenUI: AST nodes in dynamic props: serializes RuntimeRef") {
    CHECK_EQ(ser(el("Title", {{"text", runtimeRef("queryData", "query")}}, std::nullopt, false, true)),
             std::string("root = Title(queryData)"));
}

TEST("serialize: jsonToOpenUI: AST nodes in dynamic props: serializes BinOp with correct precedence") {
    auto text = binOp("*", binOp("+", stateRef("$a"), stateRef("$b")), stateRef("$c"));
    CHECK_EQ(ser(el("Title", {{"text", text}}, std::nullopt, false, true)),
             std::string("root = Title(($a + $b) * $c)"));
}

TEST("serialize: jsonToOpenUI: AST nodes in dynamic props: serializes Ternary") {
    auto text = node(AstKind::Ternary, [](Ast& a) {
        a.a = stateRef("$active");
        a.b = Ast::string("Yes");
        a.c = Ast::string("No");
    });
    CHECK_EQ(ser(el("Title", {{"text", text}}, std::nullopt, false, true)),
             std::string(R"~(root = Title($active ? "Yes" : "No"))~"));
}

TEST("serialize: jsonToOpenUI: AST nodes in dynamic props: serializes Member access") {
    auto text = node(AstKind::Member, [](Ast& a) {
        a.a = runtimeRef("data", "query");
        a.str = "name";
    });
    CHECK_EQ(ser(el("Title", {{"text", text}}, std::nullopt, false, true)), std::string("root = Title(data.name)"));
}

TEST("serialize: jsonToOpenUI: AST nodes in dynamic props: serializes Index access") {
    auto text = node(AstKind::Index, [](Ast& a) {
        a.a = runtimeRef("items", "query");
        a.b = Ast::number(0);
    });
    CHECK_EQ(ser(el("Title", {{"text", text}}, std::nullopt, false, true)), std::string("root = Title(items[0])"));
}

TEST("serialize: jsonToOpenUI: AST nodes in dynamic props: serializes UnaryOp") {
    auto text = node(AstKind::UnaryOp, [](Ast& a) {
        a.op = "!";
        a.a = stateRef("$flag");
    });
    CHECK_EQ(ser(el("Title", {{"text", text}}, std::nullopt, false, true)), std::string("root = Title(!$flag)"));
}

// ── builtins ──

TEST("serialize: jsonToOpenUI: builtins: serializes builtins with @ prefix") {
    auto text = comp("Count", {runtimeRef("items", "query")});
    CHECK_EQ(ser(el("Title", {{"text", text}}, std::nullopt, false, true)), std::string("root = Title(@Count(items))"));
}

TEST("serialize: jsonToOpenUI: builtins: serializes Action without @ prefix") {
    auto text = comp("Action", {arr({comp("Run", {ref("myQuery")})})});
    CHECK_CONTAINS(ser(el("Title", {{"text", text}}, std::nullopt, false, true)), "Action([@Run(myQuery)])");
}

// ── state declarations ──

TEST("serialize: jsonToOpenUI: state declarations: includes non-null state declarations") {
    const Object state{{"$count", 0}, {"$name", "default"}};
    const std::string r = ser(el("Title", {{"text", "Hi"}}), &state);
    CHECK_CONTAINS(r, "$count = 0");
    CHECK_CONTAINS(r, R"~($name = "default")~");
}

TEST("serialize: jsonToOpenUI: state declarations: omits null state declarations") {
    const Object state{{"$filter", nullptr}};
    CHECK(!contains(ser(el("Title", {{"text", "Hi"}}), &state), "$filter"));
}

// ── round-trip ──

TEST("serialize: jsonToOpenUI: round-trip: round-trips a simple component") {
    roundTrip(R"~(root = Title("Hello"))~");
}

TEST("serialize: jsonToOpenUI: round-trip: round-trips nested components") {
    roundTrip("root = Stack([header, tbl])\nheader = Title(\"Hi\")\ntbl = Table([\"A\", \"B\"], [[1, 2]])");
}

TEST("serialize: jsonToOpenUI: round-trip: round-trips with optional args") {
    roundTrip(R"~(root = Card("Main Title"))~");
}

// ── mergeStatements integration ──

TEST("serialize: jsonToOpenUI: mergeStatements integration: serialized output works as a merge patch") {
    const std::string existing = "root = Stack([header])\nheader = Title(\"Old\")";
    auto modifiedChild = el("Title", {{"text", "New"}}, "header");
    auto modifiedRoot = el("Stack", {{"children", Array{Value(modifiedChild)}}}, "root");
    const std::string patch = ser(modifiedRoot);
    const std::string merged = mergeStatements(existing, patch);
    CHECK_EQ(merged, std::string("root = Stack([header])\nheader = Title(\"New\")"));
    auto r = parse(merged);
    CHECK(r->root != nullptr);
    if (!r->root) return;
    CHECK_EQ(r->root->typeName, std::string("Stack"));
    const Value& children = r->root->props.get("children");
    CHECK(children.isArray() && !children.asArray().empty());
    if (children.isArray() && !children.asArray().empty())
        CHECK_JSON(Value(children.asArray()[0].asElement().props.get("text")), R"("New")");
}

// ── edge cases ──

TEST("serialize: jsonToOpenUI: edge cases: handles empty children array") {
    CHECK_EQ(ser(el("Stack", {{"children", Array{}}})), std::string("root = Stack([])"));
}

TEST("serialize: jsonToOpenUI: edge cases: handles partial nodes") {
    CHECK_EQ(ser(el("Title", {{"text", "Streaming"}}, std::nullopt, true)),
             std::string(R"~(root = Title("Streaming"))~"));
}

TEST("serialize: jsonToOpenUI: edge cases: handles duplicate statementIds without infinite loop") {
    auto child = el("Title", {{"text", "Same"}}, "shared");
    auto root = el("Stack", {{"children", Array{Value(child), Value(child)}}});
    const std::string r = ser(root);
    CHECK_CONTAINS(r, "Stack([shared, shared])");
    const std::regex re("shared = Title");
    const auto n = std::distance(std::sregex_iterator(r.begin(), r.end(), re), std::sregex_iterator());
    CHECK_EQ(n, std::ptrdiff_t(1));
}

TEST("json: surrogates are written as JSON.stringify writes the UTF-16 string") {
    // Lone halves are escaped; a high half followed by a low half is one character. (No raw
    // strings here: MSVC reads \u in them as a universal-character-name.)
    CHECK_EQ(json::quote("\xED\xA0\xBD"), std::string("\"\\ud83d\""));
    CHECK_EQ(json::quote("a\xED\xB8\x80"), std::string("\"a\\ude00\""));
    CHECK_EQ(json::quote("\xED\xA0\xBD\xED\xB8\x80"), std::string("\"\xF0\x9F\x98\x80\""));
    CHECK_EQ(json::quote("\xED\xB8\x80\xED\xA0\xBD"), std::string("\"\\ude00\\ud83d\""));  // low, then high
    // ED A0..BF not followed by a continuation byte is not a surrogate: its bytes are kept.
    CHECK_EQ(json::quote("\xED\xAD\xED\xBF\xED\x61"), std::string("\"\xED\xAD\xED\xBF\xED\x61\""));
}

TEST("json: what parses writes the same text when parsed and written again") {
    // Found by fuzzing: bytes that are not UTF-8 around two surrogate-like sequences.
    const std::string inputs[] = {
        "\"\xA4\xED\xED\xED\xED\xED\xED\xED\xED\xED\xED\xED\xAD\xED\xED\xBF\xED\x61\xFE\"",
        "\"\\ud83d\xED\xB8\x80\"",
        "\"\xED\xA0\xBD\\ude00\"",
        "\"\\ud83d\\ude00\\ud83d\"",
    };
    for (const auto& text : inputs) {
        const auto v = json::parse(text);
        CHECK(v.has_value());
        if (!v) continue;
        const std::string once = json::stringify(*v);
        const auto again = json::parse(once);
        CHECK(again.has_value());
        if (again) CHECK_EQ(json::stringify(*again), once);
    }
}

TEST("js: + joins the two halves of a surrogate pair, as JavaScript strings do") {
    EvaluationContext ctx;
    ctx.getState = [](const std::string&) { return Value(); };
    ctx.resolveRef = [](const std::string&) { return Value(nullptr); };
    const auto eval = [&](const std::string& src) {
        return evaluate(detail::parseExpression(detail::tokenize(src)), ctx);
    };
    const Value joined = eval("\"\xF0\x9F\x98\x80\"[0] + \"\xF0\x9F\x98\x80\"[1]");
    CHECK(joined.isString());
    if (joined.isString()) CHECK_EQ(joined.asString(), std::string("\xF0\x9F\x98\x80"));
    CHECK(js::looseEquals(joined, Value(std::string("\xF0\x9F\x98\x80"))));
    std::string s = "x\xED\xA0\xBD";
    js::concat(s, "\xED\xB8\x80y");
    CHECK_EQ(s, std::string("x\xF0\x9F\x98\x80y"));
    s = "\xED\xB8\x80";  // a low half then a high half stay two halves
    js::concat(s, "\xED\xA0\xBD");
    CHECK_EQ(s, std::string("\xED\xB8\x80\xED\xA0\xBD"));
}

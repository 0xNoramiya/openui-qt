// SPDX-License-Identifier: MIT
// Programs whose statements reference each other repeatedly describe trees exponentially larger
// than their text. These tests pin the limits that keep such programs bounded (docs/SPEC_NOTES.md
// D16, D17) and check that the cheaper traversals give the same answers as the plain ones. Each
// shape here hung or exhausted memory before (found by fuzzing).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include "materialize.hpp"
#include "openui/ast.hpp"
#include "openui/evaluator.hpp"
#include "openui/json.hpp"
#include "openui/parser.hpp"
#include "parse_helpers.hpp"
#include "test.hpp"

using namespace openui;
using namespace openui_test;

namespace {

std::shared_ptr<const CompiledSchema> schema() {
    static const auto s = compileSchema(J(R"~({
      "$defs": {
        "Stack": { "properties": { "children": {} }, "required": ["children"] },
        "Title": { "properties": { "text": {} }, "required": ["text"] }
      }
    })~"));
    return s;
}

ParseResultPtr parse(std::string_view input) {
    return Parser(schema(), "Stack").parse(input);
}

std::size_t countCode(const ParseResult& r, const std::string& code) {
    std::size_t n = 0;
    for (const auto& e : r.meta.errors) n += e.code == code ? 1 : 0;
    return n;
}

/// `x0 = <fmt with x1>`, …, `x{depth-1} = <fmt with x{depth}>`, then `x{depth} = leaf`.
std::string chain(int depth, const std::string& before, const std::string& between, const std::string& after,
                  const std::string& leaf, const std::string& root) {
    std::string out = root + "\n";
    for (int i = 0; i < depth; ++i) {
        const std::string next = "x" + std::to_string(i + 1);
        out += "x" + std::to_string(i) + " = " + before + next + between + next + after + "\n";
    }
    out += "x" + std::to_string(depth) + " = " + leaf + "\n";
    return out;
}

/// An array whose two members are the same array, `depth` times: 2^depth leaves, depth+1 arrays.
Value doubling(int depth, const Value& leaf) {
    Value v = leaf;
    for (int i = 0; i < depth; ++i) v = makeArray({v, v});
    return v;
}

EvaluationContext plainContext() {
    EvaluationContext ctx;
    ctx.getState = [](const std::string&) { return Value(nullptr); };
    ctx.resolveRef = [](const std::string&) { return Value(); };
    return ctx;
}

SchemaContext plainSchema() {
    SchemaContext sc;
    sc.isReactive = [](const std::string&, const std::string&) { return false; };
    return sc;
}

}  // namespace

// ── D16: shared nodes are visited, printed and compared once ──

TEST("limits: walkAst visits a shared node once, in first-visit order") {
    auto leaf = std::make_shared<Ast>();
    leaf->k = AstKind::StateRef;
    leaf->name = "s";
    auto arr = std::make_shared<Ast>();
    arr->k = AstKind::Arr;
    arr->args = {leaf, leaf};
    auto comp = std::make_shared<Ast>();
    comp->k = AstKind::Comp;
    comp->name = "Stack";
    comp->args = {arr};
    comp->mappedProps = {{"children", arr}};
    comp->hasMapped = true;
    std::vector<const Ast*> seen;
    walkAst(*comp, [&](const Ast& n) { seen.push_back(&n); });
    CHECK_EQ(seen.size(), std::size_t(3));
    if (seen.size() == 3) {
        CHECK(seen[0] == comp.get());
        CHECK(seen[1] == arr.get());
        CHECK(seen[2] == leaf.get());
    }
}

TEST("limits: an expression root nested 60 deep parses (its paths double per level)") {
    // `-Stack(…)` cannot be an element, so the materialized expression is kept, and in it each
    // catalog call's mappedProps share its args.
    std::string text = "root = -Stack([";
    for (int i = 0; i < 60; ++i) text += "Stack([";
    text += "Title(\"a\")";
    for (int i = 0; i < 60; ++i) text += "])";
    text += "])\n";
    auto r = parse(text);
    CHECK(r->root == nullptr);
    CHECK(r->rootExpression != nullptr);
}

TEST("limits: json::write streams a shared tree and stops at maxBytes") {
    const Value small = doubling(3, Value("ab"));
    std::ostringstream exact;
    CHECK(json::write(exact, small));
    CHECK_EQ(exact.str(), json::stringify(small));

    const Value huge = doubling(60, Value("ab"));  // 2^60 leaves, 61 arrays
    std::ostringstream out;
    json::StringifyOptions o;
    o.maxBytes = 1 << 20;
    CHECK(!json::write(out, huge, o));
    CHECK(out.str().size() <= (std::size_t{1} << 20) + (std::size_t{1} << 16));
}

TEST("limits: samePrintedForm answers like comparing stringify") {
    auto ast = [](double n) {
        auto a = std::make_shared<Ast>();
        a->k = AstKind::BinOp;
        a->op = "+";
        a->a = Ast::number(n);
        a->b = Ast::string("x");
        return Value(AstPtr(a));
    };
    Object ab;
    ab.set("a", 1.0);
    ab.set("b", 2.0);
    Object ba;
    ba.set("b", 2.0);
    ba.set("a", 1.0);
    Object withUndefined = ab;
    withUndefined.set("c", Value());
    Element el;
    el.typeName = "Title";
    el.props.set("text", "hi");
    Element other = el;
    other.statementId = "t";
    const std::vector<std::pair<Value, Value>> pairs = {
        {Value(0.0), Value(-0.0)},
        {Value(std::nan("")), Value(nullptr)},
        {Value(1.0), Value(2.0)},
        {Value("a"), Value("a")},
        {Value("a"), Value("b")},
        {makeObject(ab), makeObject(ba)},
        {makeObject(ab), makeObject(withUndefined)},
        {makeArray({Value(), Value(1.0)}), makeArray({Value(nullptr), Value(1.0)})},
        {Value(makeElement(el)), Value(makeElement(el))},
        {Value(makeElement(el)), Value(makeElement(other))},
        {ast(1), ast(1)},
        {ast(1), ast(2)},
        {Value(), Value(nullptr)},
        {Value(), Value()},
    };
    for (const auto& [a, b] : pairs) CHECK_EQ(json::samePrintedForm(a, b), json::stringify(a) == json::stringify(b));
}

TEST("limits: samePrintedForm compares shared trees without expanding them") {
    CHECK(json::samePrintedForm(doubling(60, Value("ab")), doubling(60, Value("ab"))));
    CHECK(!json::samePrintedForm(doubling(60, Value("ab")), doubling(60, Value("ac"))));
    CHECK(!json::samePrintedForm(doubling(60, Value("ab")), doubling(59, Value("ab"))));
}

// ── D17: budgets where a program can multiply work ──

TEST("limits: valueWeight counts a shared part each time it appears") {
    CHECK_EQ(valueWeight(Value(1.0)), std::size_t(1));
    CHECK_EQ(valueWeight(Value(std::string(32, 'x'))), std::size_t(3));
    CHECK_EQ(valueWeight(doubling(10, Value(1.0))), std::size_t(2047));  // w(n) = 1 + 2 w(n-1)
    Object o;
    o.set("k", Value(1.0));
    CHECK_EQ(valueWeight(makeObject(o)), std::size_t(3));  // itself, the key, the member
    Element e;
    e.typeName = "Title";
    e.props.set("text", Value(1.0));
    CHECK_EQ(valueWeight(Value(makeElement(e))), std::size_t(4));
    CHECK_EQ(valueWeight(doubling(80, Value(1.0))), SIZE_MAX);  // saturates
}

TEST("limits: a moderate fan-out materializes in full, with no issue") {
    auto r = parse(chain(10, "Stack([", ", ", "])", "Title(\"leaf\")", "root = Stack([x0])"));
    CHECK_EQ(countCode(*r, "program-too-large"), std::size_t(0));
    CHECK(r->root != nullptr);
    if (r->root) CHECK(valueWeight(Value(r->root)) > 1024);
}

TEST("limits: a fan-out past the budget stops with one program-too-large issue") {
    auto r = parse(chain(40, "Stack([", ", ", "])", "Title(\"leaf\")", "root = Stack([x0])"));
    CHECK_EQ(countCode(*r, "program-too-large"), std::size_t(1));
    CHECK(r->root != nullptr);
}

TEST("limits: streaming a fan-out stays bounded while its last statement is missing") {
    // While x40 is undefined nothing below the root can be memoized (lang-core's rule), so each
    // chunk re-materializes every path.
    const std::string text = chain(40, "[", ", ", "]", "1", "root = Stack([Title(\"n\" + @Count(x0))])");
    StreamParser sp(schema(), "Stack");
    for (std::size_t i = 0; i < text.size(); i += 40) sp.push(text.substr(i, 40));
    auto r = sp.result(true);
    CHECK(r != nullptr);
}

TEST("limits: nested @Each past maxSteps stops with one evaluation-too-large error") {
    std::string text = "root = Stack(";
    for (int i = 0; i < 12; ++i) text += "@Each([1, 2, 3, 4], \"v" + std::to_string(i) + "\", ";
    text += "Title(\"x\")";
    for (int i = 0; i < 12; ++i) text += ")";
    text += ")\n";
    auto r = parse(text);  // 4^12 titles, from a few dozen nodes
    CHECK_EQ(countCode(*r, "program-too-large"), std::size_t(0));
    std::vector<OpenUIError> errors;
    evaluateRoot(*r, plainContext(), plainSchema(), &errors);
    std::size_t tooLarge = 0;
    for (const auto& e : errors) tooLarge += e.code == "evaluation-too-large" ? 1 : 0;
    CHECK_EQ(tooLarge, std::size_t(1));
}

TEST("limits: a string past maxWeight is refused before it is built") {
    auto r = parse("$s = \"\"\nroot = Stack([Title($s + $s)])");
    EvaluationContext ctx = plainContext();
    ctx.getState = [](const std::string&) { return Value(std::string(1000, 'a')); };
    ctx.maxWeight = 100;  // 1600 bytes
    std::vector<OpenUIError> errors;
    auto root = evaluateRoot(*r, ctx, plainSchema(), &errors);
    bool reported = false;
    for (const auto& e : errors) reported = reported || e.code == "evaluation-too-large";
    CHECK(reported);
    ctx.maxWeight = 200;  // 3200 bytes: fits
    errors.clear();
    root = evaluateRoot(*r, ctx, plainSchema(), &errors);
    CHECK(errors.empty());
}

TEST("limits: evaluate() outside evaluateRoot has its own budget") {
    auto r = parse(chain(30, "", " + ", "", "\"ab\"", "root = Stack([Title(x0)])"));
    EvaluationContext ctx = plainContext();
    ctx.maxSteps = 1000;
    // The materialized title text is the shared x0 expression: 2^31 nodes along its paths.
    const Value text = r->root ? r->root->props.get("text") : Value();
    if (text.isAst()) {
        bool threw = false;
        try {
            (void)evaluate(text.asAst(), ctx);
        } catch (const EvaluationTooLarge&) {
            threw = true;
        }
        CHECK(threw);
    }
}

// ── The memo (materialize.hpp, D17) ─────────────────────────────────────────────────────────

namespace {

/// Parses with lang-core's memo alone while this lives (MatCtx::referenceMemo).
struct ReferenceMemo {
    ReferenceMemo() { detail::tReferenceMemo = true; }
    ~ReferenceMemo() { detail::tReferenceMemo = false; }
};

bool withinBudget(const ParseResult& r) {
    return countCode(r, "program-too-large") == 0;
}

/// Every prefix of `text` (each `step` bytes, and the whole), streamed and parsed in one go,
/// comes out the same with the full memo as with lang-core's alone. Returns how many prefixes
/// were compared (all of them stay within the budget here).
std::size_t sameAsReference(const std::string& text, std::size_t step = 1) {
    StreamParser full(schema(), "Stack"), reference(schema(), "Stack");
    std::size_t compared = 0;
    for (std::size_t end = std::min(step, text.size());; end = std::min(end + step, text.size())) {
        const std::string_view prefix = std::string_view(text).substr(0, end);
        const auto a = full.set(prefix);
        const auto b = [&] {
            ReferenceMemo ref;
            return reference.set(prefix);
        }();
        CHECK(withinBudget(*b));
        CHECK(json::samePrintedForm(toValue(*a), toValue(*b)));
        const auto c = parse(prefix);
        const auto d = [&] {
            ReferenceMemo ref;
            return parse(prefix);
        }();
        CHECK(json::samePrintedForm(toValue(*c), toValue(*d)));
        ++compared;
        if (end == text.size()) break;
    }
    return compared;
}

}  // namespace

// While streaming, the newest statement refers to one not here yet: lang-core materializes the
// statements above it again at every use, reporting the missing name each time. The memo keeps
// them with what they reported.
TEST("memo: a streamed chain of shared references matches lang-core's memo at every prefix") {
    CHECK(sameAsReference(chain(10, "", " + ", "", "\"ab\"", "root = Stack([Title(x0)])")) > 100);
}

// Typing `x10` passes through `x1`, an earlier statement that reaches this one: a cycle, whose
// result depends on which statements enclose it.
TEST("memo: references that form a cycle for a moment, and for good, match lang-core's memo") {
    sameAsReference(chain(10, "[", ", ", "]", "x3", "root = Stack(x0)"));
    sameAsReference("root = Stack([a, b, a])\na = [b, c, b]\nb = [c, a, c]\nc = [Title(\"t\"), d]\nd = [c]\n");
}

// Issues found inside a statement that is materialized again are reported again; inside one
// that resolved fully, once (a hit reports nothing), as in lang-core.
TEST("memo: issues are reported once per materialization, as with lang-core's memo") {
    sameAsReference(chain(8, "[Title(null), ", ", ", "]", "[]", "root = Stack(x0)"));
    sameAsReference(chain(8, "[e, ", ", ", "]", "[]", "e = Title(null)\nroot = Stack(x0)"));
    const auto r = parse(chain(3, "[Title(null), ", ", ", "]", "[]", "root = Stack(x0)") + "x3 = [missing]\n");
    const auto ref = [&] {
        ReferenceMemo m;
        return parse(chain(3, "[Title(null), ", ", ", "]", "[]", "root = Stack(x0)") + "x3 = [missing]\n");
    }();
    // x3 is used 8 times, x2 4, x1 2, x0 once: 15 Title(null) and 8 `missing`, each time.
    CHECK_EQ(countCode(*r, "null-required"), countCode(*ref, "null-required"));
    CHECK_EQ(r->meta.unresolved.size(), 8u);
    CHECK_EQ(ref->meta.unresolved.size(), 8u);
}

TEST("limits: printsWithin decides against the text's length without keeping it") {
    const Value v = doubling(30, Value("abcdefgh"));  // 2^30 strings: about 11 GiB of text
    CHECK(!json::printsWithin(v, std::size_t{1} << 20));
    const Value small = doubling(3, Value("ab"));
    const std::size_t n = json::stringify(small).size();
    CHECK(json::printsWithin(small, n));
    CHECK(!json::printsWithin(small, n - 1));
}

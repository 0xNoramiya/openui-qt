// SPDX-License-Identifier: MIT
// Port of lang-core runtime/__tests__/functions.test.ts. The Zod library is written as its JSON
// Schema by hand; the function implementations go into a FunctionMap.
#include <cstdio>
#include <string>
#include <vector>

#include "openui/evaluator.hpp"
#include "openui/js.hpp"
#include "openui/parser.hpp"
#include "openui/prompt.hpp"
#include "runtime_test_support.hpp"
#include "syntax.hpp"
#include "test.hpp"

using namespace openui;
using openui_test::J;
using openui_test::N;
using openui_test::S;

namespace {

const char* SCHEMA = R"({
  "properties": { "Text": { "$ref": "#/$defs/Text" } },
  "$defs": {
    "Text": { "type": "object", "description": "Shows a value", "properties": { "value": {} } }
  },
  "functions": {
    "Percent": {
      "description": "Formats part / total as a percentage",
      "params": {
        "type": "object",
        "properties": { "part": { "type": "number" }, "total": { "type": "number", "default": 100 } },
        "required": ["part", "total"]
      },
      "returns": { "type": "string" }
    },
    "Sum2": {
      "description": "Sums numbers, with an optional label",
      "params": {
        "type": "object",
        "properties": { "numbers": { "type": "array", "items": { "type": "number" } }, "label": { "type": "string" } },
        "required": ["numbers"]
      }
    }
  }
})";

const Value& schemaJson() {
    static const Value v = J(SCHEMA);
    return v;
}

std::shared_ptr<const CompiledSchema> compiled() {
    static const auto c = compileSchema(schemaJson());
    return c;
}

/// JavaScript `a + b`.
Value jsAdd(const Value& a, const Value& b) {
    if (a.isNumber() && b.isNumber()) return a.asNumber() + b.asNumber();
    return js::toString(a) + js::toString(b);
}

const FunctionMap& functions() {
    static const FunctionMap m = [] {
        FunctionMap f;
        const Value fns = schemaJson().asObject().get("functions");
        f["Percent"] = RuntimeFunction{fns.asObject().get("Percent"), [](const Object& a) -> Value {
                                           const double v =
                                               js::toNumber(a.get("part")) / js::toNumber(a.get("total")) * 100;
                                           char buf[64];
                                           std::snprintf(buf, sizeof buf, "%.1f", v);  // toFixed(1)
                                           return std::string(buf) + "%";
                                       }};
        f["Sum2"] =
            RuntimeFunction{fns.asObject().get("Sum2"), [](const Object& a) -> Value {
                                Value sum = 0;
                                const Value numbers = a.get("numbers");
                                for (const auto& n : numbers.asArray()) sum = jsAdd(sum, n);
                                const Value label = a.get("label");
                                return (label.isNullish() ? std::string() : js::toString(label)) + js::toString(sum);
                            }};
        return f;
    }();
    return m;
}

struct Run {
    Value value;
    std::vector<std::string> errors;
    std::vector<std::string> parseErrors;
};

Run evalRoot(const ElementPtr& root, const Object& state = {}) {
    Run r;
    std::vector<OpenUIError> errors;
    EvaluationContext ctx;
    ctx.getState = [&state](const std::string& n) { return state.get(n); };
    ctx.resolveRef = [](const std::string&) { return Value(); };
    ctx.functions = &functions();
    SchemaContext sc{[](const std::string&, const std::string&) { return false; }};
    const ElementPtr evaluated = evaluateElementProps(root, ctx, sc, &errors);
    r.value = evaluated->props.get("value");
    for (const auto& e : errors) r.errors.push_back(e.message);
    return r;
}

Run run(const std::string& source, const Object& state = {}) {
    const auto result = Parser(compiled(), "Text").parse("root = Text(" + source + ")");
    Run r = evalRoot(result->root, state);
    for (const auto& e : result->meta.errors) r.parseErrors.push_back(e.code);
    return r;
}

using Strings = std::vector<std::string>;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

Value spec(bool withFunctions) {
    Value s = J(R"J({
      "root": "Text",
      "components": { "Text": { "signature": "Text(value: any)", "description": "Shows a value" } },
      "functions": {
        "Percent": { "signature": "Percent(part: number, total?: number) → string", "description": "Formats part / total as a percentage" },
        "Sum2": { "signature": "Sum2(numbers: number[], label?: string)", "description": "Sums numbers, with an optional label" }
      }
    })J");
    if (withFunctions) return s;
    Object o = s.asObject();
    o.erase("functions");
    return makeObject(std::move(o));
}

Value withOptions(const Value& base, const char* options) {
    Object o = base.asObject();
    const Value opts = J(options);
    for (const auto& [k, v] : opts.asObject().entries()) o.set(k, v);
    return makeObject(std::move(o));
}

}  // namespace

TEST("functions: are described in toSpec and toJSONSchema") {
    // lib.toSpec() is Zod-side; the C++ counterpart derives the signature from the params schema
    // (without the `→ returns` suffix, which toSpec adds).
    const Value percent = schemaJson().asObject().get("functions").asObject().get("Percent");
    const Value params = percent.asObject().get("params");
    CHECK_EQ(callSignatureFromSchema("Percent", params), std::string("Percent(part: number, total?: number)"));
    const Value props = params.asObject().get("properties");
    CHECK(props.asObject().keys() == (Strings{"part", "total"}));
}

TEST("functions: map args by name, validate literals at parse time, apply defaults") {
    Run r = run("@Percent(1, 4)");
    CHECK_EQ(S(r.value), N(R"("25.0%")"));
    CHECK(r.errors.empty());
    CHECK(r.parseErrors.empty());
    CHECK_EQ(S(run("@Percent(25)").value), N(R"("25.0%")"));
    r = run(R"(@Percent("1", 4))");
    CHECK(r.value.isNull());
    CHECK(r.parseErrors == Strings{"type-mismatch"});
    r = run("@Sum2([1, 2], 3, 4)");
    CHECK_EQ(S(r.value), N(R"("3")"));
    CHECK(r.parseErrors == (Strings{"excess-args", "type-mismatch"}));
    CHECK_EQ(S(run("@Sum2([1], null)").value), N(R"("1")"));
}

TEST("functions: validate literal args in Query and Mutation statements at parse time") {
    const auto result = Parser(compiled(), "Text")
                            .parse(
                                "root = Text(\"a\")\nq = Query(\"save\", { p: @Sum2([@Percent(\"bad\")]), n: "
                                "@Percent(3) })\nm = Mutation(\"save\", { p: "
                                "@Percent(\"bad\") })");
    std::vector<std::string> got;
    for (const auto& e : result->meta.errors) got.push_back(e.code + "@" + e.statementId.value_or("?"));
    CHECK(got == (Strings{"type-mismatch@q", "type-mismatch@m"}));
}

TEST("functions: validate dynamic args at runtime without touching the data") {
    Object state;
    state.set("$n", J(R"([1, "x", 2])"));
    const Value before = state.get("$n");
    Run r = run("@Sum2($n)", state);
    CHECK_EQ(S(r.value), N(R"("3")"));
    CHECK(r.parseErrors.empty());
    CHECK_EQ(S(state.get("$n")), N(R"([1, "x", 2])"));
    CHECK(state.get("$n").strictEquals(before));
    Object p;
    p.set("$p", "1");
    CHECK(run("@Percent($p)", p).errors ==
          Strings{"Evaluating prop \"value\" on Text failed: @Percent: field \"/part\" expects number but got string"});
    // A required arg not set yet (or a query still loading) gives null without an error
    r = run("@Percent($p)");
    CHECK(r.value.isNull());
    CHECK(r.errors.empty());
}

TEST("functions: run on every streamed chunk") {
    StreamParser stream(compiled(), "Text");
    CHECK_EQ(S(evalRoot(stream.push("root = Text(@Percent(1")->root).value), N(R"("1.0%")"));
    CHECK_EQ(S(evalRoot(stream.push("2, 4))")->root).value), N(R"("300.0%")"));
}

TEST("functions: take positional args from an AST made by parseExpression() alone") {
    EvaluationContext ctx;
    ctx.getState = [](const std::string&) { return Value(); };
    ctx.resolveRef = [](const std::string&) { return Value(nullptr); };
    ctx.functions = &functions();
    auto evalSource = [&](const std::string& src) {
        return evaluate(detail::parseExpression(detail::tokenize(src)), ctx);
    };
    CHECK_EQ(S(evalSource("@Sum([1, 2, 3])")), N("6"));
    const Value plan = evalSource("@ToAssistant(\"hi\")");
    CHECK(plan.isPlan());
    if (plan.isPlan()) {
        CHECK_EQ(plan.asPlan().steps.size(), std::size_t(1));
        if (!plan.asPlan().steps.empty()) CHECK_EQ(plan.asPlan().steps[0]->message, std::string("hi"));
    }
    CHECK_EQ(S(evalSource("@Percent(1, 4)")), N(R"("25.0%")"));
}

TEST("functions: are listed in the prompt with the generated built-in lines") {
    const std::string line = "@Percent(part: number, total?: number) → string — Formats part / total";
    CHECK(contains(generatePrompt(withOptions(spec(true), R"({"toolCalls": true})")),
                   "@Sum(numbers: number[]) → number — Sum of numeric array"));
    CHECK(contains(generatePrompt(spec(true)), "## Built-in Functions\n\n" + line));
    CHECK(!contains(generatePrompt(withOptions(spec(false), R"({"toolCalls": true})")), "@Percent"));
    CHECK(!contains(generatePrompt(withOptions(spec(false), R"({"toolCalls": true, "builtinFunctions": false})")),
                    "## Built-in Functions"));
}

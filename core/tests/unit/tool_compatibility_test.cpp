// SPDX-License-Identifier: MIT
// Port of lang-core src/parser/__tests__/toolCompatibility.test.ts. The Zod library is written
// out as the JSON Schema `createLibrary(...).toJSONSchema()` produces for it.
#include "openui/evaluator.hpp"
#include "openui/js.hpp"
#include "openui/json.hpp"
#include "openui/parser.hpp"
#include "parse_helpers.hpp"
#include "test.hpp"

using namespace openui;
using namespace openui_test;

namespace {

// Text(value: any); Format(value: number, label: string = "default") returns string.
const Value& librarySchema() {
    static const Value s = J(R"~({
      "properties": { "Text": { "$ref": "#/$defs/Text" } },
      "$defs": { "Text": { "type": "object", "properties": { "value": {} }, "description": "Shows a value" } },
      "functions": {
        "Format": {
          "description": "Formats a value",
          "params": {
            "type": "object",
            "properties": { "value": { "type": "number" }, "label": { "type": "string", "default": "default" } },
            "required": ["value", "label"]
          },
          "returns": { "type": "string" }
        }
      }
    })~");
    return s;
}

// Text only, no functions.
const Value& textOnlySchema() {
    static const Value s = J(R"~({
      "properties": { "Text": { "$ref": "#/$defs/Text" } },
      "$defs": { "Text": { "type": "object", "properties": { "value": {} }, "description": "Shows a value" } }
    })~");
    return s;
}

struct Case {
    const char* expression;
    const char* expected;  // JSON
    std::vector<std::string> codes;
};

const std::vector<Case>& cases() {
    static const std::vector<Case> c = {
        {"@Format(25)", R"("25:default")", {}},
        {"@Format(25, null)", R"("25:default")", {}},
        {R"~(@Format(25, "label"))~", R"("25:label")", {}},
        {"@Format(25, 10)", R"("25:default")", {"type-mismatch"}},
        {R"~(@Format("bad"))~", "null", {"type-mismatch"}},
        {"@Format()", "null", {"missing-required"}},
        {"@Format(null)", "null", {"null-required"}},
        {R"~(@Format(25, "label", 3))~", R"("25:label")", {"excess-args"}},
        {"@Format($n)", R"("2:default")", {}},
        {"@Each([1, 2], x, @Format(x))", R"(["1:default", "2:default"])", {}},
        {"@Each([1, 2], x, @Each([3, 4], y, x + y))", "[[4, 5], [5, 6]]", {}},
        {"false ? @Format(99) : 42", "42", {}},
    };
    return c;
}

const char* const kinds[] = {"Query", "Mutation"};

AstPtr jobArgs(const ParseResult& r) {
    for (const auto& q : r.queryStatements) return q.argsAst;
    for (const auto& m : r.mutationStatements) return m.argsAst;
    return nullptr;
}

}  // namespace

TEST("toolCompatibility: {Query,Mutation} expression compatibility: preserves <expression> (12 cases)") {
    for (const std::string kind : kinds) {
        for (const auto& c : cases()) {
            int calls = 0;
            const std::string where = kind + " " + c.expression;
            auto r =
                Parser(compileSchema(librarySchema()), "Text")
                    .parse("root = Text(\"Healthy\")\njob = " + kind + "(\"save\", {value: " + c.expression + "})");
            // Normalization validates and names expressions; it must not run library functions.
            CHECK_EQ(calls, 0);
            if (codesOf(*r) != c.codes) fail(__FILE__, __LINE__, "codes differ for " + where);
            for (const auto& e : r->meta.errors)
                if (e.statementId != std::optional<std::string>("job"))
                    fail(__FILE__, __LINE__, "statementId for " + where);
            const AstPtr args = jobArgs(*r);
            if (!args) {
                fail(__FILE__, __LINE__, "no job for " + where);
                continue;
            }
            FunctionMap functions;
            functions["Format"] = RuntimeFunction{
                librarySchema().asObject().get("functions").asObject().get("Format"), [&calls](const Object& a) {
                    ++calls;
                    const Value& label = a.get("label");
                    return Value(js::numberToString(a.get("value").asNumber()) + ":" +
                                 (label.isString() ? label.asString() : std::string("?")));
                }};
            EvaluationContext ctx;
            ctx.getState = [](const std::string&) { return Value(2); };
            ctx.resolveRef = [](const std::string&) { return Value(); };
            ctx.functions = &functions;
            const Value got = evaluate(args, ctx);
            const Value want = J(std::string(R"({"value": )") + c.expected + "}");
            if (!got.deepEquals(want)) fail(__FILE__, __LINE__, where + ": got " + S(got) + ", expected " + S(want));
            if (std::string(c.expected) == "null" || std::string(c.expression).rfind("false", 0) == 0)
                if (calls != 0) fail(__FILE__, __LINE__, "Format called for " + where);
        }
    }
}

TEST(
    "toolCompatibility: {Query,Mutation} expression compatibility: keeps Set, Reset and Run as action data without "
    "performing state writes or tools") {
    for (const std::string kind : kinds) {
        auto r = Parser(compileSchema(textOnlySchema()), "Text")
                     .parse("root = Text(\"Healthy\")\njob = " + kind +
                            "(\"save\", {plan: Action([@Set($n, $n + 1), @Reset($n), @Run(q)])})\nq = Query(\"load\")");
        AstPtr args;
        for (const auto& q : r->queryStatements)
            if (q.statementId == "job") args = q.argsAst;
        for (const auto& m : r->mutationStatements)
            if (m.statementId == "job") args = m.argsAst;
        CHECK(args != nullptr);
        if (!args) continue;
        int resolveCalls = 0;
        EvaluationContext ctx;
        ctx.getState = [](const std::string&) { return Value(2); };
        ctx.resolveRef = [&resolveCalls](const std::string&) {
            ++resolveCalls;
            return Value();
        };
        const Value out = evaluate(args, ctx);
        CHECK(out.isObject());
        if (!out.isObject()) continue;
        const Value& plan = out.asObject().get("plan");
        CHECK(plan.isPlan());
        if (!plan.isPlan()) continue;
        const auto& steps = plan.asPlan().steps;
        CHECK_EQ(steps.size(), std::size_t(3));
        if (steps.size() != 3) continue;
        CHECK(steps[0]->type == ActionStep::Type::Set);
        CHECK_EQ(steps[0]->target, std::string("$n"));
        CHECK(steps[1]->type == ActionStep::Type::Reset);
        CHECK(steps[2]->type == ActionStep::Type::Run);
        CHECK_EQ(steps[2]->statementId, std::string("q"));
        CHECK_EQ(steps[2]->refType, std::string("query"));
        CHECK_EQ(resolveCalls, 0);
    }
}

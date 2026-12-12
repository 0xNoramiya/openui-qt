// SPDX-License-Identifier: MIT
// Port of lang-core src/parser/__tests__/toolReferences.test.ts.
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
      "$defs": { "Title": { "properties": { "text": {} }, "required": ["text"] } }
    })~"));
    return s;
}

EvaluationContext ctx() {
    EvaluationContext c;
    c.getState = [](const std::string&) { return Value(3); };
    c.resolveRef = [](const std::string&) { return Value(Object{{"value", 7}}); };
    return c;
}

Value eval(const AstPtr& node) {
    return evaluate(node, ctx());
}

struct Job {
    ParseResultPtr result;
    AstPtr toolAst, argsAst;
};

// `root = Title("Healthy")\njob = <kind>(tool, args)\n<source>`, with the job's statement info.
Job tool(const std::string& kind, const std::string& source) {
    Job j;
    j.result = Parser(schema()).parse("root = Title(\"Healthy\")\njob = " + kind + "(tool, args)\n" + source);
    for (const auto& q : j.result->queryStatements)
        if (q.statementId == "job") j.toolAst = q.toolAst, j.argsAst = q.argsAst;
    for (const auto& m : j.result->mutationStatements)
        if (m.statementId == "job") j.toolAst = m.toolAst, j.argsAst = m.argsAst;
    return j;
}

const char* const kinds[] = {"Query", "Mutation"};

}  // namespace

TEST(
    "toolReferences: {Query,Mutation} value references: resolves forward and chained references in tool names and "
    "nested arguments") {
    for (const std::string kind : kinds) {
        auto j = tool(kind, "tool = \"save\"\nargs = {amount: amount, nested: [alias]}\namount = 42\nalias = amount");
        CHECK(j.result->meta.errors.empty());
        CHECK(j.result->meta.orphaned.empty());
        CHECK(j.toolAst && j.argsAst);
        if (!j.toolAst || !j.argsAst) continue;
        CHECK_JSON(eval(j.toolAst), R"("save")");
        CHECK_JSON(eval(j.argsAst), R"({"amount": 42, "nested": [42]})");
    }
}

TEST("toolReferences: {Query,Mutation} value references: resolves function calls and preserves Each iterator scope") {
    for (const std::string kind : kinds) {
        auto j = tool(kind,
                      "tool = \"save\"\nargs = {total: total, rows: @Each(items, item, item + extra)}\ntotal = "
                      "@Sum(items)\nitems = [1,2]\nitem = 100\nextra = 10");
        CHECK(j.result->meta.errors.empty());
        CHECK(j.argsAst != nullptr);
        if (j.argsAst) CHECK_JSON(eval(j.argsAst), R"({"total": 3, "rows": [11, 12]})");
    }
}

TEST(
    "toolReferences: {Query,Mutation} value references: reports unknown functions in a referenced value under its "
    "owning statement") {
    for (const std::string kind : kinds) {
        auto j = tool(kind, "tool = \"save\"\nargs = {amount: amount}\namount = @Missing(42)");
        CHECK_EQ(j.result->meta.errors.size(), std::size_t(1));
        if (!j.result->meta.errors.empty()) {
            CHECK_EQ(j.result->meta.errors[0].code, std::string("unknown-function"));
            CHECK_EQ(j.result->meta.errors[0].statementId.value_or(""), std::string("amount"));
        }
        if (j.argsAst) CHECK_JSON(eval(j.argsAst), R"({"amount": null})");
    }
}

TEST(
    "toolReferences: {Query,Mutation} value references: terminates cycles and unresolved references with null values") {
    for (const std::string kind : kinds) {
        auto j = tool(kind, "tool = \"save\"\nargs = {cycle:a, missing: absent}\na = b\nb = a");
        CHECK(has(j.result->meta.unresolved, "a"));
        CHECK(has(j.result->meta.unresolved, "absent"));
        if (j.argsAst) CHECK_JSON(eval(j.argsAst), R"({"cycle": null, "missing": null})");
    }
}

TEST(
    "toolReferences: {Query,Mutation} value references: preserves references to Query and Mutation results for runtime "
    "lookup") {
    for (const std::string kind : kinds) {
        auto j =
            tool(kind, "tool = \"save\"\nargs = {q: q.value, m: m.value}\nq = Query(\"load\")\nm = Mutation(\"save\")");
        CHECK(j.argsAst != nullptr);
        if (j.argsAst) CHECK_JSON(eval(j.argsAst), R"({"q": 7, "m": 7})");
    }
}

TEST("toolReferences: collects state dependencies through value aliases and resolves defaults and refresh") {
    auto r = Parser(schema()).parse(
        "root = Title(\"Healthy\")\n$n=2\nq = Query(\"save\", args, defaults, "
        "refresh)\nargs={value:alias}\nalias=$n*2\n"
        "defaults={saved:false}\nrefresh=5000");
    CHECK_EQ(r->queryStatements.size(), std::size_t(1));
    if (r->queryStatements.empty()) return;
    const auto& q = r->queryStatements[0];
    CHECK_EQ(q.deps, std::vector<std::string>{"$n"});
    CHECK_JSON(eval(q.argsAst), R"({"value": 6})");
    CHECK_JSON(eval(q.defaultsAst), R"({"saved": false})");
    CHECK_JSON(eval(q.refreshAst), "5000");
}

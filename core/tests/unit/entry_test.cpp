// SPDX-License-Identifier: MIT
// Port of lang-core src/parser/__tests__/entry.test.ts.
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
        "Card": { "properties": { "children": {} }, "required": ["children"] },
        "Title": { "properties": { "text": {} }, "required": ["text"] }
      }
    })~"));
    return s;
}

ParseResultPtr parse(std::string_view input, std::string rootName = {}) {
    return Parser(schema(), std::move(rootName)).parse(input);
}

}  // namespace

TEST("entry: falls back to a first root-component statement, after $state, with a no-root warning") {
    auto r = parse("$t = 1\npage = Card([t])\nt = Title(\"x\")", "Card");
    CHECK(r->root != nullptr);
    if (r->root) {
        CHECK_EQ(r->root->typeName, std::string("Card"));
        CHECK_EQ(r->root->statementId.value_or(""), std::string("page"));
    }
    CHECK_EQ(r->meta.errors.size(), std::size_t(1));
    if (!r->meta.errors.empty()) {
        CHECK_EQ(r->meta.errors[0].code, std::string("no-root"));
        CHECK(r->meta.errors[0].warning);
    }
}

TEST("entry: falls back to a later root-component statement when children come first") {
    auto r = parse("t = Title(\"x\")\npage = Card([t])", "Card");
    CHECK(r->root != nullptr);
    if (r->root) {
        CHECK_EQ(r->root->typeName, std::string("Card"));
        CHECK_EQ(r->root->statementId.value_or(""), std::string("page"));
    }
    CHECK(r->meta.orphaned.empty());
    CHECK_EQ(r->meta.errors.size(), std::size_t(1));
    if (!r->meta.errors.empty()) {
        CHECK_EQ(r->meta.errors[0].code, std::string("no-root"));
        CHECK(r->meta.errors[0].warning);
    }
}

TEST("entry: renders nothing and reports no orphans when there is no entry") {
    auto r = parse("t = Title(\"x\")", "Card");
    CHECK(r->root == nullptr);
    CHECK(r->meta.orphaned.empty());
    CHECK_EQ(codesOf(*r), std::vector<std::string>{"no-root"});
    if (!r->meta.errors.empty()) CHECK(!r->meta.errors[0].warning);
    CHECK_EQ(codesOf(*parse("page = Card([])")), std::vector<std::string>{"no-root"});
}

TEST("entry: evaluates a ternary entry at runtime") {
    auto r = parse("$t = true\nroot = $t ? a : b\na = Title(\"A\")\nb = Title(\"B\")");
    CHECK(r->meta.errors.empty());
    EvaluationContext ctx;
    ctx.getState = [](const std::string&) { return Value(false); };
    ctx.resolveRef = [](const std::string&) { return Value(); };
    SchemaContext sc;
    sc.isReactive = [](const std::string&, const std::string&) { return false; };
    auto picked = evaluateRoot(*r, ctx, sc, nullptr);
    CHECK(picked != nullptr);
    if (picked) {
        CHECK_EQ(picked->typeName, std::string("Title"));
        CHECK_JSON(Value(picked->props.get("text")), R"("B")");
    }
}

TEST("entry: reports an unknown @Name call as unknown-function and keeps the statement") {
    auto r = parse("root = Title(\"p\" + @Foo(1))");
    CHECK_EQ(codesOf(*r), std::vector<std::string>{"unknown-function"});
    CHECK(r->root != nullptr);
    if (r->root) {
        const Value& text = r->root->props.get("text");
        CHECK(text.isAst());
        if (text.isAst()) {
            CHECK(text.asAst()->k == AstKind::BinOp);
            CHECK(text.asAst()->b && text.asAst()->b->k == AstKind::Null);
        }
    }
}

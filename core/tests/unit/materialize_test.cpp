// SPDX-License-Identifier: MIT
// Port of lang-core src/parser/__tests__/materialize.validation.test.ts.
#include <algorithm>

#include "materialize.hpp"
#include "openui/json.hpp"
#include "openui/parser.hpp"
#include "parse_helpers.hpp"
#include "test.hpp"

using namespace openui;
using namespace openui_test;

namespace {

const char* const kSchema = R"~({
  "$defs": {
    "ObjBox": {
      "properties": {
        "info": {
          "type": "object",
          "properties": { "author": { "type": "string" }, "views": { "type": "number" } },
          "required": ["author"]
        }
      },
      "required": []
    },
    "ArrBox": {
      "properties": {
        "rows": {
          "type": "array",
          "items": {
            "type": "object",
            "properties": { "label": { "type": "string" }, "value": { "type": "number" } },
            "required": ["label"]
          }
        }
      },
      "required": []
    },
    "TagBox": { "properties": { "tags": { "type": "array", "items": { "type": "string" } } }, "required": [] },
    "EnumBox": { "properties": { "status": { "enum": ["active", "inactive"] } }, "required": [] },
    "AnyBox": { "properties": { "combo": { "anyOf": [{ "type": "string" }, { "type": "number" }] } }, "required": [] },
    "ScalarBox": {
      "properties": { "title": { "type": "string" }, "count": { "type": "number" }, "flag": { "type": "boolean" } },
      "required": []
    },
    "ListBox": { "properties": { "children": { "type": "array" } }, "required": [] },
    "CardBox": { "properties": { "text": { "type": "string" } }, "required": [] },
    "ReqScalar": { "properties": { "title": { "type": "string" } }, "required": ["title"] },
    "DefBox": { "properties": { "theme": { "type": "string", "default": "dark" } }, "required": ["theme"] },
    "SlotBox": {
      "properties": { "children": { "type": "array", "items": { "anyOf": [{ "$ref": "#/$defs/CardBox" }] } } },
      "required": []
    },
    "ChartBox": {
      "properties": {
        "labels": { "type": "array", "items": { "type": "string" } },
        "variant": { "enum": ["grouped", "stacked"] }
      },
      "required": ["labels"]
    },
    "NestDefBox": {
      "properties": {
        "cfg": {
          "type": "object",
          "properties": {
            "mode": { "enum": ["fast", "slow"], "default": "fast" },
            "retries": { "type": "number", "default": 3 }
          },
          "required": ["mode"]
        }
      },
      "required": []
    }
  }
})~";

std::shared_ptr<const CompiledSchema> schema() {
    static const auto s = compileSchema(J(kSchema));
    return s;
}

ParseResultPtr parse(std::string_view src) {
    return Parser(schema()).parse(src);
}
std::vector<ValidationError> errorsFor(std::string_view src) {
    return parse(src)->meta.errors;
}

/// Run validateSchemaValue directly against a raw schema fragment.
std::vector<ValidationError> directErrors(const Value& value, const Value& s, bool partial = false) {
    std::unordered_map<std::string, AstPtr> syms;
    std::vector<ValidationError> errs;
    std::vector<std::string> unres;
    detail::MatCtx ctx;
    ctx.syms = &syms;
    ctx.cat = nullptr;
    ctx.errors = &errs;
    ctx.unres = &unres;
    ctx.partial = partial;
    detail::validateSchemaValue(value, s, "X", "/p", ctx);
    return errs;
}

std::string first(const std::vector<ValidationError>& errs, std::string ValidationError::*field) {
    return errs.empty() ? std::string("<no error>") : errs[0].*field;
}

std::vector<std::string> sortedCodes(const std::vector<ValidationError>& errs) {
    std::vector<std::string> out;
    for (const auto& e : errs) out.push_back(e.code);
    std::sort(out.begin(), out.end());
    return out;
}

const ValidationError* findBy(const std::vector<ValidationError>& errs, auto pred) {
    auto it = std::find_if(errs.begin(), errs.end(), pred);
    return it == errs.end() ? nullptr : &*it;
}

Value prop(const ParseResultPtr& r, const char* name) {
    return r->root ? r->root->props.get(name) : Value();
}
bool hasProp(const ParseResultPtr& r, const char* name) {
    return r->root && r->root->props.has(name);
}

}  // namespace

// ── recursive descent & error reporting ──

TEST(
    "materialize: recursive descent & error reporting: accepts valid values and reports violations with JSON-pointer "
    "paths + distinct codes") {
    CHECK(errorsFor(R"~(root = ObjBox({ author: "ann", views: 3 }))~").empty());
    auto e1 = errorsFor(R"~(root = ObjBox({ author: "ann", views: "lots" }))~");
    CHECK_EQ(first(e1, &ValidationError::code), std::string("type-mismatch"));
    CHECK_EQ(first(e1, &ValidationError::component), std::string("ObjBox"));
    CHECK_EQ(first(e1, &ValidationError::path), std::string("/info/views"));
    CHECK_EQ(first(errorsFor(R"~(root = ArrBox([{ label: "a", value: "x" }]))~"), &ValidationError::path),
             std::string("/rows/0/value"));
    auto e2 = errorsFor("root = ObjBox({ views: 3 })");
    CHECK_EQ(first(e2, &ValidationError::code), std::string("missing-required"));
    CHECK_EQ(first(e2, &ValidationError::path), std::string("/info/author"));
    auto e3 = errorsFor("root = ObjBox({ author: null, views: 3 })");
    CHECK_EQ(first(e3, &ValidationError::code), std::string("null-required"));
    CHECK_EQ(first(e3, &ValidationError::path), std::string("/info/author"));
}

TEST(
    "materialize: recursive descent & error reporting: reports container-shape mismatches and accumulates independent "
    "errors") {
    CHECK_CONTAINS(first(errorsFor(R"~(root = ObjBox("hello"))~"), &ValidationError::message),
                   "expects object but got string");
    CHECK_CONTAINS(first(errorsFor("root = TagBox(42)"), &ValidationError::message), "expects array but got number");
    CHECK_CONTAINS(first(errorsFor("root = ScalarBox({ a: $x })"), &ValidationError::message),
                   "expects string but got object");
    std::vector<std::string> byPath;
    for (const auto& e : errorsFor(R"~(root = ArrBox([{ label: 1 }, { value: "x" }]))~"))
        byPath.push_back(e.code + ":" + e.path);
    std::sort(byPath.begin(), byPath.end());
    CHECK_EQ(byPath, (std::vector<std::string>{"missing-required:/rows/1/label", "type-mismatch:/rows/0/label",
                                               "type-mismatch:/rows/1/value"}));
    CHECK_EQ(sortedCodes(errorsFor(R"~(root = ScalarBox(1, 1, true, "extra"))~")),
             (std::vector<std::string>{"excess-args", "type-mismatch"}));
}

TEST(
    "materialize: recursive descent & error reporting: messages are self-sufficient and attributed to the defining "
    "statement") {
    CHECK_EQ(first(errorsFor("root = ReqScalar()"), &ValidationError::message),
             std::string("missing required field \"/title\" — signature: ReqScalar(title*: string)"));
    CHECK_EQ(first(errorsFor(R"~(root = ChartBox(null, "grouped"))~"), &ValidationError::message),
             std::string("required field \"/labels\" cannot be null — signature: ChartBox(labels*: array, variant: "
                         "\"grouped\"|\"stacked\")"));
    CHECK_CONTAINS(first(errorsFor("root = Nope()"), &ValidationError::message),
                   "Available components: ObjBox, ArrBox");
    auto e = errorsFor("root = ListBox([inner])\ninner = ObjBox({ author: \"ann\", views: \"lots\" })");
    CHECK_EQ(first(e, &ValidationError::component), std::string("ObjBox"));
    CHECK(!e.empty() && e[0].statementId == std::optional<std::string>("inner"));
}

// ── resolveInvalidValue — the edge rule ──

TEST("materialize: resolveInvalidValue: prunes invalid values on OPTIONAL edges and ARRAY ITEMS — component survives") {
    CHECK_JSON(prop(parse(R"~(root = ObjBox({ author: "ann", views: "lots" }))~"), "info"), R"({"author": "ann"})");
    auto top = parse("root = ScalarBox(5)");
    CHECK(top->root != nullptr);
    CHECK(!hasProp(top, "title"));
    auto obj = parse("root = ObjBox({ views: 3 })");
    CHECK(obj->root != nullptr);
    CHECK(!hasProp(obj, "info"));
    CHECK_JSON(prop(parse(R"~(root = TagBox(["a", 2, "c"]))~"), "tags"), R"(["a", "c"])");
    CHECK_JSON(prop(parse(R"~(root = ArrBox([{ label: "a", value: 1 }, { value: 2 }]))~"), "rows"),
               R"([{"label": "a", "value": 1}])");
}

TEST(
    "materialize: resolveInvalidValue: propagates through REQUIRED edges: parent pruned at an optional edge, or "
    "component dropped") {
    auto nested = parse(R"~(root = ObjBox({ author: { first: "a" }, views: 3 }))~");
    CHECK(nested->root != nullptr);
    CHECK(!hasProp(nested, "info"));
    CHECK(parse("root = ReqScalar(5)")->root == nullptr);
}

TEST(
    "materialize: resolveInvalidValue: substitutes schema defaults at every edge; absent/null required keys fill "
    "silently") {
    auto def = parse("root = DefBox(5)");
    CHECK_JSON(prop(def, "theme"), R"("dark")");
    CHECK_EQ(def->meta.errors.size(), std::size_t(1));
    CHECK(parse("root = DefBox()")->meta.errors.empty());
    auto opt = parse(R"~(root = NestDefBox({ mode: "warp", retries: 1 }))~");
    CHECK_JSON(prop(opt, "cfg"), R"({"mode": "fast", "retries": 1})");
    CHECK_EQ(first(opt->meta.errors, &ValidationError::code), std::string("type-mismatch"));
    CHECK_EQ(first(opt->meta.errors, &ValidationError::path), std::string("/cfg/mode"));
    CHECK_JSON(prop(parse(R"~(root = NestDefBox({ mode: "slow", retries: "many" }))~"), "cfg"),
               R"({"mode": "slow", "retries": 3})");
    auto absent = parse("root = NestDefBox({ retries: 2 })");
    CHECK_JSON(prop(absent, "cfg"), R"({"mode": "fast", "retries": 2})");
    CHECK(absent->meta.errors.empty());
    auto nulled = parse("root = NestDefBox({ mode: null, retries: 2 })");
    CHECK_JSON(prop(nulled, "cfg"), R"({"mode": "fast", "retries": 2})");
    CHECK(nulled->meta.errors.empty());
}

// ── components in data slots ──

TEST(
    "materialize: components in data slots: elements in data slots follow the edge rule: drop on required, prune on "
    "optional/items") {
    auto dropped = parse(R"~(root = ChartBox(CardBox("x"), "grouped"))~");
    CHECK(dropped->root == nullptr);
    CHECK_CONTAINS(first(dropped->meta.errors, &ValidationError::message),
                   "expects array but got component \"CardBox\"");
    auto pruned = parse(R"~(root = ChartBox(["a"], CardBox("x")))~");
    CHECK(pruned->root != nullptr);
    CHECK(!hasProp(pruned, "variant"));
    CHECK_CONTAINS(first(pruned->meta.errors, &ValidationError::message), "expects a literal value but got component");
    CHECK_JSON(prop(parse(R"~(root = TagBox(["a", CardBox("x"), "b"]))~"), "tags"), R"(["a", "b"])");
}

TEST(
    "materialize: components in data slots: component slots ($ref/anyOf) accept any component; a misplaced component's "
    "own args still validate") {
    auto slot = parse(R"~(root = SlotBox([CardBox("hi"), EnumBox("active")]))~");
    CHECK(slot->meta.errors.empty());
    const Value children = prop(slot, "children");
    CHECK(children.isArray() && children.asArray().size() == 2);
    auto errs = errorsFor("root = ObjBox({ author: CardBox(9) })");
    CHECK_EQ(errs.size(), std::size_t(2));
    auto* card = findBy(errs, [](const ValidationError& e) { return e.component == "CardBox"; });
    auto* obj = findBy(errs, [](const ValidationError& e) { return e.component == "ObjBox"; });
    CHECK(card && card->path == "/text");
    CHECK(obj && obj->path == "/info/author");
}

TEST(
    "materialize: components in data slots: data in a component slot is a type-mismatch and is pruned, also through a "
    "reference") {
    auto inl = parse(R"~(root = SlotBox([CardBox("hi"), { text: "a" }, "b", 3, [CardBox("x")]]))~");
    const Value children = prop(inl, "children");
    CHECK(children.isArray() && children.asArray().size() == 1);
    std::vector<std::string> msgs;
    for (const auto& e : inl->meta.errors) msgs.push_back(e.message);
    CHECK_EQ(msgs, (std::vector<std::string>{
                       "field \"/children/1\" expects CardBox but got plain object",
                       "field \"/children/2\" expects CardBox but got string",
                       "field \"/children/3\" expects CardBox but got number",
                       "field \"/children/4\" expects CardBox but got array",
                   }));
    auto viaRef = parse("root = SlotBox(items)\nitems = [{ text: \"a\" }]");
    CHECK_JSON(prop(viaRef, "children"), "[]");
    CHECK_EQ(first(viaRef->meta.errors, &ValidationError::code), std::string("type-mismatch"));
    CHECK_EQ(first(viaRef->meta.errors, &ValidationError::path), std::string("/children/0"));
}

TEST(
    "materialize: components in data slots: a $ref to a non-component def (e.g. a recursive object) is not a component "
    "slot") {
    Parser p(compileSchema(J(R"~({
      "properties": { "Tree": {} },
      "$defs": {
        "Tree": { "properties": { "node": { "$ref": "#/$defs/__schema0" } }, "required": ["node"] },
        "__schema0": { "type": "object", "properties": { "label": { "type": "string" } } }
      }
    })~")));
    auto r = p.parse(R"~(root = Tree({ label: "a" }))~");
    CHECK(r->meta.errors.empty());
    CHECK_JSON(prop(r, "node"), R"({"label": "a"})");
}

// ── conservative skips ──

TEST("materialize: conservative skips: skips dynamic values, composites, null/omitted args, and extra keys") {
    CHECK(errorsFor(R"~(root = TagBox(["a", $x]))~").empty());
    CHECK(errorsFor(R"~(root = ObjBox({ author: "a", views: Sum([1, 2]) }))~").empty());
    CHECK(errorsFor("root = AnyBox({ anything: true })").empty());
    CHECK(errorsFor("root = ObjBox(null)").empty());
    CHECK(errorsFor("root = ObjBox()").empty());
    CHECK(errorsFor(R"~(root = ObjBox({ author: "a", bonus: 99 }))~").empty());
    CHECK(errorsFor(R"~(root = ListBox([1, "a", true]))~").empty());
}

TEST(
    "materialize: conservative skips: skips malformed/uncheckable schemas and applies documented leaf edges (direct)") {
    CHECK(directErrors(5, Value()).empty());
    CHECK(directErrors(5, "string").empty());
    CHECK(directErrors(5, J(R"({"$ref": "#/$defs/Thing"})")).empty());
    CHECK(directErrors(5, J(R"({"oneOf": [{"type": "string"}]})")).empty());
    CHECK(directErrors(J("[5]"), J(R"({"type": "array", "items": [{"type": "string"}]})")).empty());
    CHECK(directErrors("x", J(R"({"type": "date"})")).empty());
    CHECK(directErrors(J("{}"), J(R"({"type": "object", "required": "author"})")).empty());
    CHECK_EQ(first(directErrors(J("{}"), J(R"({"type": "object", "required": ["a"]})")), &ValidationError::code),
             std::string("missing-required"));
    CHECK(directErrors(1.5, J(R"({"type": "integer"})")).empty());
    CHECK_EQ(directErrors("3", J(R"({"type": "integer"})")).size(), std::size_t(1));
    CHECK_CONTAINS(first(directErrors("loose", J(R"({"const": "fixed"})")), &ValidationError::message),
                   "one of [\"fixed\"]");
    CHECK(directErrors(J(R"({"a": 1})"), J(R"({"enum": ["active"]})")).empty());
}

// ── streaming gates ──

TEST(
    "materialize: streaming gates: defers required-key and enum checks while partial, then reports them on "
    "completion") {
    StreamParser req(schema());
    CHECK(req.push("root = ObjBox({ views: 3 ")->meta.errors.empty());
    auto done = req.push("})\n");
    CHECK_EQ(first(done->meta.errors, &ValidationError::code), std::string("missing-required"));
    CHECK_EQ(first(done->meta.errors, &ValidationError::path), std::string("/info/author"));
    CHECK(!done->meta.errors.empty() && done->meta.errors[0].statementId == std::optional<std::string>("root"));
    StreamParser en(schema());
    CHECK(en.push(R"~(root = EnumBox("bogus" )~")->meta.errors.empty());
    CHECK_EQ(first(en.push(")\n")->meta.errors, &ValidationError::path), std::string("/status"));
}

TEST("materialize: streaming gates: keeps scalar type checks on mid-stream (only structure and enums defer)") {
    StreamParser sp(schema());
    auto res = sp.push(R"~(root = ObjBox({ author: "a", views: "lots" )~");
    CHECK(res->meta.incomplete);
    auto* tm = findBy(res->meta.errors, [](const ValidationError& e) { return e.code == "type-mismatch"; });
    CHECK(tm && tm->path == "/info/views");
    CHECK(directErrors(J("{}"), J(R"({"type": "object", "required": ["a"]})"), true).empty());
    CHECK(directErrors("act", J(R"({"enum": ["active"]})"), true).empty());
    CHECK_EQ(directErrors(5, J(R"({"type": "string"})"), true).size(), std::size_t(1));
}

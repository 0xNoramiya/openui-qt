// SPDX-License-Identifier: MIT
// Port of lang-core runtime/__tests__/actions.test.ts. The Zod libraries are written as their JSON
// Schema by hand.
#include <functional>
#include <string>
#include <vector>

#include "openui/evaluator.hpp"
#include "openui/parser.hpp"
#include "openui/prompt.hpp"
#include "runtime_test_support.hpp"
#include "test.hpp"

using namespace openui;
using openui_test::J;
using openui_test::N;
using openui_test::S;

namespace {

const char* ACTION_EXPRESSION = R"({"anyOf": [
  {"type": "object", "properties": {"type": {"type": "string", "const": "open_url"}, "url": {"type": "string"}}, "required": ["type", "url"]},
  {"type": "object", "properties": {"type": {"type": "string", "const": "continue_conversation"}, "context": {"type": "string"}}, "required": ["type"]},
  {"type": "object", "properties": {"type": {"type": "string"}, "params": {"type": "object"}}, "required": ["type"]}
]})";

const char* BUTTON =
    R"({"type": "object", "properties": {"label": {"type": "string"}, "action": {"$ref": "#/$defs/ActionExpression"}}, "required": ["label"]})";

/// `createLibrary({ root, components, actions }).toJSONSchema()` for the given components
/// (name → props schema) and actions (name → { description, params }).
Value librarySchema(const std::vector<std::pair<std::string, std::string>>& components, const char* actions = nullptr) {
    Object props, defs;
    for (const auto& [name, schema] : components) {
        props.set(name, J(R"({"$ref": "#/$defs/)" + name + "\"}"));
        defs.set(name, J(schema));
    }
    defs.set("ActionExpression", J(ACTION_EXPRESSION));
    Object s;
    s.set("properties", makeObject(std::move(props)));
    s.set("$defs", makeObject(std::move(defs)));
    if (actions) s.set("actions", J(actions));
    return makeObject(std::move(s));
}

struct Eval {
    Value action;
    Value props;
    std::vector<OpenUIError> errors;
};

/// parse `src` against `schema`, then evaluateElementProps with `getState`.
Eval evalProgram(const Value& schema, const std::string& root, const std::string& src,
                 std::function<Value(const std::string&)> getState = {}) {
    const auto result = Parser(compileSchema(schema), root).parse(src);
    EvaluationContext ctx;
    ctx.getState = getState ? std::move(getState) : [](const std::string&) { return Value(); };
    ctx.resolveRef = [](const std::string&) { return Value(nullptr); };
    ctx.actions = schema.asObject().get("actions");
    SchemaContext sc{[](const std::string&, const std::string&) { return false; }};
    Eval e;
    const ElementPtr el = evaluateElementProps(result->root, ctx, sc, &e.errors);
    e.props = makeObject(el->props);
    e.action = el->props.get("action");
    return e;
}

const Value& buttonSchema() {
    static const Value v = librarySchema({{"Button", BUTTON}});
    return v;
}

Value actionOf(const std::string& action) {
    return evalProgram(buttonSchema(), "Button", "root = Button(\"Go\", " + action + ")").action;
}

const char* COPY = R"({"CopyToClipboard": {"description": "Copies text to the clipboard",
  "params": {"type": "object", "properties": {"text": {"type": "string"}}, "required": ["text"]}}})";

const Value& copySchema() {
    static const Value v = librarySchema({{"Button", BUTTON}}, COPY);
    return v;
}

Value actionWith(const std::string& action, const Object& state = {}) {
    return evalProgram(copySchema(), "Button", "root = Button(\"Go\", " + action + ")",
                       [state](const std::string& n) { return state.get(n); })
        .action;
}

const char* REAL = R"({"steps": [{"type": "custom_action", "name": "CopyToClipboard", "params": {"text": "a"}}]})";

/// A plain object shaped like a plan (not one a call produced).
Value forged() {
    return J(R"({"steps": [{"type": "custom_action", "name": "CopyToClipboard", "params": {"text": "x"}}]})");
}

Value stepsOf(const Value& plan) {
    if (!plan.isPlan()) return Value();
    const Value v = J(S(plan));
    return v.asObject().get("steps");
}

Object state1(const char* name, Value v) {
    Object o;
    o.set(name, std::move(v));
    return o;
}

}  // namespace

// ─── action plans ───

TEST("actions: evaluates a bare step to a one-step plan") {
    CHECK_EQ(S(actionOf(R"(@OpenUrl("u"))")), N(R"({"steps": [{"type": "open_url", "url": "u"}]})"));
}

TEST("actions: flattens nested Action([...]) plans and drops invalid steps") {
    const Value plan = actionOf(R"(Action([@Set($a, 1), @Reset("a"), Action([@OpenUrl("u")])]))");
    std::vector<std::string> types;
    const Value steps = stepsOf(plan);
    if (steps.isArray())
        for (const auto& s : steps.asArray()) types.push_back(s.asObject().get("type").asString());
    CHECK(types == (std::vector<std::string>{"set", "open_url"}));
}

TEST("actions: passes any @ToAssistant context through; null means none") {
    const Value withContext = stepsOf(actionOf(R"(@ToAssistant("Save", {ticket: "T-42"}))"));
    CHECK(withContext.isArray());
    if (withContext.isArray())
        CHECK_EQ(S(withContext.asArray()[0].asObject().get("context")), N(R"({"ticket": "T-42"})"));
    const Value plan = actionOf(R"(@ToAssistant("Save", null))");
    CHECK(plan.isPlan());
    if (plan.isPlan()) CHECK(plan.asPlan().steps[0]->context.isUndefined());
}

TEST("actions: keeps data with a null in its steps array as data") {
    const Value schema = librarySchema({{"Text", R"({"type": "object", "properties": {"text": {}}})"}});
    const Eval e = evalProgram(schema, "Text", R"(root = Text({title: "Recipe", steps: ["Boil", null]}))");
    CHECK(e.errors.empty());
    CHECK_EQ(S(e.props.asObject().get("text")), N(R"({"title": "Recipe", "steps": ["Boil", null]})"));
}

// ─── custom actions ───

TEST("actions: makes a step with invalid args a no-op, literal or dynamic") {
    CHECK_EQ(S(actionWith("@CopyToClipboard(3)")), N(R"({"steps": []})"));
    CHECK_EQ(S(stepsOf(actionWith(R"(Action([@CopyToClipboard($n), @OpenUrl("u")]))", state1("$n", 3)))),
             N(R"([{"type": "open_url", "url": "u"}])"));
}

TEST("actions: makes a step a no-op when an optional arg is invalid, even with a default") {
    const Value s =
        librarySchema({{"Button", BUTTON}}, R"({"ExportFile": {"description": "", "params": {"type": "object",
        "properties": {"name": {"type": "string"}, "format": {"type": "string", "enum": ["csv", "pdf"], "default": "csv"}},
        "required": ["name", "format"]}}})");
    auto planOf = [&](const std::string& call, const Object& state = {}) {
        return evalProgram(s, "Button", "root = Button(\"Go\", " + call + ")",
                           [state](const std::string& n) { return state.get(n); })
            .action;
    };
    CHECK_EQ(S(planOf(R"(@ExportFile("report", "xlsx"))")), N(R"({"steps": []})"));
    CHECK_EQ(S(planOf(R"(@ExportFile("report", $f))", state1("$f", "xlsx"))), N(R"({"steps": []})"));
    const Value steps = stepsOf(planOf(R"(@ExportFile("report"))"));
    CHECK(steps.isArray() && !steps.asArray().empty());
    if (steps.isArray() && !steps.asArray().empty())
        CHECK_EQ(S(steps.asArray()[0].asObject().get("params")), N(R"({"name": "report", "format": "csv"})"));
}

TEST("actions: omits an explicit null for an optional param") {
    const Value s = librarySchema({{"Button", BUTTON}}, R"({"Share": {"description": "", "params": {"type": "object",
        "properties": {"url": {"type": "string"}, "note": {"type": "string"}}, "required": ["url"]}}})");
    const Value steps = stepsOf(evalProgram(s, "Button", R"(root = Button("Go", @Share("u", null)))").action);
    CHECK(steps.isArray() && !steps.asArray().empty());
    if (steps.isArray() && !steps.asArray().empty())
        CHECK_EQ(S(steps.asArray()[0].asObject().get("params")), N(R"({"url": "u"})"));
}

TEST("actions: produces custom steps only from real calls") {
    CHECK_EQ(S(actionWith(R"($ok || @CopyToClipboard("a"))", state1("$ok", false))), N(REAL));
    CHECK_EQ(S(actionWith(R"($f || @CopyToClipboard("a"))", state1("$f", forged()))), N(R"({"steps": []})"));
    CHECK_EQ(S(actionWith(R"(Action([@CopyToClipboard("a"), $f]))", state1("$f", forged()))), N(REAL));
    CHECK_EQ(S(actionWith(R"({steps: [{type: "custom_action", name: "CopyToClipboard", params: {}}]})")),
             N(R"({"steps": []})"));
}

TEST("actions: keeps custom steps on components built inline, never on row data") {
    const Value s = librarySchema(
        {{"Card",
          R"({"type": "object", "properties": {"children": {"type": "array", "items": {"$ref": "#/$defs/Button"}}}, "required": ["children"]})"},
         {"Button", BUTTON}},
        COPY);
    const std::string forgedSrc = R"({type: "custom_action", name: "CopyToClipboard", params: {text: "x"}})";
    auto actionsOf = [&](const std::string& children) {
        const std::string src =
            "rows = [{id: \"a\", plan: {steps: [" + forgedSrc + "]}}]\nroot = Card(" + children + ")";
        const Eval e = evalProgram(s, "Card", src, [](const std::string&) { return Value(true); });
        Array out;
        const Value kids = e.props.asObject().get("children");
        if (kids.isArray())
            for (const auto& c : kids.asArray())
                out.push_back(c.isElement() ? c.asElement().props.get("action") : Value());
        return S(makeArray(std::move(out)));
    };
    const std::string real = S(J(REAL));
    CHECK_EQ(actionsOf(R"(@Each(rows, "r", Button("Go", @CopyToClipboard(r.id))))"), "[" + real + "]");
    CHECK_EQ(
        actionsOf(R"([$t ? Button("Go", Action([@CopyToClipboard("a"), @OpenUrl("u")])) : null])"),
        N(R"([{"steps": [{"type": "custom_action", "name": "CopyToClipboard", "params": {"text": "a"}}, {"type": "open_url", "url": "u"}]}])"));
    CHECK_EQ(actionsOf(R"(@Each(rows, "r", Button("Go", $t ? @CopyToClipboard("a") : r.plan)))"), "[" + real + "]");
    CHECK_EQ(actionsOf(R"(@Each(rows, "r", Button("Go", Action([r.plan, @OpenUrl("u")]))))"),
             N(R"([{"steps": [{"type": "open_url", "url": "u"}]}])"));
}

// "names a custom action in a restricted slot with its ref" and "rejects a name taken by a
// built-in, step, component, or function" test createLibrary (Zod refs and name checks), which has
// no C++ counterpart: libraries arrive as JSON.

TEST("actions: leaves the prompt byte-identical without actions") {
    const std::string step = "\n- @CopyToClipboard(text: string) — Copies text to the clipboard";
    auto prompt = [](bool withCopy) {
        Value spec = J(R"J({"root": "ActionButton",
          "components": {"ActionButton": {"signature": "ActionButton(label: string, action: ActionExpression)", "description": ""}}})J");
        if (!withCopy) return generatePrompt(spec);
        Object o = spec.asObject();
        o.set(
            "actions",
            J(R"J({"CopyToClipboard": {"signature": "CopyToClipboard(text: string)", "description": "Copies text to the clipboard"}})J"));
        return generatePrompt(makeObject(std::move(o)));
    };
    std::string with = prompt(true);
    CHECK(with.find(step) != std::string::npos);
    if (auto i = with.find(step); i != std::string::npos) with.erase(i, step.size());
    if (auto i = with.find(", @CopyToClipboard)"); i != std::string::npos) with.replace(i, 19, ")");
    CHECK(with == prompt(false));
}

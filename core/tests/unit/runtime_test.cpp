// SPDX-License-Identifier: MIT
// Port of lang-core runtime/renderer/__tests__/runtime.test.ts onto RendererRuntime.
//
// `await` and vi.waitFor become ManualScheduler::run() loops; `{}` render-error owners become
// addresses of distinct locals; view identity (RendererView objects) has no C++ counterpart, so
// those assertions are dropped and the tree/query-manager parts kept. Skipped cases are listed at
// the end of the file.
#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "openui/errors.hpp"
#include "openui/json.hpp"
#include "openui/runtime.hpp"
#include "runtime_test_support.hpp"
#include "test.hpp"

using namespace openui;
using openui_test::J;
using openui_test::N;
using openui_test::S;

namespace {

const char* LIBRARY = R"J({
  "root": "Stack",
  "schema": {
    "properties": {
      "Stack": { "$ref": "#/$defs/Stack" },
      "Text": { "$ref": "#/$defs/Text" },
      "Button": { "$ref": "#/$defs/Button" }
    },
    "$defs": {
      "Stack": {
        "type": "object",
        "properties": { "children": { "type": "array", "items": { "anyOf": [{ "$ref": "#/$defs/Text" }, { "$ref": "#/$defs/Button" }] } } },
        "required": ["children"]
      },
      "Text": { "type": "object", "properties": { "text": {} } },
      "Button": {
        "type": "object",
        "properties": { "label": { "type": "string" }, "action": { "$ref": "#/$defs/ActionExpression" } },
        "required": ["label"]
      },
      "ActionExpression": { "anyOf": [
        { "type": "object", "properties": { "type": { "type": "string", "const": "open_url" }, "url": { "type": "string" } }, "required": ["type", "url"] },
        { "type": "object", "properties": { "type": { "type": "string", "const": "continue_conversation" }, "context": { "type": "string" } }, "required": ["type"] },
        { "type": "object", "properties": { "type": { "type": "string" }, "params": { "type": "object" } }, "required": ["type"] }
      ] }
    }
  },
  "components": {
    "Stack": { "signature": "Stack(children: (Text | Button)[])" },
    "Text": { "signature": "Text(text: any)" },
    "Button": { "signature": "Button(label: string, action?: ActionExpression)" }
  }
})J";

std::shared_ptr<const RuntimeLibrary> makeLibrary() {
    return RuntimeLibrary::fromJson(J(LIBRARY));
}

const std::shared_ptr<const RuntimeLibrary>& library() {
    static const auto lib = makeLibrary();
    return lib;
}

const std::string COUNTER =
    "$count = 0\n"
    "root = Stack([t, b])\n"
    "t = Text(\"Count: \" + $count)\n"
    "b = Button(\"Add\", @Set($count, $count + 1))";

const std::string QUERY_PROGRAM = "root = Stack([t])\nq = Query(\"load\", {}, {n: 0})\nt = Text(\"n=\" + q.n)";

/// A tool that counts its calls and returns `result` (or fails with `error`).
struct Tool {
    int calls = 0;
    std::function<ToolResult()> result;
};
using ToolPtr = std::shared_ptr<Tool>;

ToolPtr tool(const char* json) {
    auto t = std::make_shared<Tool>();
    const Value v = J(json);
    t->result = [v] { return ToolResult::ok(v); };
    return t;
}

void addTool(FunctionToolProvider& p, const std::string& name, const ToolPtr& t) {
    p.add(name, [t](const Object&, ToolCallback done) {
        ++t->calls;
        done(t->result());
    });
}

std::shared_ptr<FunctionToolProvider> provider(std::initializer_list<std::pair<std::string, ToolPtr>> tools) {
    auto p = std::make_shared<FunctionToolProvider>();
    for (const auto& [name, t] : tools) addTool(*p, name, t);
    return p;
}

/// `createRendererRuntime` over the test library, with live getters for callbacks, tools and state.
struct Rt {
    std::shared_ptr<ManualScheduler> scheduler = std::make_shared<ManualScheduler>();
    std::shared_ptr<RendererCallbacks> callbacks = std::make_shared<RendererCallbacks>();
    std::shared_ptr<std::shared_ptr<ToolProvider>> tools = std::make_shared<std::shared_ptr<ToolProvider>>();
    std::shared_ptr<Value> initialState = std::make_shared<Value>();
    std::unique_ptr<RendererRuntime> rt;

    explicit Rt(RendererCallbacks cb = {}, std::shared_ptr<ToolProvider> tp = nullptr, Value state = Value()) {
        *callbacks = std::move(cb);
        *tools = std::move(tp);
        *initialState = std::move(state);
        RendererOptions o;
        o.library = library();
        o.scheduler = scheduler;
        auto c = callbacks;
        auto t = tools;
        auto s = initialState;
        o.callbacks = [c] { return *c; };
        o.toolProvider = [t] { return *t; };
        o.initialState = [s] { return *s; };
        rt = std::make_unique<RendererRuntime>(std::move(o));
    }
    RendererTree render(const std::string& response, bool streaming) { return rt->render(&response, streaming); }
    RendererRuntime* operator->() { return rt.get(); }
    /// `await flush()`: a microtask turn.
    void flush() { scheduler->run(); }
};

/// lang-core's headless.ts: render → mount (first time) or commit → render, a re-render scheduled
/// once per store or query notification, and a new runtime for a new library.
struct Headless {
    struct Inputs {
        std::optional<std::string> response;
        bool isStreaming = false;
        std::shared_ptr<const RuntimeLibrary> library;
        Value initialState;
        std::shared_ptr<ToolProvider> toolProvider;
    };

    std::shared_ptr<ManualScheduler> scheduler = std::make_shared<ManualScheduler>();
    std::function<RendererCallbacks()> read;
    std::shared_ptr<std::optional<Inputs>> inputs = std::make_shared<std::optional<Inputs>>();
    std::unique_ptr<RendererRuntime> runtime;
    std::shared_ptr<const RuntimeLibrary> lib;
    RendererTree out;
    bool hasOut = false, mounted = false, ended = false, pending = false;
    int starts = 0;

    explicit Headless(RendererCallbacks cb) : read([cb] { return cb; }) {}
    explicit Headless(std::function<RendererCallbacks()> cb) : read(std::move(cb)) {}
    ~Headless() { unmount(); }

    void schedule() {
        if (ended || pending) return;
        pending = true;
        scheduler->post([this] {
            pending = false;
            if (!ended && *inputs) render();
        });
    }

    RendererRuntime& start(const std::shared_ptr<const RuntimeLibrary>& next) {
        if (runtime) runtime->unmount();
        ++starts;
        lib = next;
        mounted = false;
        RendererOptions o;
        o.library = next;
        o.scheduler = scheduler;
        auto in = inputs;
        o.initialState = [in] { return *in ? (*in)->initialState : Value(); };
        o.toolProvider = [in]() -> std::shared_ptr<ToolProvider> { return *in ? (*in)->toolProvider : nullptr; };
        o.callbacks = read;
        runtime = std::make_unique<RendererRuntime>(std::move(o));
        runtime->subscribe([this] { schedule(); });
        return *runtime;
    }

    const RendererTree& render() {
        const Inputs& in = **inputs;
        RendererRuntime& rt = (lib == in.library && runtime) ? *runtime : start(in.library);
        const std::string* response = in.response ? &*in.response : nullptr;
        out = rt.render(response, in.isStreaming);
        hasOut = true;
        if (!mounted) {
            mounted = true;
            rt.mount();
        } else {
            rt.commit();
        }
        out = rt.render(response, in.isStreaming);
        return out;
    }

    RendererTree update(Inputs next) {
        if (ended) return out;
        *inputs = std::move(next);
        return render();
    }
    RendererTree update(const std::string& response, bool isStreaming = false, Value initialState = Value(),
                        std::shared_ptr<ToolProvider> toolProvider = nullptr) {
        return update(Inputs{response, isStreaming, library(), std::move(initialState), std::move(toolProvider)});
    }
    const RendererTree& tree() const { return out; }
    RendererRuntime& view() { return *runtime; }
    /// `await msg.settled()`: run the scheduled re-render (and whatever it schedules).
    void settled() {
        for (int i = 0; i < 100 && pending; ++i) scheduler->run();
    }
    /// `await vi.waitFor(...)`: run the event loop until `cond` holds or nothing is left to run.
    bool waitFor(const std::function<bool()>& cond) {
        for (int i = 0; i < 1000; ++i) {
            if (cond()) return true;
            if (scheduler->run() == 0) return cond();
        }
        return cond();
    }
    void unmount() {
        if (ended) return;
        ended = true;
        if (runtime) runtime->unmount();
    }
};

const Element* child(const ElementPtr& root, std::size_t i) {
    if (!root) return nullptr;
    const Value& children = root->props.get("children");
    if (!children.isArray() || children.asArray().size() <= i || !children.asArray()[i].isElement()) return nullptr;
    return children.asArray()[i].elementPtr().get();
}

/// `child(root, i).props.text` as a string ("<none>" when absent).
std::string textOf(const RendererTree& tree, std::size_t i) {
    const Element* c = child(tree.root, i);
    if (!c) return "<none>";
    const Value& t = c->props.get("text");
    return t.isString() ? t.asString() : S(t);
}

Value actionOf(const RendererTree& tree, std::size_t i) {
    const Element* c = child(tree.root, i);
    return c ? c->props.get("action") : Value();
}

/// `await view.triggerAction(...)`.
void trigger(RendererRuntime& rt, ManualScheduler& scheduler, const std::string& label, const Value& action) {
    bool finished = false;
    rt.triggerAction(label, std::nullopt, action, [&finished] { finished = true; });
    for (int k = 0; k < 1000 && !finished; ++k)
        if (scheduler.run() == 0) break;
    CHECK(finished);
}

std::string codes(const std::vector<OpenUIError>& errors) {
    std::string out;
    for (std::size_t i = 0; i < errors.size(); ++i) out += (i ? "," : "") + errors[i].code;
    return out;
}

using Lists = std::vector<std::vector<std::string>>;
std::vector<std::string> codeList(const std::vector<OpenUIError>& errors) {
    std::vector<std::string> out;
    for (const auto& e : errors) out.push_back(e.code);
    return out;
}
bool contains(const std::vector<std::string>& list, const std::string& s) {
    return std::find(list.begin(), list.end(), s) != list.end();
}
bool hasMessage(const std::vector<OpenUIError>& errors, const std::string& message) {
    return std::any_of(errors.begin(), errors.end(), [&](const OpenUIError& e) { return e.message == message; });
}

/// lang-core's rendersSame (runtime/renders-same.ts): identity, else elements by type, ids and
/// props, arrays and plain objects (same keys in order) member-wise. Plans, AST nodes and bindings
/// are plain objects in lang-core, so they compare by their JSON shape.
bool rendersSame(const Value& a, const Value& b, int depth = 0) {
    if (a.sameValue(b)) return true;
    if (depth > 64) return false;
    if (a.isArray() || b.isArray()) {
        if (!a.isArray() || !b.isArray() || a.asArray().size() != b.asArray().size()) return false;
        for (std::size_t i = 0; i < a.asArray().size(); ++i)
            if (!rendersSame(a.asArray()[i], b.asArray()[i], depth + 1)) return false;
        return true;
    }
    if (a.isElement() || b.isElement()) {
        if (!a.isElement() || !b.isElement()) return false;
        const Element& x = a.asElement();
        const Element& y = b.asElement();
        return x.typeName == y.typeName && x.statementId == y.statementId && x.componentId == y.componentId &&
               rendersSame(makeObject(x.props), makeObject(y.props), depth + 1);
    }
    if (a.isObject() && b.isObject()) {
        const auto& p = a.asObject().entries();
        const auto& q = b.asObject().entries();
        if (p.size() != q.size()) return false;
        for (std::size_t i = 0; i < p.size(); ++i)
            if (p[i].first != q[i].first || !rendersSame(p[i].second, q[i].second, depth + 1)) return false;
        return true;
    }
    if ((a.isPlan() || a.isAst() || a.isBinding()) && a.index() == b.index())
        return json::stringify(a) == json::stringify(b);
    return false;
}

const RenderFailure boom{"Chart", "boom"};
const RenderFailure bang{"Table", "bang"};
const RenderFailure nullMap{"Text", "Cannot read properties of null (reading 'map')"};

}  // namespace

// ─── createRendererRuntime ───

TEST("runtime: render is pure and memoized") {
    int stateUpdates = 0, notified = 0;
    RendererCallbacks cb;
    cb.onStateUpdate = [&](const Value&) { ++stateUpdates; };
    Rt rt(cb);
    rt->subscribe([&] { ++notified; });
    const RendererTree a = rt.render(COUNTER, false);
    const auto evaluations = rt->evaluations();
    const RendererTree b = rt.render(COUNTER, false);
    CHECK(b.root == a.root);
    CHECK_EQ(rt->evaluations(), evaluations);
    CHECK_EQ(S(rt->store().snapshot()), std::string("{}"));
    CHECK_EQ(notified, 0);
    CHECK_EQ(stateUpdates, 0);
}

TEST("runtime: keeps the view while text streams in and after a store change") {
    // The RendererView identity checks have no counterpart; the tree changes are checked.
    Rt rt;
    const RendererTree first = rt.render(COUNTER.substr(0, 30), true);
    const RendererTree second = rt.render(COUNTER.substr(0, 60), true);
    CHECK(second.root != first.root);
    const RendererTree done = rt.render(COUNTER, false);
    rt->setFieldValue(std::nullopt, std::nullopt, "$count", 5, false);
    const RendererTree after = rt.render(COUNTER, false);
    CHECK(after.root != done.root);
}

TEST("runtime: does nothing on commit before mount") {
    int parseResults = 0;
    RendererCallbacks cb;
    cb.onParseResult = [&](const ParseResultPtr&) { ++parseResults; };
    Rt rt(cb);
    rt.render(COUNTER, false);
    rt->commit();
    CHECK_EQ(parseResults, 0);
}

TEST("runtime: commit is keyed: a repeated commit delivers the parse result once") {
    std::vector<ParseResultPtr> results;
    RendererCallbacks cb;
    cb.onParseResult = [&](const ParseResultPtr& r) { results.push_back(r); };
    Rt rt(cb);
    rt.render(COUNTER, false);
    rt->mount();
    rt->commit();
    rt->commit();
    CHECK_EQ(results.size(), std::size_t(1));
    if (!results.empty()) CHECK(results[0] == rt->parseResult());
}

TEST("runtime: reads callbacks live") {
    int calls = 0;
    RendererCallbacks cb;
    cb.onParseResult = [](const ParseResultPtr&) {};
    Rt rt(cb);
    rt.render(COUNTER, false);
    rt->mount();
    rt.callbacks->onParseResult = [&](const ParseResultPtr&) { ++calls; };
    rt.render(COUNTER + "\n", false);
    rt->commit();
    CHECK_EQ(calls, 1);
}

TEST("runtime: ignores render errors while streaming and reports them after") {
    std::vector<std::vector<OpenUIError>> calls;
    RendererCallbacks cb;
    cb.onError = [&](const std::vector<OpenUIError>& e) { calls.push_back(e); };
    Rt rt(cb);
    const std::string message = "Component Chart render failed: boom";
    int owner1 = 0, owner2 = 0;
    rt.render(COUNTER, true);
    rt->mount();
    rt->setRenderError(&owner1, boom);
    rt.render(COUNTER, false);
    rt->commit();
    for (const auto& c : calls) CHECK(!hasMessage(c, message));

    rt->setRenderError(&owner2, boom);
    rt.render(COUNTER + "\n", false);
    rt->commit();
    CHECK(!calls.empty() && hasMessage(calls.back(), message));
}

TEST("runtime: a remount registers mutations and queries again") {
    const std::string program =
        "root = Stack([t])\nq = Query(\"load\", {}, {n: 0})\nm = Mutation(\"save\", {})\nt = Text(\"n=\" + q.n)";
    auto load = tool(R"({"n": 1})");
    auto save = tool(R"({"ok": true})");
    Rt rt({}, provider({{"load", load}, {"save", save}}));
    rt.render(program, false);
    rt->mount();
    rt->unmount();
    rt->mount();
    std::optional<bool> fired;
    rt->queryManager().fireMutation("m", {}, [&](bool ok) { fired = ok; });
    rt.scheduler->run();
    CHECK(fired == std::optional<bool>(true));
    CHECK_EQ(save->calls, 1);
    rt->queryManager().invalidate();
    rt.scheduler->run();
    CHECK_EQ(load->calls, 2);
    rt->unmount();
}

// ─── the commit reports what the render saw (react-lang's effect order) ───

TEST("runtime: an edit that removes a failed query reports the old query error, then []") {
    std::vector<std::string> log;
    RendererCallbacks cb;
    cb.onError = [&](const std::vector<OpenUIError>& e) { log.push_back("onError " + codes(e)); };
    cb.onParseResult = [&](const ParseResultPtr&) { log.push_back("onParseResult"); };
    Headless msg(cb);
    auto empty = std::make_shared<FunctionToolProvider>();
    msg.update("q = Query(\"missing\", {}, {n: 0})", false, Value(), empty);
    CHECK(msg.waitFor([&] { return !log.empty() && log.back() == "onError no-root,tool-not-found"; }));
    log.clear();
    msg.update("root = Stack([])", false, Value(), empty);
    msg.settled();
    // The edit's render still read the query error; the commit clears it, the next render reports [].
    CHECK(log == (std::vector<std::string>{"onError tool-not-found", "onParseResult", "onError "}));
    msg.unmount();
}

// ─── createHeadlessRenderer ───

TEST("runtime: applies state defaults at mount without firing onStateUpdate") {
    int stateUpdates = 0;
    RendererCallbacks cb;
    cb.onStateUpdate = [&](const Value&) { ++stateUpdates; };
    Headless msg(cb);
    const RendererTree tree = msg.update(COUNTER);
    CHECK_EQ(textOf(tree, 0), std::string("Count: 0"));
    CHECK_EQ(stateUpdates, 0);
    msg.unmount();
}

TEST("runtime: runs an action through the view and re-renders after the store change") {
    std::vector<Value> updates;
    RendererCallbacks cb;
    cb.onStateUpdate = [&](const Value& s) { updates.push_back(s); };
    Headless msg(cb);
    const RendererTree tree = msg.update(COUNTER);
    trigger(msg.view(), *msg.scheduler, "Add", actionOf(tree, 1));
    msg.settled();
    CHECK_EQ(textOf(msg.tree(), 0), std::string("Count: 1"));
    CHECK_EQ(updates.size(), std::size_t(1));
    if (!updates.empty()) CHECK_EQ(S(updates[0].asObject().get("$count")), std::string("1"));
    msg.unmount();
}

TEST("runtime: keeps static elements identical across a store change") {
    Headless msg(RendererCallbacks{});
    const RendererTree before = msg.update(COUNTER);
    const ElementPtr button = before.root->props.get("children").asArray()[1].elementPtr();
    const ElementPtr text = before.root->props.get("children").asArray()[0].elementPtr();
    trigger(msg.view(), *msg.scheduler, "Add", actionOf(before, 1));
    msg.settled();
    const RendererTree after = msg.tree();
    const Value afterChildren = after.root->props.get("children");
    CHECK(rendersSame(afterChildren.asArray()[1], Value(button)));
    CHECK(!rendersSame(afterChildren.asArray()[0], Value(text)));
    msg.unmount();
}

TEST("runtime: calls a query's tool once, re-renders with its result and reads a swapped provider on the next fetch") {
    const std::string program = "root = Stack([t])\ndata = Query(\"load\", {}, {n: 0})\nt = Text(\"n=\" + data.n)";
    auto first = tool(R"({"n": 1})");
    auto second = tool(R"({"n": 2})");
    Headless msg(RendererCallbacks{});
    msg.update(program, false, Value(), provider({{"load", first}}));
    CHECK(msg.waitFor([&] { return textOf(msg.tree(), 0) == "n=1"; }));
    CHECK_EQ(first->calls, 1);
    QueryManager* manager = &msg.view().queryManager();

    msg.update(program, false, Value(), provider({{"load", second}}));
    // A new provider object keeps the query manager and its results; the next fetch reads it.
    CHECK(&msg.view().queryManager() == manager);
    CHECK_EQ(second->calls, 0);
    manager->invalidate();
    CHECK(msg.waitFor([&] { return textOf(msg.tree(), 0) == "n=2"; }));
    CHECK_EQ(first->calls, 1);
    CHECK_EQ(second->calls, 1);
    msg.unmount();
}

// D18: lang-core throws out of the commit when a query's tool or arguments fail to evaluate,
// which here would cross the caller's event loop. The query reports it as its error instead,
// and the rest of the response renders (found by fuzzing: `@constructor()` as the tool).
TEST("runtime: a query whose tool expression throws fails alone, reported as a query error") {
    const std::string program = "root = Stack([t])\nq = Query(@constructor(), {}, {n: 0})\nt = Text(\"shown\")";
    std::vector<std::vector<OpenUIError>> reported;
    RendererCallbacks cb;
    cb.onError = [&](const std::vector<OpenUIError>& e) { reported.push_back(e); };
    auto load = tool(R"({"n": 1})");
    Headless msg(cb);
    msg.update(program, false, Value(), provider({{"load", load}}));
    msg.settled();
    CHECK_EQ(textOf(msg.tree(), 0), "shown");
    CHECK_EQ(load->calls, 0);
    CHECK(!reported.empty() && reported.back().size() == 1);
    if (reported.empty() || reported.back().size() != 1) return;
    const auto& last = reported.back();
    CHECK_EQ(last[0].code, "runtime-error");
    CHECK_EQ(last[0].source, "query");
    CHECK_EQ(last[0].statementId.value_or(""), "q");
    CHECK(last[0].message.rfind("Query q could not be evaluated: ", 0) == 0);

    // Fixed by the next edit: the query runs and its error is gone.
    msg.update("root = Stack([t])\nq = Query(\"load\", {}, {n: 0})\nt = Text(\"n=\" + q.n)", false, Value(),
               provider({{"load", load}}));
    CHECK(msg.waitFor([&] { return textOf(msg.tree(), 0) == "n=1"; }));
    CHECK(msg.waitFor([&] { return !reported.empty() && reported.back().empty(); }));
    msg.unmount();
}

// D16: an action plan in a query's arguments prints its expressions, whose parts are shared (a
// component call keeps its arguments twice, as `args` and `mappedProps`), so the text doubles
// with every level of nesting. The cache key would be gigabytes; the query fails instead.
TEST("runtime: a query whose arguments print past 16 MiB fails alone") {
    std::string nested = "Text(\"x\")";
    for (int i = 0; i < 28; ++i) nested = "Stack([" + nested + "])";
    const std::string program = "root = Stack([t])\nq = Query(\"load\", {a: Action([@Set($v, -" + nested +
                                ")])}, {n: 0})\nt = Text(\"shown\")\n$v = 0";
    std::vector<std::vector<OpenUIError>> reported;
    RendererCallbacks cb;
    cb.onError = [&](const std::vector<OpenUIError>& e) { reported.push_back(e); };
    auto load = tool(R"({"n": 1})");
    Headless msg(cb);
    msg.update(program, false, Value(), provider({{"load", load}}));
    msg.settled();
    CHECK_EQ(textOf(msg.tree(), 0), "shown");
    CHECK_EQ(load->calls, 0);
    CHECK(!reported.empty() && reported.back().size() == 1);
    if (reported.empty() || reported.back().size() != 1) return;
    CHECK_EQ(reported.back()[0].message,
             "Query q could not be evaluated: its arguments, defaults or dependencies are more than 16 MiB as JSON");
    msg.unmount();
}

TEST("runtime: RendererOptions::limits bound each render") {
    // 4^5 items: within the default 500 000 steps, past 100.
    std::string program = "root = Stack([x0])\n";
    for (int i = 0; i < 5; ++i)
        program += "x" + std::to_string(i) + " = @Each([1,2,3,4], \"v" + std::to_string(i) + "\", x" +
                   std::to_string(i + 1) + ")\n";
    program += "x5 = Text(\"e\")\n";
    auto errorsWith = [&](EvaluationLimits limits) {
        auto scheduler = std::make_shared<ManualScheduler>();
        auto reported = std::make_shared<std::vector<OpenUIError>>();
        RendererOptions o;
        o.library = library();
        o.scheduler = scheduler;
        o.limits = limits;
        o.callbacks = [reported] {
            RendererCallbacks cb;
            cb.onError = [reported](const std::vector<OpenUIError>& e) { *reported = e; };
            return cb;
        };
        RendererRuntime rt(std::move(o));
        rt.render(&program, false);
        rt.mount();
        scheduler->run();
        rt.unmount();
        return codes(*reported);
    };
    CHECK_EQ(errorsWith({}), "");
    EvaluationLimits tight;
    tight.maxSteps = 100;
    CHECK_EQ(errorsWith(tight), "evaluation-too-large");

    // maxDepth: the same @Each chain nests 2 evaluations per level, 12 in all.
    EvaluationLimits shallow;
    shallow.maxDepth = 6;
    CHECK_EQ(errorsWith(shallow), "runtime-error");
    shallow.maxDepth = 0;  // no limit
    CHECK_EQ(errorsWith(shallow), "");
}

// D19: a state whose default holds a value that reads that state nests without end when
// evaluated. lang-core runs out of call stack and the innermost prop catches the RangeError; here
// the innermost prop fails at EvaluationLimits::maxDepth, and the rest renders (found by fuzzing).
namespace {
std::vector<OpenUIError> renderErrors(const std::string& program, RendererTree* tree = nullptr) {
    std::vector<OpenUIError> reported;
    RendererCallbacks cb;
    cb.onError = [&](const std::vector<OpenUIError>& e) { reported = e; };
    Headless msg(cb);
    msg.update(program, false, Value(), provider({{"load", tool(R"({"n": 1})")}}));
    msg.settled();
    if (tree) *tree = msg.tree();
    msg.unmount();
    return reported;
}
bool tooDeep(const OpenUIError& e) {
    return e.message.find("evaluation nests deeper than 256 levels") != std::string::npos;
}
}  // namespace

TEST("runtime: a state whose default holds an element that reads it fails at maxDepth, alone") {
    RendererTree tree;
    const auto errors = renderErrors("$q = Stack([Text($q)])\nroot = Stack([Text($q), Text(\"shown\")])", &tree);
    CHECK_EQ(textOf(tree, 1), "shown");
    CHECK_EQ(errors.size(), std::size_t(1));
    if (errors.size() != 1) return;
    CHECK_EQ(errors[0].code, "runtime-error");
    CHECK_EQ(errors[0].component.value_or(""), "Text");
    CHECK(errors[0].message.rfind("Evaluating prop \"text\" on Text failed: ", 0) == 0);
    CHECK(tooDeep(errors[0]));
}

TEST("runtime: a state whose default is an array or object holding it is not a cycle") {
    // The store evaluates a default once, when the state is created: `$q` reads as null in it.
    for (const char* program : {"$q = [$q]\nroot = Stack([Text(\"\" + $q), Text(\"shown\")])",
                                "$q = {a: $q}\nroot = Stack([Text(\"\" + $q.a), Text(\"shown\")])"}) {
        RendererTree tree;
        CHECK_EQ(codes(renderErrors(program, &tree)), "");
        CHECK_EQ(textOf(tree, 1), "shown");
    }
}

TEST("runtime: a query whose arguments hold a self-reading element runs: its props are not evaluated") {
    RendererTree tree;
    const auto errors = renderErrors(
        "$q = Stack([Text($q)])\nd = Query(\"load\", {x: $q}, {n: 0})\nroot = Stack([Text(\"n=\" + d.n)])", &tree);
    CHECK_EQ(codes(errors), "");
    CHECK_EQ(textOf(tree, 0), "n=1");
}

TEST("runtime: a deep tree that reads state evaluates in full, below maxDepth") {
    std::string program = "$x = \"leaf\"\nroot = Stack([";
    for (int i = 0; i < 100; ++i) program += "Stack([";
    program += "Text($x)";
    for (int i = 0; i < 100; ++i) program += "])";
    program += "])";
    RendererTree tree;
    CHECK(renderErrors(program, &tree).empty());
    ElementPtr el = tree.root;
    for (int i = 0; i <= 100 && el; ++i) {
        const Value children = el->props.get("children");
        el = children.isArray() && !children.asArray().empty() && children.asArray()[0].isElement()
                 ? children.asArray()[0].elementPtr()
                 : nullptr;
    }
    CHECK(el != nullptr && el->typeName == "Text");
    if (el) CHECK_EQ(S(el->props.get("text")), "\"leaf\"");
}

TEST("runtime: ignores updates after unmount") {
    int parseResults = 0;
    RendererCallbacks cb;
    cb.onParseResult = [&](const ParseResultPtr&) { ++parseResults; };
    Headless msg(cb);
    const RendererTree tree = msg.update(COUNTER);
    msg.unmount();
    CHECK(msg.update(COUNTER + "\n").root == tree.root);
    CHECK_EQ(parseResults, 1);
}

// ─── applyDefault ───

TEST("runtime: applyDefault writes a default once and never while streaming") {
    int stateUpdates = 0;
    RendererCallbacks cb;
    cb.onStateUpdate = [&](const Value&) { ++stateUpdates; };
    Headless msg(cb);
    Headless streaming(RendererCallbacks{});
    DefaultValueRequest request;
    request.formName = "f";
    request.componentType = "Input";
    request.name = "x";
    request.existingValue = Value();
    request.defaultValue = "d";
    streaming.update(COUNTER, true);
    streaming.view().applyDefault(request);
    CHECK(streaming.view().getFieldValue("f", "x").isUndefined());

    msg.update(COUNTER);
    msg.view().applyDefault(request);
    CHECK_EQ(S(msg.view().getFieldValue("f", "x")), std::string("\"d\""));
    DefaultValueRequest again = request;
    again.existingValue = "d";
    again.defaultValue = "e";
    msg.view().applyDefault(again);
    CHECK_EQ(S(msg.view().getFieldValue("f", "x")), std::string("\"d\""));
    // As react-lang 1.2: a component default is a store write, so the store listener reports it
    // (once); declared `$var` defaults never do (see "applies state defaults at mount").
    CHECK_EQ(stateUpdates, 1);
    msg.unmount();
    streaming.unmount();
}

// ─── createFieldValidator ───

TEST("runtime: createFieldValidator validates registered fields on submit with the raw field value") {
    FieldValidator v;
    Value email = J(R"({"value": "nope", "componentType": "Input"})");
    v.registerField("email", {ParsedRule{"email", Value()}}, [&email] { return email; });
    CHECK_EQ(v.validateForm(), false);
    CHECK(v.fieldError("email").has_value());
    email = J(R"({"value": "a@b.co", "componentType": "Input"})");
    CHECK_EQ(v.validateForm(), true);
    CHECK(!v.fieldError("email").has_value());
}

TEST("runtime: createFieldValidator keeps the same record when clearing an absent error") {
    // The record's identity maps to "no change notification and no new entry".
    FieldValidator v;
    int changes = 0;
    v.onChange = [&] { ++changes; };
    v.clearFieldError("x");
    CHECK_EQ(changes, 0);
    CHECK(v.errors().empty());
}

// ─── render errors re-report ───

TEST("runtime: a render error set after the commit reaches onError") {
    std::vector<std::vector<OpenUIError>> calls;
    RendererCallbacks cb;
    cb.onError = [&](const std::vector<OpenUIError>& e) { calls.push_back(e); };
    Headless msg(cb);
    msg.update(COUNTER);
    RendererRuntime& rt = msg.view();
    const std::size_t before = calls.size();
    int owner = 0, other = 0;
    rt.setRenderError(&owner, boom);
    rt.setRenderError(&other, bang);
    CHECK_EQ(calls.size(), before);
    msg.scheduler->run();
    CHECK_EQ(calls.size(), before + 1);
    const std::string boomError =
        R"({"source": "runtime", "code": "render-error", "component": "Chart", "message": "Component Chart render failed: boom"})";
    const std::string bangError =
        R"({"source": "runtime", "code": "render-error", "component": "Table", "message": "Component Table render failed: bang"})";
    if (!calls.empty()) CHECK_EQ(S(errorsToValue(calls.back())), N("[" + boomError + "," + bangError + "]"));

    rt.setRenderError(&owner, RenderFailure{boom});  // the same failure again: nothing to re-report
    msg.scheduler->run();
    CHECK_EQ(calls.size(), before + 1);

    rt.setRenderError(&owner, std::nullopt);
    msg.scheduler->run();
    if (!calls.empty()) CHECK_EQ(S(errorsToValue(calls.back())), N("[" + bangError + "]"));
    msg.unmount();
}

// react-lang's boundary retries a failed element after the commit's effects. An element that
// failed while streaming (a query reference is null until the commit registers the query) and
// renders once the query is registered never reaches onError.
namespace {
struct Started {
    std::shared_ptr<Lists> lists = std::make_shared<Lists>();
    std::unique_ptr<Rt> rt;
    int owner = 0;
    bool reported() const {
        return std::any_of(lists->begin(), lists->end(), [](const auto& l) { return contains(l, "render-error"); });
    }
};
std::unique_ptr<Started> start() {
    auto s = std::make_unique<Started>();
    RendererCallbacks cb;
    auto lists = s->lists;
    cb.onError = [lists](const std::vector<OpenUIError>& e) { lists->push_back(codeList(e)); };
    auto never = std::make_shared<FunctionToolProvider>();
    never->add("load", [](const Object&, ToolCallback) {});  // a promise that never settles
    s->rt = std::make_unique<Rt>(cb, never);
    Rt& rt = *s->rt;
    rt.render(QUERY_PROGRAM, true);
    rt->mount();
    rt->setRenderError(&s->owner, nullMap);  // ignored: streaming
    return s;
}
}  // namespace

TEST("runtime: is not reported when it fails before the commit registers its query and then renders") {
    auto s = start();
    Rt& rt = *s->rt;
    rt.render(QUERY_PROGRAM, false);  // the stream ends; the port retries the element in this render
    rt->setRenderError(&s->owner, nullMap);
    rt->commit();  // registers the query
    rt.flush();
    rt.render(QUERY_PROGRAM, false);  // the port renders again for the registered query
    rt->setRenderError(&s->owner, std::nullopt);
    rt->commit();
    rt.flush();
    CHECK(!s->reported());
    CHECK(!s->lists->empty() && s->lists->back().empty());
    rt->unmount();
}

TEST("runtime: is not reported when its retry fails after that commit and then renders") {
    auto s = start();
    Rt& rt = *s->rt;
    rt.render(QUERY_PROGRAM, false);
    rt->commit();
    rt->setRenderError(&s->owner, nullMap);  // a port whose boundary reports after the commit
    rt.flush();
    rt.render(QUERY_PROGRAM, false);
    rt->setRenderError(&s->owner, std::nullopt);
    rt->commit();
    rt.flush();
    CHECK(!s->reported());
    rt->unmount();
}

TEST("runtime: is reported when it still fails once the query is registered") {
    auto s = start();
    Rt& rt = *s->rt;
    rt.render(QUERY_PROGRAM, false);
    rt->setRenderError(&s->owner, nullMap);
    rt->commit();
    rt.flush();
    CHECK(!s->lists->empty() && s->lists->back().empty());
    rt.render(QUERY_PROGRAM, false);
    rt->setRenderError(&s->owner, nullMap);
    rt->commit();
    rt.flush();
    CHECK(!s->lists->empty() && s->lists->back() == std::vector<std::string>{"render-error"});
    rt->unmount();
}

TEST("runtime: drops the element's earlier error when it fails while streaming") {
    Lists lists;
    RendererCallbacks cb;
    cb.onError = [&](const std::vector<OpenUIError>& e) { lists.push_back(codeList(e)); };
    Rt rt(cb);
    int owner = 0;
    rt.render(COUNTER, false);
    rt->mount();
    rt->setRenderError(&owner, nullMap);
    rt.flush();
    CHECK(!lists.empty() && lists.back() == std::vector<std::string>{"render-error"});
    rt.render(COUNTER, true);
    rt->commit();
    rt->setRenderError(&owner, nullMap);
    rt.render(COUNTER + "\n", false);
    rt->setRenderError(&owner, std::nullopt);
    rt->commit();
    rt.flush();
    CHECK(!lists.empty() && lists.back().empty());
    rt->unmount();
}

TEST("runtime: is reported when it fails after a stream that registers nothing") {
    Lists lists;
    RendererCallbacks cb;
    cb.onError = [&](const std::vector<OpenUIError>& e) { lists.push_back(codeList(e)); };
    Rt rt(cb);
    int owner = 0;
    rt.render(COUNTER, true);
    rt->mount();
    rt->setRenderError(&owner, nullMap);
    rt.render(COUNTER, false);
    rt->setRenderError(&owner, nullMap);
    rt->commit();
    rt.flush();
    CHECK(!lists.empty() && lists.back() == std::vector<std::string>{"render-error"});
    rt->unmount();
}

TEST("runtime: an unmounted runtime reports nothing") {
    int calls = 0;
    RendererCallbacks cb;
    cb.onError = [&](const std::vector<OpenUIError>&) { ++calls; };
    Headless msg(cb);
    msg.update(COUNTER);
    const int before = calls;
    msg.unmount();
    int owner = 0;
    msg.view().setRenderError(&owner, bang);
    msg.scheduler->run();
    CHECK_EQ(calls, before);
}

// ─── mount sees writes made before it subscribed ───

TEST("runtime: notifies when the store changed between render and mount") {
    Rt rt;
    // No declarations, so mount's initState writes nothing: only a write seen at mount can notify.
    rt.render("root = Stack([Text(\"static\")])", false);
    rt->setFieldValue("f", "Input", "x", "default");  // a child's default, before mount
    int notified = 0;
    rt->subscribe([&] { ++notified; });
    rt->mount();
    CHECK(notified > 0);
    CHECK_EQ(S(rt->getFieldValue("f", "x")), std::string("\"default\""));
    rt->unmount();
}

TEST("runtime: does not notify when nothing changed before mount") {
    Rt rt;
    rt.render("root = Stack([Text(\"static\")])", false);
    int notified = 0;
    rt->subscribe([&] { ++notified; });
    rt->mount();
    CHECK_EQ(notified, 0);
    rt->unmount();
}

// ─── provider identity ───

TEST("runtime: the same provider object keeps its results; a map updated in place is read at call time") {
    auto load = tool(R"({"n": 1})");
    auto p = provider({{"load", load}});
    Headless msg(RendererCallbacks{});
    msg.update(QUERY_PROGRAM, false, Value(), p);
    CHECK(msg.waitFor([&] { return textOf(msg.tree(), 0) == "n=1"; }));
    QueryManager* manager = &msg.view().queryManager();
    addTool(*p, "load", tool(R"({"n": 5})"));
    msg.update(QUERY_PROGRAM, false, Value(), p);
    CHECK(&msg.view().queryManager() == manager);
    manager->invalidate();
    CHECK(msg.waitFor([&] { return textOf(msg.tree(), 0) == "n=5"; }));
    msg.unmount();
}

TEST("runtime: an inline provider recreated on every update fetches once and keeps one query manager") {
    auto calls = tool(R"({"n": 1})");
    Headless msg(RendererCallbacks{});
    msg.update(QUERY_PROGRAM, false, Value(), provider({{"load", calls}}));
    CHECK(msg.waitFor([&] { return textOf(msg.tree(), 0) == "n=1"; }));
    QueryManager* manager = &msg.view().queryManager();
    for (int i = 0; i < 5; ++i) {
        msg.update(QUERY_PROGRAM, false, Value(), provider({{"load", calls}}));
        msg.scheduler->run();  // setTimeout(0)
    }
    msg.settled();
    CHECK(&msg.view().queryManager() == manager);
    CHECK_EQ(calls->calls, 1);
    msg.unmount();
}

TEST("runtime: a provider that becomes null and back gets a new query manager (as react-lang 1.2)") {
    Headless msg(RendererCallbacks{});
    msg.update(QUERY_PROGRAM, false, Value(), provider({{"load", tool(R"({"n": 1})")}}));
    QueryManager* manager = &msg.view().queryManager();
    msg.update(QUERY_PROGRAM, false, Value(), nullptr);
    CHECK(&msg.view().queryManager() != manager);
    msg.unmount();
}

// ─── a $var-bound field ───

TEST("runtime: reads a value with a `value` key as stored: %s") {
    const auto lib = RuntimeLibrary::fromJson(J(R"J({
      "root": "Choice",
      "schema": {
        "properties": { "Choice": { "$ref": "#/$defs/Choice" } },
        "$defs": { "Choice": { "type": "object", "properties": { "name": { "type": "string" }, "value": {} }, "required": ["name"] } }
      },
      "components": { "Choice": { "signature": "Choice(name: string, value?: $binding<any>)" } }
    })J"));
    const std::vector<std::pair<std::string, std::string>> cases = {
        {R"({value: "USD", label: "US Dollar"})", R"({"value": "USD", "label": "US Dollar"})"},
        {"{value: true, other: false}", R"({"value": true, "other": false})"},
    };
    for (const auto& [literal, stored] : cases) {
        Headless msg(RendererCallbacks{});
        const RendererTree tree = msg.update(
            Headless::Inputs{"$choice = " + literal + "\nroot = Choice(\"c\", $choice)", false, lib, Value(), nullptr});
        CHECK(tree.root != nullptr);
        if (!tree.root) continue;
        const StateField field = msg.view().resolveStateField("c", tree.root->props.get("value"), std::nullopt);
        CHECK_EQ(field.isReactive, true);
        CHECK_EQ(S(field.value), N(stored));
        msg.unmount();
    }
}

// ─── state restored at mount ───

TEST("runtime: restored form entries and declared defaults fire no onStateUpdate (react-lang's effect order)") {
    int stateUpdates = 0;
    RendererCallbacks cb;
    cb.onStateUpdate = [&](const Value&) { ++stateUpdates; };
    Headless msg(cb);
    msg.update(COUNTER, false, J(R"({"$count": 3, "form": {"f": {"value": 1}}})"));
    CHECK_EQ(stateUpdates, 0);
    CHECK_EQ(S(msg.view().store().get("form")), N(R"({"f": {"value": 1}})"));
    msg.view().setFieldValue("form", "Input", "g", "x", false);
    CHECK_EQ(stateUpdates, 1);
    msg.unmount();
}

TEST("runtime: a new initialState on a mounted renderer fires no onStateUpdate") {
    int stateUpdates = 0;
    RendererCallbacks cb;
    cb.onStateUpdate = [&](const Value&) { ++stateUpdates; };
    Headless msg(cb);
    msg.update(COUNTER, false, J(R"({"$count": 3, "form": {"f": {"value": 1}}})"));
    // Restoring another saved state is not a user change either.
    msg.update(COUNTER, false, J(R"({"$count": 7, "form": {"f": {"value": 2}}})"));
    CHECK_EQ(stateUpdates, 0);
    CHECK_EQ(S(msg.view().store().snapshot()), N(R"({"$count": 7, "form": {"f": {"value": 2}}})"));
    msg.unmount();
}

// ─── exported parameter types ───

TEST("runtime: names the field validator's cell and a boundary's render failure") {
    FieldValidator validator;
    validator.validateField("name", "", {ParsedRule{"required", Value()}});
    CHECK(validator.fieldError("name").has_value());

    Rt rt;
    rt.render(COUNTER, false);
    rt->mount();
    int owner = 0;
    rt->setRenderError(&owner, boom);
    rt->unmount();
}

// ─── retry ───

TEST("runtime: retry refetches the failed queries") {
    bool fail = true;
    auto load = std::make_shared<Tool>();
    load->result = [&fail] { return fail ? ToolResult::error("down") : ToolResult::ok(J(R"({"n": 4})")); };
    RendererCallbacks cb;
    cb.onError = [](const std::vector<OpenUIError>&) {};
    Headless msg(cb);
    msg.update(QUERY_PROGRAM, false, Value(), provider({{"load", load}}));
    CHECK(msg.waitFor([&] { return msg.tree().queryErrors.size() == 1; }));
    fail = false;
    msg.view().retry();
    CHECK(msg.waitFor([&] { return textOf(msg.tree(), 0) == "n=4"; }));
    CHECK(msg.tree().queryErrors.empty());
    CHECK_EQ(load->calls, 2);
    msg.unmount();
}

// ─── live getters ───

TEST("runtime: a provider switched to null and back gets a new manager in the same render, with no error") {
    std::vector<OpenUIError> reported;
    RendererCallbacks cb;
    cb.onError = [&](const std::vector<OpenUIError>& e) { reported.insert(reported.end(), e.begin(), e.end()); };
    auto load = tool(R"({"n": 1})");
    Headless msg(cb);
    msg.update(QUERY_PROGRAM, false, Value(), provider({{"load", load}}));
    CHECK(msg.waitFor([&] { return textOf(msg.tree(), 0) == "n=1"; }));
    QueryManager* first = &msg.view().queryManager();
    msg.update(QUERY_PROGRAM, false, Value(), nullptr);
    QueryManager* none = &msg.view().queryManager();
    CHECK(none != first);
    msg.update(QUERY_PROGRAM, false, Value(), provider({{"load", load}}));
    CHECK(&msg.view().queryManager() != none);
    CHECK(msg.waitFor([&] { return load->calls == 2; }));
    msg.settled();
    for (const auto& e : reported) CHECK(e.message.find("toolProvider is null") == std::string::npos);
    msg.unmount();
}

TEST("runtime: an initialState echoed back from onStateUpdate keeps the view and the typed state") {
    // The view identity check has no counterpart; the state round trip is checked.
    auto initialState = std::make_shared<Value>(J(R"({"$count": 3})"));
    RendererCallbacks cb;
    // The chat pattern: every state update comes back as a new initialState object.
    cb.onStateUpdate = [initialState](const Value& state) { *initialState = makeObject(state.asObject()); };
    Headless msg(cb);
    auto update = [&] { return msg.update(COUNTER, false, *initialState); };
    update();
    trigger(msg.view(), *msg.scheduler, "Add", actionOf(msg.tree(), 1));
    msg.settled();
    CHECK_EQ(S(initialState->asObject().get("$count")), std::string("4"));
    RendererRuntime* view = &msg.view();
    update();
    CHECK(&msg.view() == view);
    CHECK_EQ(textOf(msg.tree(), 0), std::string("Count: 4"));
    msg.unmount();
}

TEST("runtime: an initialState with new content is applied again") {
    Headless msg(RendererCallbacks{});
    msg.update(COUNTER, false, J(R"({"form": {"f": {"value": 1}}})"));
    msg.update(COUNTER, false, J(R"({"form": {"f": {"value": 2}}})"));
    CHECK_EQ(S(msg.view().store().get("form")), N(R"({"f": {"value": 2}})"));
    msg.unmount();
}

TEST("runtime: a new library starts a new runtime with a fresh store (the port re-creates it)") {
    Headless msg(RendererCallbacks{});
    msg.update(COUNTER);
    const int first = msg.starts;
    trigger(msg.view(), *msg.scheduler, "Add", actionOf(msg.tree(), 1));
    msg.settled();
    CHECK_EQ(textOf(msg.tree(), 0), std::string("Count: 1"));
    const auto next = makeLibrary();
    msg.update(Headless::Inputs{COUNTER, false, next, Value(), nullptr});
    CHECK_EQ(msg.starts, first + 1);  // a new RendererRuntime for the new library
    CHECK_EQ(textOf(msg.tree(), 0), std::string("Count: 0"));
    msg.unmount();
}

// ─── a port that commits later than a microtask after rendering (Vue's nextTick) ───

TEST("runtime: a render error set before the commit never mixes with the previous frame's errors") {
    Lists lists;
    RendererCallbacks cb;
    cb.onError = [&](const std::vector<OpenUIError>& e) { lists.push_back(codeList(e)); };
    Rt rt(cb);
    rt.render("root = Stack([Nope(\"x\")])", false);  // frame A: an unknown component
    rt->mount();
    CHECK(!lists.empty());
    if (lists.empty()) return;
    CHECK(!contains(lists.back(), "render-error"));
    CHECK(!lists.back().empty());
    const std::vector<std::string> aCodes = lists.back();

    rt.render(COUNTER, false);  // frame B: no errors of its own
    int owner = 0;
    rt->setRenderError(&owner, RenderFailure{"Text", "boom"});
    rt.flush();    // the re-report microtask runs first
    rt->commit();  // then the port commits B

    for (const auto& list : lists) {
        const bool mixed =
            contains(list, "render-error") &&
            std::any_of(aCodes.begin(), aCodes.end(), [&](const std::string& c) { return contains(list, c); });
        CHECK(!mixed);
    }
    CHECK(lists.back() == std::vector<std::string>{"render-error"});
    rt->unmount();
}

// ─── a callback that throws inside mount ───

TEST("runtime: still attaches the onStateUpdate listener and rethrows") {
    int stateUpdates = 0;
    RendererCallbacks cb;
    cb.onStateUpdate = [&](const Value&) { ++stateUpdates; };
    cb.onError = [](const std::vector<OpenUIError>&) { throw std::runtime_error("onError failed"); };
    Rt rt(cb);
    rt.render("$count = 0\nroot = Stack([Nope(\"x\")])", false);
    std::string thrown;
    try {
        rt->mount();
    } catch (const std::exception& e) {
        thrown = e.what();
    }
    CHECK_EQ(thrown, std::string("onError failed"));
    rt->setFieldValue(std::nullopt, std::nullopt, "$count", 5, false);
    CHECK_EQ(stateUpdates, 1);
    rt.callbacks->onError = nullptr;
    rt->unmount();
}

// ─── mount before the first render ───

TEST("runtime: restored state and declared defaults fire no onStateUpdate: %s") {
    const Value restored = J(R"({"$count": 3, "form": {"f": {"value": 1}}})");
    for (const std::string order : {"render then mount", "mount then render"}) {
        int stateUpdates = 0;
        RendererCallbacks cb;
        cb.onStateUpdate = [&](const Value&) { ++stateUpdates; };
        Rt rt(cb, nullptr, restored);
        if (order == "render then mount") {
            rt.render(COUNTER, false);
            rt->mount();
        } else {
            rt->mount();
            rt.render(COUNTER, false);
            rt->commit();
        }
        CHECK_EQ(stateUpdates, 0);
        rt.render(COUNTER, false);
        CHECK_EQ(S(rt->store().get("form")), S(restored.asObject().get("form")));
        rt.render(COUNTER, false);
        rt->setFieldValue("form", "Input", "g", "x", false);
        CHECK_EQ(stateUpdates, 1);
        rt->unmount();
    }
}

// ─── OpenUI Cloud bundles ───

namespace {
const std::string BUNDLE_PROGRAM =
    "root = Stack([a, b])\n"
    "q = Query(\"sales_total\", {}, {n: 0})\n"
    "r = Query(\"plain\", {}, {n: 0})\n"
    "a = Text(\"q=\" + q.n)\n"
    "b = Text(\"r=\" + r.n)";

std::string bundle(const std::string& code, bool end = true) {
    Object s;
    s.set("name", "sales_total");
    s.set("code", code);
    return "]]>openui:content\n" + BUNDLE_PROGRAM + "\n]]>openui:scripts {\"count\":1}\n" +
           json::stringify(makeArray({makeObject(std::move(s))})) + "\n" + (end ? "]]>openui:end\n" : "");
}
}  // namespace

TEST("runtime: a script revision change refetches the query that uses the script, not the others") {
    auto sales = tool(R"({"n": 1})");
    auto plain = tool(R"({"n": 2})");
    auto tools = provider({{"sales_total", sales}, {"plain", plain}});
    Headless msg(RendererCallbacks{});
    msg.update(bundle("async () => 1"), false, Value(), tools);
    CHECK(msg.waitFor([&] { return textOf(msg.tree(), 1) == "r=2"; }));
    CHECK_EQ(sales->calls, 1);
    msg.update(bundle("async () => 2"), false, Value(), tools);
    CHECK(msg.waitFor([&] { return sales->calls == 2; }));
    msg.settled();
    CHECK_EQ(plain->calls, 1);
    msg.unmount();
}

TEST("runtime: isQueryLoading is true while a framed bundle with queries streams") {
    Headless msg(RendererCallbacks{});
    auto tools = provider({{"sales_total", tool(R"({"n": 1})")}, {"plain", tool(R"({"n": 2})")}});
    const RendererTree streaming = msg.update(bundle("async () => 1", false), true, Value(), tools);
    CHECK_EQ(streaming.isQueryLoading, true);
    // The same program unframed keeps its manager while streaming: nothing is loading.
    Headless bare(RendererCallbacks{});
    CHECK_EQ(bare.update(BUNDLE_PROGRAM, true, Value(), tools).isQueryLoading, false);
    msg.unmount();
    bare.unmount();
}

TEST("runtime: triggerAction and retry() do nothing while the bundle is blocked") {
    bool fail = true;
    auto sales = std::make_shared<Tool>();
    sales->result = [&fail] { return fail ? ToolResult::error("down") : ToolResult::ok(J(R"({"n": 1})")); };
    auto plain = tool(R"({"n": 2})");
    int actions = 0;
    RendererCallbacks cb;
    cb.onAction = [&](const ActionEvent&) { ++actions; };
    cb.onError = [](const std::vector<OpenUIError>&) {};
    Headless msg(cb);
    auto tools = provider({{"sales_total", sales}, {"plain", plain}});
    msg.update(bundle("async () => 1"), false, Value(), tools);
    CHECK(msg.waitFor([&] { return msg.tree().queryErrors.size() == 1; }));
    fail = false;

    // The next turn streams a framed bundle into the same message.
    msg.update(bundle("async () => 1", false), true, Value(), tools);
    trigger(msg.view(), *msg.scheduler, "hi", Value());
    msg.view().retry();
    msg.scheduler->run();  // setTimeout(0)
    CHECK_EQ(actions, 0);
    CHECK_EQ(sales->calls, 1);

    // Once it completes, both work.
    msg.update(bundle("async () => 1"), false, Value(), tools);
    trigger(msg.view(), *msg.scheduler, "hi", Value());
    CHECK_EQ(actions, 1);
    msg.view().retry();
    CHECK(msg.waitFor([&] { return sales->calls == 2; }));
    msg.unmount();
}

// Not ported (no C++ counterpart):
// - "tool lookup: a class instance's prototype methods are tools" and "an own tool named like a
//   prototype member is called": JavaScript object/prototype lookup of tool functions; C++
//   providers are explicit ToolProvider implementations.
// - "server rendering: reportOnServer ...": RendererRuntime has no reportOnServer (no SSR).
// - "port helpers: reactive marks the schema it returns": Zod schema marking.

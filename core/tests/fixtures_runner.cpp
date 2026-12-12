// SPDX-License-Identifier: MIT
// Runs the official OpenUI Lang 1.0 conformance fixtures (spec/fixtures/1.0) against openui_core.
// A port of lang-core's src/__tests__/conformance.test.ts: same summary, same comparison rules.
//
//   openui-fixtures <fixtures-dir> [--report FILE] [--filter SUBSTR]
//
// Exit status 0 when every case passes. interactions.json cases run through RendererRuntime with
// a headless driver (a port of lang-core's renderer/__tests__/headless.ts and
// conformance.interactions.test.ts).

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <vector>

#include "openui/edit.hpp"
#include "openui/evaluator.hpp"
#include "openui/form_validation.hpp"
#include "openui/js.hpp"
#include "openui/json.hpp"
#include "openui/parser.hpp"
#include "openui/runtime.hpp"

namespace fs = std::filesystem;
using namespace openui;

namespace {

std::string readFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

Value parseJson(const std::string& text) {
    std::string err;
    auto v = json::parse(text, &err);
    if (!v) throw std::runtime_error("bad JSON: " + err);
    return *v;
}

std::string canon(const Value& v) {
    json::StringifyOptions o;
    o.sortKeys = true;
    return json::stringify(v, o);
}
std::string show(const Value& v) {
    return json::stringify(v);
}
/// isDeepStrictEqual(json(a), json(b))
bool same(const Value& a, const Value& b) {
    if (a.isUndefined() || b.isUndefined()) return a.isUndefined() && b.isUndefined();
    return canon(a) == canon(b);
}

struct Library {
    Value schema;
    std::string root;
    std::shared_ptr<const CompiledSchema> compiled;
    std::map<std::string, std::set<std::string>> bindable;
    FunctionMap functions;
    std::map<std::string, std::vector<std::string>> actionParams;
};

Library loadLibrary(const fs::path& dir) {
    Library lib;
    const Value spec = parseJson(readFile(dir / "library.json"));
    lib.schema = spec.asObject().get("schema");
    lib.root = spec.asObject().get("root").asString();
    lib.compiled = compileSchema(lib.schema);
    const std::regex bindRe(R"((\w+)\??: \$binding<)");
    const Value comps = spec.asObject().get("components");
    if (comps.isObject()) {
        for (const auto& [name, c] : comps.asObject().entries()) {
            const std::string sig = js::toString(c.asObject().get("signature"));
            for (auto it = std::sregex_iterator(sig.begin(), sig.end(), bindRe); it != std::sregex_iterator(); ++it)
                lib.bindable[name].insert((*it)[1].str());
        }
    }
    const Value fns = lib.schema.asObject().get("functions");
    if (fns.isObject()) {
        for (const auto& [name, f] : fns.asObject().entries()) {
            RuntimeFunction rf;
            rf.schema = f;
            if (name == "Upper") {
                rf.fn = [](const Object& args) -> Value {
                    const Value t = args.get("text");
                    return js::toUpperCase(t.isNullish() ? std::string() : js::toString(t));
                };
            } else {
                rf.fn = [](const Object&) -> Value { return Value(); };
            }
            lib.functions[name] = rf;
        }
    }
    const Value actions = lib.schema.asObject().get("actions");
    if (actions.isObject()) {
        for (const auto& [name, a] : actions.asObject().entries()) {
            const Value props = a.isObject() && a.asObject().get("params").isObject()
                                    ? a.asObject().get("params").asObject().get("properties")
                                    : Value();
            lib.actionParams[name] = props.isObject() ? props.asObject().keys() : std::vector<std::string>{};
        }
    }
    return lib;
}

using Ev = std::function<Value(const AstPtr&)>;
Value summarize(const Value& v, const Ev& ev, const Library& lib);

Value summarizeStep(const ActionStep& s, const Ev& ev, const Library& lib) {
    Object o;
    Array args;
    switch (s.type) {
        case ActionStep::Type::ContinueConversation:
            o.set("action", "ToAssistant");
            args.push_back(s.message);
            if (!s.context.isNullish()) args.push_back(s.context);
            break;
        case ActionStep::Type::OpenUrl:
            o.set("action", "OpenUrl");
            args.push_back(s.url);
            break;
        case ActionStep::Type::Set: {
            o.set("action", "Set");
            args.push_back(s.target);
            const Value v = ev(s.valueAst);
            args.push_back(v.isNullish() ? Value(nullptr) : v);
            break;
        }
        case ActionStep::Type::Reset:
            o.set("action", "Reset");
            for (const auto& t : s.targets) args.push_back(t);
            break;
        case ActionStep::Type::Run:
            o.set("action", "Run");
            args.push_back(s.statementId);
            break;
        case ActionStep::Type::Custom: {
            o.set("action", s.name);
            auto it = lib.actionParams.find(s.name);
            const auto keys = it != lib.actionParams.end() ? it->second : s.params.keys();
            for (const auto& k : keys) args.push_back(summarize(s.params.get(k), ev, lib));
            break;
        }
    }
    o.set("args", makeArray(std::move(args)));
    return makeObject(std::move(o));
}

Value summarize(const Value& v, const Ev& ev, const Library& lib) {
    if (v.isNullish()) return nullptr;
    if (!v.isObjectLike()) return v;
    if (v.isArray()) {
        Array out;
        for (const auto& x : v.asArray()) out.push_back(summarize(x, ev, lib));
        return makeArray(std::move(out));
    }
    if (v.isElement()) {
        const Element& el = v.asElement();
        Object props;
        for (const auto& [k, pv] : el.props.entries()) {
            Value s = summarize(pv, ev, lib);
            if (!s.isNull()) props.set(k, std::move(s));
        }
        Object o;
        o.set("type", el.typeName);
        o.set("props", makeObject(std::move(props)));
        return makeObject(std::move(o));
    }
    if (v.isPlan()) {
        Array actions;
        for (const auto& s : v.asPlan().steps) actions.push_back(summarizeStep(*s, ev, lib));
        Object o;
        o.set("actions", makeArray(std::move(actions)));
        return makeObject(std::move(o));
    }
    if (v.isBinding()) {
        Object o;
        o.set("$binding", v.asBinding().target);
        return makeObject(std::move(o));
    }
    if (v.isAst()) return summarize(parseJson(json::stringify(v)), ev, lib);
    Object out;
    for (const auto& [k, pv] : v.asObject().entries()) out.set(k, summarize(pv, ev, lib));
    return makeObject(std::move(out));
}

struct Actual {
    ElementPtr tree;
    Value root, errors, errorObjects, unresolved, orphans, incomplete, state, statements;
};

Value strings(const std::vector<std::string>& xs) {
    Array a;
    for (const auto& x : xs) a.emplace_back(x);
    return makeArray(std::move(a));
}

Actual evaluateResult(const ParseResult& result, const Library& lib) {
    const Object state = result.stateDeclarations;
    EvaluationContext ctx;
    ctx.getState = [&](const std::string& name) {
        const Value v = state.get(name);
        return v.isNullish() ? Value(nullptr) : v;
    };
    ctx.resolveRef = [&](const std::string& name) -> Value {
        for (const auto& q : result.queryStatements)
            if (q.statementId == name) return q.defaultsAst ? evaluate(q.defaultsAst, ctx) : Value(nullptr);
        for (const auto& m : result.mutationStatements)
            if (m.statementId == name) {
                Object o;
                o.set("status", "idle");
                o.set("data", nullptr);
                o.set("error", nullptr);
                return makeObject(std::move(o));
            }
        return nullptr;
    };
    ctx.functions = &lib.functions;
    ctx.actions = lib.schema.asObject().get("actions");
    SchemaContext sc;
    sc.isReactive = [&](const std::string& comp, const std::string& prop) {
        auto it = lib.bindable.find(comp);
        return it != lib.bindable.end() && it->second.count(prop) > 0;
    };
    std::vector<OpenUIError> runtimeErrors;
    Actual a;
    a.tree = evaluateRoot(result, ctx, sc, &runtimeErrors);
    a.root =
        summarize(a.tree ? Value(a.tree) : Value(nullptr), [&](const AstPtr& ast) { return evaluate(ast, ctx); }, lib);
    Array objects, errs;
    for (const auto& e : result.meta.errors) {
        Object o;
        o.set("source", "parser");
        o.set("code", e.code);
        o.set("component", e.component);
        if (!e.path.empty()) o.set("path", e.path);
        o.set("message", e.message);
        if (e.statementId) o.set("statementId", *e.statementId);
        if (e.warning) o.set("severity", "warning");
        objects.push_back(makeObject(std::move(o)));
    }
    for (const auto& e : runtimeErrors) objects.push_back(e.toValue());
    for (const auto& o : objects) {
        Object e;
        e.set("code", o.asObject().get("code"));
        const Value sid = o.asObject().get("statementId");
        if (!sid.isUndefined()) e.set("statementId", sid);
        errs.push_back(makeObject(std::move(e)));
    }
    a.errorObjects = makeArray(std::move(objects));
    a.errors = makeArray(std::move(errs));
    a.unresolved = strings(result.meta.unresolved);
    a.orphans = strings(result.meta.orphaned);
    a.incomplete = result.meta.incomplete;
    a.state = parseJson(json::stringify(makeObject(state)));
    return a;
}

bool claims(const Array& expected, const Array& actual) {
    std::vector<Value> pool(actual.begin(), actual.end());
    std::vector<Value> want(expected.begin(), expected.end());
    std::stable_sort(want.begin(), want.end(),
                     [](const Value& a, const Value& b) { return a.asObject().size() > b.asObject().size(); });
    for (const auto& e : want) {
        auto it = std::find_if(pool.begin(), pool.end(), [&](const Value& a) {
            for (const auto& [k, v] : e.asObject().entries()) {
                Value got = a.isObject() ? a.asObject().get(k) : Value();
                if (got.isNullish()) got = nullptr;
                if (!same(v, got)) return false;
            }
            return true;
        });
        if (it == pool.end()) return false;
        pool.erase(it);
    }
    return true;
}

Value asSet(const Value& v) {
    if (!v.isArray()) return v;
    std::set<std::string> s;
    for (const auto& x : v.asArray()) s.insert(js::toString(x));
    Array out;
    for (const auto& x : s) out.emplace_back(x);
    return makeArray(std::move(out));
}

std::vector<std::string> check(const std::string& id, const Value& expected, const ParseResult& result,
                               const Library& lib, const Value& statements = Value()) {
    Actual a = evaluateResult(result, lib);
    a.statements = statements;
    const Object& exp = expected.asObject();
    std::vector<std::string> diffs;
    auto field = [&](const std::string& k) -> Value {
        if (k == "root") return a.root;
        if (k == "errors") return a.errors;
        if (k == "unresolved") return a.unresolved;
        if (k == "orphans") return a.orphans;
        if (k == "incomplete") return a.incomplete;
        if (k == "state") return a.state;
        if (k == "statements") return a.statements;
        return a.errorObjects;
    };
    const std::vector<std::string> keys = {"root",       "errors", "unresolved", "orphans",
                                           "incomplete", "state",  "statements", "errorObjects"};
    const std::set<std::string> optional = {"state", "statements", "errorObjects"};
    for (const auto& k : keys) {
        if (!exp.has(k) && optional.count(k)) continue;
        const Value want = exp.get(k);
        const Value got = field(k);
        bool ok = false;
        if (k == "errors") {
            ok = want.isArray() && got.isArray() && want.asArray().size() == got.asArray().size() &&
                 claims(want.asArray(), got.asArray());
        } else if (k == "errorObjects") {
            ok = want.isArray() && claims(want.asArray(), got.asArray());
        } else if (k == "unresolved" || k == "orphans") {
            ok = same(asSet(want), asSet(got));
        } else {
            ok = same(want, got);
        }
        if (!ok)
            diffs.push_back(k + ": expected " + (want.isUndefined() ? "undefined" : show(want)) + ", got " +
                            (got.isUndefined() ? "undefined" : show(got)));
    }
    if (id.find("-roundtrip-") != std::string::npos && a.tree) {
        const std::string text = jsonToOpenUI(*a.tree, *lib.compiled);
        const auto again = evaluateResult(*Parser(lib.compiled, lib.root).parse(text), lib).root;
        if (!same(again, exp.get("root")))
            diffs.push_back("roundtrip: " + json::quote(text) + " parses to " + show(again));
    }
    return diffs;
}

std::vector<std::string> runProgram(const std::string& id, const fs::path& dir, const Library& lib) {
    const Value expected = parseJson(readFile(dir / "expected.json"));
    const Parser parser(lib.compiled, lib.root);
    if (fs::exists(dir / "chunks.json")) {
        const Value chunks = parseJson(readFile(dir / "chunks.json"));
        StreamParser sp(lib.compiled, lib.root);
        std::string joined;
        const Array& arr = chunks.asArray();
        for (std::size_t i = 0; i < arr.size(); ++i) {
            sp.push(arr[i].asString(), i + 1 == arr.size());
            joined += arr[i].asString();
        }
        std::vector<std::string> diffs;
        for (const auto& d : check(id, expected, *sp.result(true), lib)) diffs.push_back("streamed " + d);
        for (const auto& d : check(id, expected, *parser.parse(joined), lib)) diffs.push_back("batch " + d);
        return diffs;
    }
    const std::string input = readFile(dir / "input.oui");
    if (!fs::exists(dir / "patch.oui")) return check(id, expected, *parser.parse(input), lib);
    const std::string merged = mergeStatements(input, readFile(dir / "patch.oui"));
    Array statements;
    const std::regex stmtRe(R"(^(\$?\w+)\s*=(?!=))");
    std::size_t start = 0;
    while (start <= merged.size()) {
        const auto nl = merged.find('\n', start);
        const std::string line = merged.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        std::smatch m;
        if (std::regex_search(line, m, stmtRe)) statements.emplace_back(m[1].str());
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    return check(id, expected, *parser.parse(merged), lib, makeArray(std::move(statements)));
}

std::vector<std::string> runValidation(const fs::path& dir) {
    const Value spec = parseJson(readFile(dir / "validation.json"));
    std::vector<std::string> diffs;
    const Value casesV = spec.asObject().get("cases");
    const Array& cases = casesV.asArray();
    for (std::size_t i = 0; i < cases.size(); ++i) {
        const Object& c = cases[i].asObject();
        const auto err = validate(c.get("value"), parseStructuredRules(c.get("rules")));
        const bool valid = c.get("valid").isBool() && c.get("valid").asBool();
        if (err.has_value() != valid) continue;
        diffs.push_back("case " + std::to_string(i) + " " + show(c.get("rules")) + " " + show(c.get("value")) +
                        ": got " + (err ? json::quote(*err) : std::string("undefined")));
    }
    return diffs;
}

// ─── interactions.json: the headless driver ───

/// lang-core's createHeadlessRenderer: render → mount (first time) or commit → render, and a
/// re-render scheduled once per store or query notification.
class HeadlessRenderer {
public:
    HeadlessRenderer(RendererOptions options, std::shared_ptr<ManualScheduler> scheduler)
        : scheduler_(std::move(scheduler)), runtime_(std::move(options)) {
        runtime_.subscribe([this] { schedule(); });
    }
    ~HeadlessRenderer() { unmount(); }

    void update(std::string response, bool isStreaming) {
        if (ended_) return;
        response_ = std::move(response);
        streaming_ = isStreaming;
        has_ = true;
        render();
    }
    RendererRuntime& runtime() { return runtime_; }
    void unmount() {
        if (ended_) return;
        ended_ = true;
        runtime_.unmount();
    }

private:
    void schedule() {
        if (ended_ || pending_) return;
        pending_ = true;
        scheduler_->post([this] {
            pending_ = false;
            if (!ended_ && has_) render();
        });
    }
    void render() {
        runtime_.render(&response_, streaming_);
        if (!mounted_) {
            mounted_ = true;
            runtime_.mount();
        } else {
            runtime_.commit();
        }
        runtime_.render(&response_, streaming_);
    }

    std::shared_ptr<ManualScheduler> scheduler_;
    RendererRuntime runtime_;
    std::string response_;
    bool streaming_ = false, has_ = false, mounted_ = false, ended_ = false, pending_ = false;
};

/// JSON round trip: what the reference compares (undefined becomes null).
Value jsonOf(const Value& v) {
    if (v.isUndefined()) return nullptr;
    return parseJson(json::stringify(v));
}

struct Handlers {
    std::map<std::string, std::function<void(std::function<void()>)>> clicks;
    std::map<std::string, std::function<void(const std::string&)>> inputs;
};

/// Walk the evaluated tree as react-lang's test renderers render it: Form renders its children
/// under its name, Input and Button register handlers, any other component renders all its props.
Handlers handlersOf(RendererRuntime& rt) {
    Handlers h;
    std::function<void(const Value&, const std::optional<std::string>&)> visit =
        [&](const Value& value, const std::optional<std::string>& formName) {
            if (value.isArray()) {
                for (const auto& item : value.asArray()) visit(item, formName);
                return;
            }
            if (!value.isElement()) return;
            const Element& node = value.asElement();
            const Object& p = node.props;
            const std::string id = node.statementId.value_or("");
            if (node.typeName == "Form") {
                const Value& n = p.get("name");
                visit(p.get("children"), n.isUndefined() ? std::nullopt : std::optional<std::string>(js::toString(n)));
                return;
            }
            if (node.typeName == "Input") {
                const std::string name = js::toString(p.get("name"));
                const Value bound = p.get("value");
                h.inputs[id] = [&rt, name, bound, formName](const std::string& text) {
                    StateField field = rt.resolveStateField(name, bound, formName);
                    if (field.isReactive)
                        field.setValue(text);
                    else
                        rt.setFieldValue(formName, std::string("input"), name, text);
                };
                return;
            }
            if (node.typeName == "Button") {
                const Value label = p.get("label");
                const Value action = p.get("action");
                h.clicks[id] = [&rt, label, action, formName](std::function<void()> done) {
                    rt.triggerAction(label.isString() ? label.asString() : std::string(), formName, action,
                                     std::move(done));
                };
                return;
            }
            for (const auto& [k, v] : p.entries()) visit(v, formName);
        };
    const ElementPtr root = rt.tree().root;
    if (root) visit(Value(root), std::nullopt);
    return h;
}

std::vector<std::string> runInteractions(const fs::path& dir, const std::shared_ptr<const RuntimeLibrary>& lib) {
    const std::string program = readFile(dir / "input.oui");
    const Value spec = parseJson(readFile(dir / "interactions.json"));
    const Array& steps = spec.asObject().get("interactions").asArray();
    const Value& expected = spec.asObject().get("expected");

    Array events, toolCalls;
    auto tools = std::make_shared<FunctionToolProvider>();
    auto setTool = [&](const std::string& name, const Value& result) {
        const Value r = jsonOf(result);
        tools->add(name, [&toolCalls, name, r](const Object& args, ToolCallback done) {
            Object call;
            call.set("tool", name);
            call.set("args", jsonOf(makeObject(args)));
            toolCalls.push_back(makeObject(std::move(call)));
            done(ToolResult::ok(r));
        });
    };
    std::size_t i = 0;
    for (; i < steps.size() && steps[i].asObject().has("tool"); ++i)
        setTool(steps[i].asObject().get("tool").asString(), steps[i].asObject().get("result"));

    auto scheduler = std::make_shared<ManualScheduler>();
    RendererOptions options;
    options.library = lib;
    options.scheduler = scheduler;
    options.toolProvider = [tools]() -> std::shared_ptr<ToolProvider> { return tools; };
    options.callbacks = [&events] {
        RendererCallbacks cb;
        cb.onAction = [&events](const ActionEvent& e) { events.push_back(e.toValue()); };
        return cb;
    };
    std::vector<std::string> diffs;
    HeadlessRenderer renderer(options, scheduler);
    auto settle = [&] {
        for (int k = 0; k < 5; ++k) scheduler->run();
    };
    renderer.update(program, false);
    settle();
    for (; i < steps.size(); ++i) {
        const Object& s = steps[i].asObject();
        if (s.has("tool")) {
            setTool(s.get("tool").asString(), s.get("result"));
            continue;
        }
        Handlers h = handlersOf(renderer.runtime());
        if (s.has("type")) {
            const Array& t = s.get("type").asArray();
            const std::string id = t[0].asString();
            auto it = h.inputs.find(id);
            if (it == h.inputs.end()) {
                diffs.push_back("step " + std::to_string(i) + ": nothing rendered for " + id);
                break;
            }
            it->second(t[1].asString());
        } else {
            const std::string id = s.get("click").asString();
            auto it = h.clicks.find(id);
            if (it == h.clicks.end()) {
                diffs.push_back("step " + std::to_string(i) + ": nothing rendered for " + id);
                break;
            }
            bool finished = false;
            it->second([&finished] { finished = true; });
            // `await handler()`: run until the plan finished.
            for (int k = 0; k < 1000 && !finished; ++k)
                if (scheduler->run() == 0) break;
        }
        settle();
    }

    const Value want = expected.asObject().get("events");
    bool eventsOk = true;
    if (want.isArray()) {
        eventsOk = want.asArray().size() == events.size();
        for (std::size_t k = 0; eventsOk && k < events.size(); ++k)
            for (const auto& [key, v] : want.asArray()[k].asObject().entries())
                if (!same(jsonOf(v), jsonOf(events[k].asObject().get(key)))) eventsOk = false;
    } else {
        eventsOk = events.empty();
    }
    if (!eventsOk)
        diffs.push_back("events: expected " + show(want.isUndefined() ? makeArray({}) : want) + ", got " +
                        show(jsonOf(makeArray(events))));
    const Value& state = expected.asObject().get("state");
    if (state.isObject())
        for (const auto& [key, v] : state.asObject().entries()) {
            const Value got = renderer.runtime().store().get(key);
            if (!same(jsonOf(v), jsonOf(got)))
                diffs.push_back("state " + key + ": expected " + show(v) + ", got " + show(jsonOf(got)));
        }
    Array calls;
    for (std::size_t k = 0; k < toolCalls.size(); ++k)
        if (k == 0 || !same(toolCalls[k], toolCalls[k - 1])) calls.push_back(toolCalls[k]);
    const Value& wantCalls = expected.asObject().get("toolCalls");
    if (!wantCalls.isUndefined() && !same(jsonOf(wantCalls), makeArray(calls)))
        diffs.push_back("toolCalls: expected " + show(wantCalls) + ", got " + show(makeArray(calls)));
    renderer.unmount();
    return diffs;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: openui-fixtures <fixtures-dir> [--report FILE] [--filter SUBSTR]\n";
        return 2;
    }
    const fs::path root = argv[1];
    std::string reportPath, filter;
    for (int i = 2; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        if (a == "--report")
            reportPath = argv[i + 1];
        else if (a == "--filter")
            filter = argv[i + 1];
    }
    const Library lib = loadLibrary(root);
    const auto runtimeLib = RuntimeLibrary::fromJson(parseJson(readFile(root / "library.json")));
    std::vector<fs::path> areas;
    for (const auto& e : fs::directory_iterator(root))
        if (e.is_directory()) areas.push_back(e.path());
    std::sort(areas.begin(), areas.end());
    Object report;
    int pass = 0, fail = 0;
    for (const auto& area : areas) {
        std::vector<fs::path> cases;
        for (const auto& e : fs::directory_iterator(area))
            if (e.is_directory()) cases.push_back(e.path());
        std::sort(cases.begin(), cases.end());
        for (const auto& dir : cases) {
            const std::string id = area.filename().string() + "/" + dir.filename().string();
            if (!filter.empty() && id.find(filter) == std::string::npos) continue;
            std::vector<std::string> diffs;
            try {
                diffs = fs::exists(dir / "validation.json") ? runValidation(dir) : runProgram(id, dir, lib);
            } catch (const std::exception& e) {
                diffs.push_back(std::string("exception: ") + e.what());
            }
            Object r;
            if (diffs.empty()) {
                ++pass;
                r.set("status", "pass");
                std::cout << "PASS " << id << "\n";
            } else {
                ++fail;
                r.set("status", "fail");
                Array ds;
                for (const auto& d : diffs) ds.emplace_back(d);
                r.set("diffs", makeArray(std::move(ds)));
                std::cout << "FAIL " << id << "\n";
                for (const auto& d : diffs) std::cout << "    " << d << "\n";
            }
            report.set(id, makeObject(std::move(r)));
            if (!fs::exists(dir / "interactions.json")) continue;
            const std::string iid = id + "#interactions";
            std::vector<std::string> idiffs;
            try {
                idiffs = runInteractions(dir, runtimeLib);
            } catch (const std::exception& e) {
                idiffs.push_back(std::string("exception: ") + e.what());
            }
            Object ir;
            ir.set("status", idiffs.empty() ? "pass" : "fail");
            if (idiffs.empty()) {
                ++pass;
                std::cout << "PASS " << iid << "\n";
            } else {
                ++fail;
                Array ds;
                for (const auto& d : idiffs) ds.emplace_back(d);
                ir.set("diffs", makeArray(std::move(ds)));
                std::cout << "FAIL " << iid << "\n";
                for (const auto& d : idiffs) std::cout << "    " << d << "\n";
            }
            report.set(iid, makeObject(std::move(ir)));
        }
    }
    std::cout << pass << "/" << (pass + fail) << " fixtures pass\n";
    if (!reportPath.empty()) {
        json::StringifyOptions o;
        o.indent = 2;
        std::ofstream(reportPath) << json::stringify(makeObject(std::move(report)), o) << "\n";
    }
    return fail == 0 ? 0 : 1;
}

// SPDX-License-Identifier: MIT
// A port of lang-core runtime/renderer/{runtime,actions,state,errors,tools,functions}.ts and
// runtime/{state-field,field-validator}.ts. React-style memo slots become generation counters:
// every derived part has a generation that changes exactly when lang-core's would get a new
// identity, and commit steps key on those.
#include "openui/runtime.hpp"

#include <algorithm>
#include <regex>
#include <sstream>

#include "openui/js.hpp"
#include "openui/json.hpp"

namespace openui {

// ─── Library ───

bool RuntimeLibrary::isReactive(const std::string& component, const std::string& prop) const {
    auto it = bindable.find(component);
    return it != bindable.end() && it->second.count(prop) > 0;
}

SchemaContext RuntimeLibrary::schemaContext() const {
    SchemaContext ctx;
    ctx.isReactive = [this](const std::string& c, const std::string& p) { return isReactive(c, p); };
    return ctx;
}

std::shared_ptr<RuntimeLibrary> RuntimeLibrary::fromJson(const Value& j) {
    auto lib = std::make_shared<RuntimeLibrary>();
    const Object empty;
    const Object& o = j.isObject() ? j.asObject() : empty;
    lib->schema = o.get("schema");
    lib->compiled = compileSchema(lib->schema);
    const Value& root = o.get("root");
    if (root.isString()) lib->root = root.asString();
    lib->spec = o.get("spec");
    lib->promptOptions = o.get("promptOptions");
    // Components with signatures: the spec's (a dump) or the top-level map (a fixture library).
    const Value& specComponents = lib->spec.isObject() ? lib->spec.asObject().get("components") : Value();
    const Value& components = specComponents.isObject() ? specComponents : o.get("components");
    static const std::regex bindingProp(R"((\w+)\??: \$binding<)");
    if (components.isObject()) {
        for (const auto& [name, c] : components.asObject().entries()) {
            lib->componentNames.push_back(name);
            const Value& sig = c.isObject() ? c.asObject().get("signature") : Value();
            if (!sig.isString()) continue;
            const std::string& s = sig.asString();
            for (auto it = std::sregex_iterator(s.begin(), s.end(), bindingProp); it != std::sregex_iterator(); ++it)
                lib->bindable[name].insert((*it)[1].str());
        }
    } else if (lib->compiled) {
        lib->componentNames = lib->compiled->componentOrder;
    }
    return lib;
}

// ─── Events and fields ───

Value ActionEvent::toValue() const {
    Object o;
    o.set("type", type);
    o.set("params", makeObject(params));
    o.set("humanFriendlyMessage", humanFriendlyMessage);
    if (!formState.isUndefined()) o.set("formState", formState);
    if (formName) o.set("formName", *formName);
    return makeObject(std::move(o));
}

Value unwrapFieldValue(const Value& v) {
    if (v.isObject() && v.asObject().has("value")) return v.asObject().get("value");
    return v;
}

std::optional<std::string> FieldValidator::fieldError(const std::string& name) const {
    auto it = errors_.find(name);
    return it == errors_.end() ? std::nullopt : it->second;
}

bool FieldValidator::validateField(const std::string& name, const Value& value, const std::vector<ParsedRule>& rules) {
    const std::optional<std::string> error = validate(value, rules);
    auto it = errors_.find(name);
    const bool same = it != errors_.end() ? it->second == error : !error.has_value();
    if (!same) {
        errors_[name] = error;
        if (onChange) onChange();
    }
    return !error;
}

void FieldValidator::registerField(const std::string& name, std::vector<ParsedRule> rules,
                                   std::function<Value()> getValue) {
    for (auto& [n, reg] : fields_)
        if (n == name) {
            reg = {std::move(rules), std::move(getValue)};
            return;
        }
    fields_.emplace_back(name, Registration{std::move(rules), std::move(getValue)});
}

void FieldValidator::unregisterField(const std::string& name) {
    fields_.erase(std::remove_if(fields_.begin(), fields_.end(), [&](const auto& f) { return f.first == name; }),
                  fields_.end());
}

bool FieldValidator::validateForm() {
    bool allValid = true;
    std::map<std::string, std::optional<std::string>> next;
    for (const auto& [name, reg] : fields_) {
        Value value = reg.getValue ? reg.getValue() : Value();
        if (value.isObject() && value.asObject().has("value") && value.asObject().has("componentType"))
            value = value.asObject().get("value");
        auto error = validate(value, reg.rules);
        if (error) allValid = false;
        next[name] = std::move(error);
    }
    errors_ = std::move(next);
    if (onChange) onChange();
    return allValid;
}

void FieldValidator::clearFieldError(const std::string& name) {
    auto it = errors_.find(name);
    if (it == errors_.end() || !it->second) return;
    it->second.reset();
    if (onChange) onChange();
}

// ─── Error reporter ───

namespace {

const char* RELIABILITY_DOCS_URL = "https://www.openui.com/docs/openui-lang/reliability";

OpenUIError renderErrorOf(const RenderFailure& f) {
    OpenUIError e;
    e.source = "runtime";
    e.code = "render-error";
    e.component = f.component;
    e.message = "Component " + f.component + " render failed: " + f.message;
    return e;
}

}  // namespace

std::string ErrorReporter::formatErrorsMessage(const std::vector<OpenUIError>& errors) {
    std::string out =
        "[openui] Rendered with " + std::to_string(errors.size()) + " error" + (errors.size() == 1 ? "" : "s") + ":";
    for (const auto& e : errors) out += "\n  - " + e.source + "/" + e.code + ": " + e.message;
    out += std::string("\nSee ") + RELIABILITY_DOCS_URL + " for how to fix and prevent these errors.";
    return out;
}

void ErrorReporter::report(const Input& in, const std::function<void(const std::vector<OpenUIError>&)>& onError) {
    if (in.isStreaming) {
        // Clear stale errors so correction-loop consumers get a clean signal while the next
        // response is generated.
        if (!lastErrorKey_.empty()) {
            lastErrorKey_.clear();
            if (onError) onError({});
        }
        return;
    }
    std::vector<OpenUIError> errors;
    if (in.parseError) errors.push_back(*in.parseError);
    const bool hasResponse = in.response && !in.response->empty();
    if (hasResponse && (!in.result || in.result->meta.statementCount == 0) && !in.parseError) {
        OpenUIError e;
        e.source = "parser";
        e.code = "parse-failed";
        e.message = "Response could not be parsed as valid openui-lang";
        const std::string root = in.library && !in.library->root.empty() ? in.library->root : "Root";
        e.hint = "The entire response must be valid openui-lang code starting with root = " + root + "(...)";
        errors.push_back(std::move(e));
    }
    if (in.result && !in.result->meta.errors.empty() && in.library) {
        auto enriched = enrichErrors(in.result->meta.errors, in.library->schema, in.library->componentNames);
        errors.insert(errors.end(), enriched.begin(), enriched.end());
    }
    errors.insert(errors.end(), in.runtimeErrors.begin(), in.runtimeErrors.end());
    for (const auto& [owner, error] : renderErrors_)
        if (in.settled || !afterStream_.count(owner)) errors.push_back(error);
    if (in.settled) afterStream_.clear();
    errors.insert(errors.end(), in.queryErrors.begin(), in.queryErrors.end());

    const std::string key = json::stringify(errorsToValue(errors));
    // lang-core's first key is "" (no report yet); "[]" then differs from it, so an empty list is
    // delivered once.
    if (key == lastErrorKey_) return;
    lastErrorKey_ = key;
    if (onError) onError(errors);
}

bool ErrorReporter::setRenderError(const void* owner, const std::optional<RenderFailure>& failure, bool isStreaming) {
    auto find = [&] {
        return std::find_if(renderErrors_.begin(), renderErrors_.end(),
                            [&](const auto& e) { return e.first == owner; });
    };
    if (!failure) {
        failedWhileStreaming_.erase(owner);
        afterStream_.erase(owner);
        auto it = find();
        if (it == renderErrors_.end()) return false;
        renderErrors_.erase(it);
        return true;
    }
    if (isStreaming) {
        failedWhileStreaming_.insert(owner);
        afterStream_.erase(owner);
        auto it = find();
        if (it == renderErrors_.end()) return false;
        renderErrors_.erase(it);
        return true;
    }
    if (failedWhileStreaming_.erase(owner)) afterStream_.insert(owner);
    OpenUIError error = renderErrorOf(*failure);
    auto it = find();
    if (it != renderErrors_.end()) {
        if (it->second.message == error.message) return false;
        it->second = std::move(error);  // Map.set keeps the key's position
        return true;
    }
    renderErrors_.emplace_back(owner, std::move(error));
    return true;
}

void ErrorReporter::clearRenderErrors() {
    renderErrors_.clear();
    failedWhileStreaming_.clear();
    afterStream_.clear();
}

// ─── Tool provider adapter (tools.ts createToolProvider) ───

namespace {

class LiveToolProvider final : public ToolProvider {
public:
    explicit LiveToolProvider(std::function<std::shared_ptr<ToolProvider>()> read) : read_(std::move(read)) {}
    void callTool(const std::string& name, const Object& args, ToolCallback done) override {
        auto input = read_ ? read_() : nullptr;
        if (!input) {
            done(ToolResult::error("[openui] toolProvider is null"));
            return;
        }
        input->callTool(name, args, std::move(done));
    }

private:
    std::function<std::shared_ptr<ToolProvider>()> read_;
};

}  // namespace

// ─── Runtime ───

struct RendererRuntime::Impl {
    RendererOptions opt;
    std::shared_ptr<const RuntimeLibrary> lib;
    SchemaContext schemaCtx;
    StreamParser parser;
    Store store;
    std::shared_ptr<ToolProvider> toolProvider;
    ErrorReporter reporter;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    // Store lifecycle (state.ts createStoreLifecycle)
    bool initializing = false;
    std::optional<std::string> initKey;
    std::optional<std::uint64_t> lastInitSnapshot;  // store version; nullopt: null
    std::optional<Store::ListenerId> stopListening;

    struct Settled {
        std::optional<std::string> revision;
        std::set<std::string> names;
    } settled;
    std::vector<OpenUIError> runtimeErrors;

    // ── memo slots ──
    struct {
        bool valid = false;
        bool hasResponse = false;
        std::string response;
        bool streaming = false;
        ResponseBundle value;
    } bundleMemo;

    struct {
        bool valid = false;
        std::string program;
        std::optional<std::string> error;
        bool streaming = false;
        ParseResultPtr result;
        std::optional<OpenUIError> parseError;
        std::uint64_t gen = 0;
    } parsedMemo;

    std::shared_ptr<QueryManager> qm;
    bool qmValid = false;
    bool qmHasProvider = false;
    std::uint64_t qmGen = 0;

    EvaluationContext ctx;
    std::uint64_t ctxGen = 0;

    struct {
        bool valid = false;
        std::optional<std::string> revision;
        std::set<std::string> names;
        std::uint64_t gen = 0;
        QueryManager::ExtraDeps fn;
    } scriptDepsMemo;

    struct Evaluated {
        ElementPtr root;
        /// 0: null; "r": the raw result; "e": a new evaluated result.
        std::string resultKey;
        std::vector<OpenUIError> runtimeErrors;
    };
    struct {
        bool valid = false;
        std::string key;
        Evaluated value;
        std::uint64_t gen = 0;
    } evaluatedMemo;

    struct {
        bool valid = false;
        std::string key;
        std::vector<OpenUIError> value;
        std::uint64_t gen = 0;
    } queryErrorsMemo;

    struct {
        bool valid = false;
        std::string key;
        RendererTree value;
        std::uint64_t gen = 0;
    } treeMemo;

    struct Frame {
        bool blocked = false;
        std::string program;
        ParseResultPtr result;
        std::uint64_t resultKey = 0;  // 0: null
        std::optional<OpenUIError> parseError;
        bool inputStreaming = false;
        bool bundleBlocked = false;
        std::uint64_t scriptDepsGen = 0;
        QueryManager::ExtraDeps scriptDeps;
        Value initialState;
        std::string initialStateKey;
        std::shared_ptr<QueryManager> qm;
        std::uint64_t qmGen = 0;
        std::uint64_t ctxGen = 0;
        Evaluated evaluated;
        std::uint64_t evaluatedGen = 0;
        Value querySnapshot;
        std::uint64_t querySnapshotVersion = 0;
        std::vector<OpenUIError> querySnapshotErrors;
    };
    std::optional<Frame> last;
    std::string lastOutKey;
    std::uint64_t outGen = 0;
    std::uint64_t committedOutGen = 0;
    bool hasCommittedOut = false;
    std::optional<std::pair<std::uint64_t, std::string>> evaluatedSnapshots;  // store version, qm key
    std::uint64_t evaluations = 0;

    // ── lifecycle ──
    bool mounted = false;
    std::map<ListenerId, std::function<void()>> listeners;
    ListenerId nextListener = 1;
    struct Attached {
        std::shared_ptr<QueryManager> qm;
        QueryManager::ListenerId sub;
    };
    std::optional<Attached> attached;
    std::optional<Store::ListenerId> releaseStore;
    std::map<std::string, std::optional<std::string>> stepKeys;
    std::optional<Frame> committed;
    bool reportQueued = false;
    bool reportSkipped = false;

    explicit Impl(RendererOptions o)
        : opt(std::move(o)), lib(opt.library), schemaCtx(lib->schemaContext()), parser(lib->compiled, lib->root) {
        auto read = opt.toolProvider;
        toolProvider = std::make_shared<LiveToolProvider>(read);
    }

    ~Impl() { *alive = false; }

    RendererCallbacks callbacks() const { return opt.callbacks ? opt.callbacks() : RendererCallbacks{}; }

    void notify() {
        std::vector<std::function<void()>> current;
        for (const auto& [id, l] : listeners) current.push_back(l);
        for (const auto& l : current) l();
    }

    /// One commit step: runs when its key changed. The key is recorded before running.
    template <typename F>
    void step(const char* name, const std::string& key, F&& run) {
        auto& slot = stepKeys[name];
        if (slot && *slot == key) return;
        slot = key;
        run();
    }

    // ── field access (state.ts createFieldAccess) ──

    Value getFieldValue(const std::optional<std::string>& formName, const std::string& name) const {
        if (!formName || formName->empty()) return unwrapFieldValue(store.get(name));
        const Value& formData = store.get(*formName);
        if (!formData.isObject()) return Value();
        return unwrapFieldValue(formData.asObject().get(name));
    }

    void setFieldValue(const std::optional<std::string>& formName, const std::optional<std::string>& componentType,
                       const std::string& name, const Value& value, bool save) {
        Object wrapped;
        wrapped.set("value", value);
        wrapped.set("componentType", componentType ? Value(*componentType) : Value());
        if (!formName || formName->empty()) {
            store.set(name, makeObject(std::move(wrapped)));
        } else {
            const Value& raw = store.get(*formName);
            Object formData = raw.isObject() ? raw.asObject() : Object{};
            formData.set(name, makeObject(std::move(wrapped)));
            store.set(*formName, makeObject(std::move(formData)));
        }
        if (save) {
            if (auto cb = callbacks().onStateUpdate) cb(store.snapshot());
        }
    }

    Value getFormPayload(const std::optional<std::string>& formName) const {
        if (formName && !formName->empty()) {
            const Value& raw = store.get(*formName);
            if (raw.isObject()) {
                Object o;
                o.set(*formName, raw);
                return makeObject(std::move(o));
            }
        }
        return store.snapshot();
    }

    void initializeStore(const ParseResultPtr& result, const Value& initialState) {
        const bool hasDecls = result != nullptr;
        if (!hasDecls && initialState.isUndefined()) return;
        const std::string key = (hasDecls ? json::stringify(makeObject(result->stateDeclarations)) : "undefined") +
                                "::" + (initialState.isUndefined() ? "undefined" : json::stringify(initialState));
        if (initKey && *initKey == key) return;
        initKey = key;
        initializing = true;
        Object bindingDefaults;
        if (initialState.isObject()) {
            for (const auto& [k, v] : initialState.asObject().entries()) {
                if (!k.empty() && k[0] == '$')
                    bindingDefaults.set(k, v);
                else
                    store.set(k, v);  // form state, kept with its { value, componentType } wrapper
            }
        }
        store.initialize(hasDecls ? result->stateDeclarations : Object{}, bindingDefaults);
        initializing = false;
    }

    void listen() {
        lastInitSnapshot = store.version();
        stopListening = store.subscribe([this] {
            const std::uint64_t current = store.version();
            if (initializing || (lastInitSnapshot && current == *lastInitSnapshot)) return;
            lastInitSnapshot.reset();
            if (auto cb = callbacks().onStateUpdate) cb(store.snapshot());
        });
    }

    // ── render ──

    std::string qmKey() const { return std::to_string(qmGen) + ":" + std::to_string(qm ? qm->version() : 0); }

    Evaluated evaluateTree(const Frame& frame) {
        const auto& result = frame.result;
        if (!result || (!result->root && !result->rootExpression)) {
            return {result ? result->root : nullptr, result ? "r" : "0", runtimeErrors};
        }
        ++evaluations;
        std::vector<OpenUIError> errors;
        try {
            ElementPtr root = evaluateRoot(*result, ctx, schemaCtx, &errors);
            runtimeErrors = errors;
            return {root, "e", runtimeErrors};
        } catch (const std::exception& e) {
            OpenUIError err;
            err.source = "runtime";
            err.code = "runtime-error";
            err.message = std::string("Prop evaluation failed: ") + e.what();
            errors.push_back(std::move(err));
            runtimeErrors = errors;
            return {result->root, "r", runtimeErrors};
        }
    }

    void ensureQueryManager() {
        const bool hasProvider = opt.toolProvider && opt.toolProvider() != nullptr;
        if (qmValid && qmHasProvider == hasProvider) return;
        qmValid = true;
        qmHasProvider = hasProvider;
        qm = std::make_shared<QueryManager>(hasProvider ? toolProvider : nullptr, opt.scheduler);
        ++qmGen;
        // memo.context([queryManager]): a new evaluation context
        std::weak_ptr<QueryManager> weak = qm;
        ctx = EvaluationContext{};
        ctx.maxElements = opt.limits.maxElements;
        ctx.maxSteps = opt.limits.maxSteps;
        ctx.maxWeight = opt.limits.maxWeight;
        ctx.maxDepth = opt.limits.maxDepth;
        ctx.getState = [this](const std::string& name) { return unwrapFieldValue(store.get(name)); };
        ctx.resolveRef = [weak](const std::string& name) -> Value {
            auto m = weak.lock();
            if (!m) return nullptr;
            Value mut = m->getMutationResult(name);
            if (!mut.isNullish()) return mut;
            return m->getResult(name);
        };
        ctx.functions = &lib->functions;
        ctx.actions = lib->schema.isObject() ? lib->schema.asObject().get("actions") : Value();
        ++ctxGen;
    }

    const RendererTree& render(const std::string* response, bool isStreaming) {
        // bundle
        if (!bundleMemo.valid || bundleMemo.hasResponse != (response != nullptr) ||
            (response && bundleMemo.response != *response) || bundleMemo.streaming != isStreaming) {
            bundleMemo.valid = true;
            bundleMemo.hasResponse = response != nullptr;
            bundleMemo.response = response ? *response : std::string();
            bundleMemo.streaming = isStreaming;
            bundleMemo.value = parseResponseBundle(bundleMemo.response, isStreaming);
        }
        const ResponseBundle& bundle = bundleMemo.value;
        const bool blocked = isStreaming || !bundle.complete || bundle.error.has_value();
        const bool bundleBlocked = bundle.isBundle && blocked;
        if (!blocked) settled = {bundle.scriptRevision, bundle.scripts};

        // parsed
        if (!parsedMemo.valid || parsedMemo.program != bundle.program || parsedMemo.error != bundle.error ||
            parsedMemo.streaming != isStreaming) {
            parsedMemo.valid = true;
            parsedMemo.program = bundle.program;
            parsedMemo.error = bundle.error;
            parsedMemo.streaming = isStreaming;
            parsedMemo.parseError.reset();
            parsedMemo.result = nullptr;
            if (bundle.error) {
                OpenUIError e;
                e.source = "parser";
                e.code = "parse-failed";
                e.message = *bundle.error;
                parsedMemo.parseError = e;
            }
            if (!bundle.program.empty()) {
                try {
                    parsedMemo.result = parser.set(bundle.program, !isStreaming);
                } catch (const std::exception& ex) {
                    OpenUIError e;
                    e.source = "parser";
                    e.code = "parse-exception";
                    e.message = std::string("Parser crashed: ") + ex.what();
                    e.hint = "The response may contain syntax the parser cannot handle";
                    parsedMemo.parseError = e;
                }
            }
            ++parsedMemo.gen;
        }

        ensureQueryManager();

        // scriptDeps
        if (!scriptDepsMemo.valid || scriptDepsMemo.revision != settled.revision ||
            scriptDepsMemo.names != settled.names) {
            scriptDepsMemo.valid = true;
            scriptDepsMemo.revision = settled.revision;
            scriptDepsMemo.names = settled.names;
            ++scriptDepsMemo.gen;
            const auto revision = settled.revision;
            const auto names = settled.names;
            scriptDepsMemo.fn = [revision, names](const std::string& tool) -> Value {
                if (!names.count(tool)) return Value();
                Object o;
                o.set("__openuiScriptRevision", revision ? Value(*revision) : Value(nullptr));
                return makeObject(std::move(o));
            };
        }

        Frame frame;
        frame.blocked = blocked;
        frame.program = bundle.program;
        frame.result = parsedMemo.result;
        frame.resultKey = parsedMemo.result ? parsedMemo.gen : 0;
        frame.parseError = parsedMemo.parseError;
        frame.inputStreaming = isStreaming;
        frame.bundleBlocked = bundleBlocked;
        frame.scriptDepsGen = scriptDepsMemo.gen;
        frame.scriptDeps = scriptDepsMemo.fn;
        frame.initialState = opt.initialState ? opt.initialState() : Value();
        frame.initialStateKey = frame.initialState.isUndefined() ? "undefined" : json::stringify(frame.initialState);
        frame.qm = qm;
        frame.qmGen = qmGen;
        frame.ctxGen = ctxGen;

        // evaluateFrame
        frame.querySnapshot = qm->snapshot();
        frame.querySnapshotVersion = qm->version();
        frame.querySnapshotErrors = qm->errors();
        evaluatedSnapshots = std::make_pair(store.version(), qmKey());
        const std::string evalKey = std::to_string(frame.resultKey) + "|" + std::to_string(ctxGen) + "|" +
                                    std::to_string(store.version()) + "|" + qmKey();
        if (!evaluatedMemo.valid || evaluatedMemo.key != evalKey) {
            evaluatedMemo.valid = true;
            evaluatedMemo.key = evalKey;
            evaluatedMemo.value = evaluateTree(frame);
            ++evaluatedMemo.gen;
        }
        frame.evaluated = evaluatedMemo.value;
        frame.evaluatedGen = evaluatedMemo.gen;

        const auto& loading = frame.querySnapshot.asObject().get("__openui_loading");
        const bool isQueryLoading =
            (loading.isArray() && !loading.asArray().empty()) ||
            (isStreaming && bundleBlocked && frame.result && !frame.result->queryStatements.empty());
        const std::string qeKey = qmKey();
        if (!queryErrorsMemo.valid || queryErrorsMemo.key != qeKey) {
            queryErrorsMemo.valid = true;
            queryErrorsMemo.key = qeKey;
            queryErrorsMemo.value.clear();
            for (const auto& e : frame.querySnapshotErrors)
                if (e.source == "query") queryErrorsMemo.value.push_back(e);
            ++queryErrorsMemo.gen;
        }
        const std::string treeKey = std::to_string(evaluatedMemo.gen) + "|" + (isQueryLoading ? "1" : "0") + "|" +
                                    std::to_string(queryErrorsMemo.gen);
        if (!treeMemo.valid || treeMemo.key != treeKey) {
            treeMemo.valid = true;
            treeMemo.key = treeKey;
            treeMemo.value = RendererTree{evaluatedMemo.value.root, isQueryLoading, queryErrorsMemo.value};
            ++treeMemo.gen;
        }

        // memo.out([tree, ...frame]): a new output whenever anything commit reads changed.
        std::ostringstream outKey;
        outKey << treeMemo.gen << '|' << blocked << '|' << frame.qmGen << '|' << frame.ctxGen << '|' << frame.resultKey
               << '|' << frame.program.size() << ':' << frame.program << '|'
               << (frame.parseError ? frame.parseError->code + frame.parseError->message : "-") << '|' << isStreaming
               << '|' << bundleBlocked << '|' << frame.scriptDepsGen << '|' << frame.initialStateKey << '|'
               << frame.evaluatedGen << '|' << frame.querySnapshotVersion;
        if (outKey.str() != lastOutKey) {
            lastOutKey = outKey.str();
            ++outGen;
        }
        last = std::move(frame);
        return treeMemo.value;
    }

    // ── commit ──

    void reconcileQueries(const std::shared_ptr<QueryManager>& m) {
        if (attached && attached->qm == m) return;
        releaseAttached();
        m->activate();
        const auto sub = m->subscribe([this] { notify(); });
        attached = Attached{m, sub};
    }

    void releaseAttached() {
        if (!attached) return;
        attached->qm->unsubscribe(attached->sub);
        attached->qm->dispose();
        attached.reset();
    }

    bool registeredSinceRender(const Frame& frame) const {
        if (frame.qm->version() == frame.querySnapshotVersion) return false;
        if (!frame.result) return false;
        const Value& now = frame.qm->snapshot();
        for (const auto& q : frame.result->queryStatements)
            if (!frame.querySnapshot.asObject().has(q.statementId) && now.asObject().has(q.statementId)) return true;
        return false;
    }

    void reportFor(const Frame& frame) {
        ErrorReporter::Input in;
        in.response = &frame.program;
        in.isStreaming = frame.inputStreaming;
        in.result = frame.result;
        in.library = lib.get();
        in.parseError = frame.parseError;
        in.runtimeErrors = frame.evaluated.runtimeErrors;
        in.queryErrors = frame.querySnapshotErrors;
        in.settled = !registeredSinceRender(frame);
        reporter.report(in, callbacks().onError);
    }

    void commitFrame(const Frame& frame) {
        reconcileQueries(frame.qm);
        step("initState", std::to_string(frame.resultKey) + "|" + frame.initialStateKey,
             [&] { initializeStore(frame.result, frame.initialState); });
        step("syncQueries",
             std::to_string(frame.blocked) + "|" + std::to_string(frame.resultKey) + "|" + std::to_string(frame.qmGen) +
                 "|" + std::to_string(frame.ctxGen) + "|" + std::to_string(frame.scriptDepsGen) + "|" +
                 std::to_string(store.version()),
             [&] {
                 if (frame.blocked) return;
                 static const std::vector<QueryStatementInfo> none;
                 frame.qm->evaluateStatements(frame.result ? frame.result->queryStatements : none, ctx,
                                              frame.scriptDeps);
             });
        step("syncMutations",
             std::to_string(frame.blocked) + "|" + std::to_string(frame.resultKey) + "|" +
                 std::to_string(frame.ctxGen) + "|" + std::to_string(frame.qmGen),
             [&] {
                 if (frame.blocked) return;
                 std::vector<MutationNode> nodes;
                 if (frame.result)
                     for (const auto& mn : frame.result->mutationStatements) {
                         MutationNode n;
                         n.statementId = mn.statementId;
                         if (mn.toolAst) {
                             // A failing tool expression leaves the name empty: firing it then
                             // reports tool-not-found instead of aborting the whole commit (D18).
                             try {
                                 const Value v = evaluate(mn.toolAst, ctx);
                                 n.toolName = v.isString() ? v.asString() : js::toString(v);
                             } catch (const std::exception&) {
                                 n.toolName.clear();
                             }
                         }
                         nodes.push_back(std::move(n));
                     }
                 frame.qm->registerMutations(nodes);
             });
        committed = frame;
        committedOutGen = outGen;
        hasCommittedOut = true;
        // The evaluated result's identity: the raw result, a new evaluated one, or null.
        const std::string evalResultKey = frame.evaluated.resultKey == "e"   ? "e" + std::to_string(frame.evaluatedGen)
                                          : frame.evaluated.resultKey == "r" ? "r" + std::to_string(frame.resultKey)
                                                                             : "0";
        step("errors",
             std::to_string(frame.inputStreaming) + "|" + std::to_string(frame.program.size()) + ":" + frame.program +
                 "|" + std::to_string(frame.resultKey) + "|" + evalResultKey + "|" + std::to_string(frame.qmGen) + ":" +
                 std::to_string(frame.querySnapshotVersion),
             [&] { reportFor(frame); });
        if (reportSkipped) {
            reportSkipped = false;
            reportFor(frame);
        }
        step("parseResult", std::to_string(frame.resultKey), [&] {
            if (auto cb = callbacks().onParseResult) cb(frame.result);
        });
    }

    void commit() {
        if (!mounted || !last) return;
        const Frame frame = *last;
        try {
            commitFrame(frame);
        } catch (...) {
            if (mounted && !stopListening) listen();
            throw;
        }
        if (mounted && !stopListening) listen();
    }

    void renderErrorsChanged() {
        if (!mounted || reportQueued) return;
        reportQueued = true;
        std::weak_ptr<bool> token = alive;
        opt.scheduler->post([this, token] {
            if (token.expired()) return;
            reportQueued = false;
            if (!mounted || !committed) return;
            if (outGen != committedOutGen)
                reportSkipped = true;
            else
                reportFor(*committed);
        });
    }

    void mount() {
        if (mounted) return;
        mounted = true;
        releaseStore = store.subscribe([this] { notify(); });
        if (last && evaluatedSnapshots &&
            (evaluatedSnapshots->first != store.version() || evaluatedSnapshots->second != qmKeyOf(*last))) {
            notify();
        }
        commit();
    }

    std::string qmKeyOf(const Frame& f) const {
        return std::to_string(f.qmGen) + ":" + std::to_string(f.qm->version());
    }

    void unmount() {
        if (!mounted) return;
        mounted = false;
        releaseAttached();
        stepKeys.erase("syncQueries");
        stepKeys.erase("syncMutations");
        if (stopListening) store.unsubscribe(*stopListening);
        stopListening.reset();
        if (releaseStore) store.unsubscribe(*releaseStore);
        releaseStore.reset();
        committed.reset();
        hasCommittedOut = false;
        reportSkipped = false;
        reporter.clearRenderErrors();
    }

    // ── actions (actions.ts createTriggerAction) ──

    void emit(const ActionEvent& e) {
        if (auto cb = callbacks().onAction) cb(e);
    }

    struct PlanRun {
        PlanPtr plan;
        std::size_t index = 0;
        std::optional<std::string> formName;
        std::shared_ptr<QueryManager> qm;
        EvaluationContext ctx;
        std::function<void()> done;
    };

    void runPlan(const std::shared_ptr<PlanRun>& run) {
        while (run->index < run->plan->steps.size()) {
            const ActionStep& s = *run->plan->steps[run->index++];
            try {
                switch (s.type) {
                    case ActionStep::Type::Run: {
                        if (s.refType == "mutation") {
                            Object args;
                            if (last && last->result)
                                for (const auto& mn : last->result->mutationStatements)
                                    if (mn.statementId == s.statementId && mn.argsAst) {
                                        const Value v = evaluate(mn.argsAst, run->ctx);
                                        if (v.isObject()) args = v.asObject();
                                        break;
                                    }
                            std::weak_ptr<bool> token = alive;
                            run->qm->fireMutation(s.statementId, args, [this, token, run](bool ok) {
                                if (token.expired()) return;
                                if (!ok) {
                                    if (run->done) run->done();
                                    return;
                                }
                                runPlan(run);
                            });
                            return;  // continues when the mutation settles
                        }
                        run->qm->invalidate({s.statementId});
                        break;
                    }
                    case ActionStep::Type::ContinueConversation: {
                        ActionEvent e;
                        e.type = action_type::ContinueConversation;
                        if (!s.context.isUndefined()) e.params.set("context", s.context);
                        e.humanFriendlyMessage = s.message;
                        e.formState = getFormPayload(run->formName);
                        e.formName = run->formName;
                        emit(e);
                        break;
                    }
                    case ActionStep::Type::OpenUrl: {
                        ActionEvent e;
                        e.type = action_type::OpenUrl;
                        e.params.set("url", s.url);
                        e.formState = getFormPayload(run->formName);
                        e.formName = run->formName;
                        emit(e);
                        break;
                    }
                    case ActionStep::Type::Custom: {
                        ActionEvent e;
                        e.type = s.name;
                        e.params = s.params;
                        e.formState = getFormPayload(run->formName);
                        e.formName = run->formName;
                        emit(e);
                        break;
                    }
                    case ActionStep::Type::Set: {
                        if (!s.valueAst) break;
                        store.set(s.target, evaluate(s.valueAst, run->ctx));
                        break;
                    }
                    case ActionStep::Type::Reset: {
                        for (const auto& target : s.targets) {
                            Value v = last && last->result ? last->result->stateDeclarations.get(target) : Value();
                            store.set(target, v.isNullish() ? Value(nullptr) : v, true);
                        }
                        break;
                    }
                }
            } catch (const std::exception&) {
                // lang-core's async function rejects: the plan stops.
                if (run->done) run->done();
                return;
            }
        }
        if (run->done) run->done();
    }

    void triggerAction(const std::string& userMessage, const std::optional<std::string>& formName, const Value& action,
                       std::function<void()> done) {
        auto finish = [&] {
            if (done) done();
        };
        if (!last || last->bundleBlocked) return finish();
        if (!action.isNullish() && !action.isPlan()) {
            if (!action.isObject()) {
                // A truthy primitive: `"steps" in action` throws in lang-core; a falsy one sends the label.
                if (js::truthy(action)) return finish();
            } else if (!action.asObject().has("steps")) {
                const Object& a = action.asObject();
                const Value payload = getFormPayload(formName);
                const Value& type = a.get("type");
                const std::string actionType =
                    js::truthy(type) ? js::toString(type) : action_type::ContinueConversation;
                const Value& actions = ctx.actions;
                if (actions.isObject() && actions.asObject().has(actionType)) return finish();
                ActionEvent e;
                e.type = actionType;
                const Value& params = a.get("params");
                if (params.isObject()) e.params = params.asObject();
                if (js::truthy(a.get("url"))) e.params.set("url", a.get("url"));
                if (js::truthy(a.get("context"))) e.params.set("context", a.get("context"));
                e.humanFriendlyMessage = userMessage;
                e.formState = payload;
                e.formName = formName;
                emit(e);
                return finish();
            } else {
                return finish();  // a plain object posing as a plan: no real steps
            }
        }
        if (action.isPlan()) {
            auto run = std::make_shared<PlanRun>();
            run->plan = action.planPtr();
            run->formName = formName;
            run->qm = last->qm;
            run->ctx = ctx;
            run->done = std::move(done);
            runPlan(run);
            return;
        }
        ActionEvent e;
        e.type = action_type::ContinueConversation;
        e.humanFriendlyMessage = userMessage;
        e.formState = getFormPayload(formName);
        e.formName = formName;
        emit(e);
        finish();
    }
};

RendererRuntime::RendererRuntime(RendererOptions options) {
    if (!options.scheduler) throw std::invalid_argument("RendererRuntime needs a scheduler");
    if (!options.library) throw std::invalid_argument("RendererRuntime needs a library");
    d_ = std::make_unique<Impl>(std::move(options));
}

RendererRuntime::~RendererRuntime() {
    if (d_) d_->unmount();
}

const RendererTree& RendererRuntime::render(const std::string* response, bool isStreaming) {
    return d_->render(response, isStreaming);
}
void RendererRuntime::mount() {
    d_->mount();
}
void RendererRuntime::commit() {
    d_->commit();
}
void RendererRuntime::unmount() {
    d_->unmount();
}

RendererRuntime::ListenerId RendererRuntime::subscribe(std::function<void()> listener) {
    const ListenerId id = d_->nextListener++;
    d_->listeners[id] = std::move(listener);
    return id;
}
void RendererRuntime::unsubscribe(ListenerId id) {
    d_->listeners.erase(id);
}

void RendererRuntime::retry() {
    if (!d_->last || d_->last->bundleBlocked) return;
    std::vector<std::string> ids;
    for (const auto& e : d_->last->qm->errors())
        if (e.source == "query" && e.statementId) ids.push_back(*e.statementId);
    // An empty list refetches everything in lang-core too.
    d_->last->qm->invalidate(ids);
}

bool RendererRuntime::isStreaming() const {
    return d_->last ? d_->last->blocked : true;
}
const RendererTree& RendererRuntime::tree() const {
    return d_->treeMemo.value;
}
ParseResultPtr RendererRuntime::parseResult() const {
    return d_->last ? d_->last->result : nullptr;
}
Store& RendererRuntime::store() {
    return d_->store;
}
QueryManager& RendererRuntime::queryManager() {
    d_->ensureQueryManager();
    return *d_->qm;
}
const EvaluationContext& RendererRuntime::evaluationContext() const {
    return d_->ctx;
}
const RuntimeLibrary& RendererRuntime::library() const {
    return *d_->lib;
}

void RendererRuntime::triggerAction(const std::string& userMessage, const std::optional<std::string>& formName,
                                    const Value& action, std::function<void()> done) {
    d_->triggerAction(userMessage, formName, action, std::move(done));
}

Value RendererRuntime::getFieldValue(const std::optional<std::string>& formName, const std::string& name) const {
    return d_->getFieldValue(formName, name);
}

void RendererRuntime::setFieldValue(const std::optional<std::string>& formName,
                                    const std::optional<std::string>& componentType, const std::string& name,
                                    const Value& value, bool save) {
    d_->setFieldValue(formName, componentType, name, value, save);
}

void RendererRuntime::applyDefault(const DefaultValueRequest& r) {
    const bool blocked = d_->last ? d_->last->blocked : true;
    if (!blocked && r.existingValue.isUndefined() && !r.defaultValue.isUndefined())
        d_->setFieldValue(r.formName, r.componentType, r.name, r.defaultValue, r.shouldTriggerSaveCallback);
}

StateField RendererRuntime::resolveStateField(const std::string& name, const Value& bindingValue,
                                              const std::optional<std::string>& formName) const {
    StateField f;
    f.name = name;
    Impl* d = d_.get();
    if (bindingValue.isBinding()) {
        const Binding& b = bindingValue.asBinding();
        f.value = d->store.get(b.target);
        f.isReactive = true;
        const std::string target = b.target;
        const AstPtr expr = b.expr;
        f.setValue = [d, target, expr](const Value& v) {
            Object scope;
            scope.set("$value", v);
            EvaluationContext c = d->ctx;
            c.extraScope = &scope;
            d->store.set(target, evaluate(expr, c));
        };
        return f;
    }
    const Value got = d->getFieldValue(formName, name);
    f.value = got.isNullish() ? bindingValue : got;
    f.setValue = [d, formName, name](const Value& v) { d->setFieldValue(formName, std::nullopt, name, v, true); };
    return f;
}

void RendererRuntime::setRenderError(const void* owner, const std::optional<RenderFailure>& failure) {
    if (d_->reporter.setRenderError(owner, failure, d_->last && d_->last->inputStreaming)) d_->renderErrorsChanged();
}

std::uint64_t RendererRuntime::evaluations() const {
    return d_->evaluations;
}

}  // namespace openui

// SPDX-License-Identifier: MIT
#include "openui/parser.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <unordered_set>

#include "materialize.hpp"
#include "openui/evaluator.hpp"
#include "openui/js.hpp"
#include "syntax.hpp"

namespace openui {

using namespace detail;

// ── CompiledSchema ──

const std::vector<ParamDef>* CompiledSchema::component(std::string_view name) const {
    auto it = components.find(std::string(name));
    return it == components.end() ? nullptr : &it->second;
}

const CallDef* CompiledSchema::call(std::string_view name) const {
    auto it = callDefs.find(std::string(name));
    return it == callDefs.end() ? nullptr : &it->second;
}

namespace {

std::unordered_map<std::string, CallDef> builtinCalls() {
    auto params = [](std::initializer_list<const char*> names) {
        std::vector<ParamDef> out;
        for (const char* n : names) out.push_back(ParamDef{n, false, {}, {}});
        return out;
    };
    auto fn = [&](std::initializer_list<const char*> names, bool lazy = false) {
        return CallDef{CallDef::Kind::Function, params(names), true, lazy};
    };
    auto act = [&](std::initializer_list<const char*> names, bool lazy = false) {
        return CallDef{CallDef::Kind::Action, params(names), true, lazy};
    };
    std::unordered_map<std::string, CallDef> m;
    m["Count"] = fn({"array"});
    m["First"] = fn({"array"});
    m["Last"] = fn({"array"});
    m["Sum"] = fn({"numbers"});
    m["Avg"] = fn({"numbers"});
    m["Min"] = fn({"numbers"});
    m["Max"] = fn({"numbers"});
    m["Sort"] = fn({"array", "field", "direction"});
    m["Filter"] = fn({"array", "field", "operator", "value"});
    m["Round"] = fn({"number", "decimals"});
    m["Abs"] = fn({"number"});
    m["Floor"] = fn({"number"});
    m["Ceil"] = fn({"number"});
    m["Each"] = fn({"array", "varName", "template"}, true);
    m["Run"] = act({"ref"}, true);
    m["ToAssistant"] = act({"message", "context"});
    m["OpenUrl"] = act({"url"});
    m["Set"] = act({"variable", "value"}, true);
    m["Reset"] = act({"variable"}, true);
    CallDef action{CallDef::Kind::Action, {ParamDef{"steps", true, {}, {}}}, true, true};
    m["Action"] = action;
    return m;
}

using DataDefs = std::map<std::string, Value>;

Value inlineDataRefs(const Value& node, const DataDefs& defs, const std::set<std::string>& inlining) {
    if (node.isObject()) {
        const Object& o = node.asObject();
        const Value* ref = o.find("$ref");
        if (ref && ref->isString()) {
            auto it = defs.find(ref->asString());
            if (it == defs.end() || inlining.count(ref->asString())) return node;
            auto next = inlining;
            next.insert(ref->asString());
            const Value body = inlineDataRefs(it->second, defs, next);
            Object out;
            if (body.isObject())
                for (const auto& [k, v] : body.asObject().entries()) out.set(k, v);
            for (const auto& [k, v] : o.entries())
                if (k != "$ref") out.set(k, v);
            return makeObject(std::move(out));
        }
        Object copy;
        bool changed = false;
        for (const auto& [k, v] : o.entries()) {
            Value nv = inlineDataRefs(v, defs, inlining);
            changed = changed || !nv.strictEquals(v);
            copy.set(k, std::move(nv));
        }
        return changed ? makeObject(std::move(copy)) : node;
    }
    if (node.isArray()) {
        Array copy;
        bool changed = false;
        for (const auto& v : node.asArray()) {
            Value nv = inlineDataRefs(v, defs, inlining);
            changed = changed || !nv.strictEquals(v);
            copy.push_back(std::move(nv));
        }
        return changed ? makeArray(std::move(copy)) : node;
    }
    return node;
}

std::vector<ParamDef> compileParams(const Value& def, const DataDefs& defs) {
    std::vector<ParamDef> out;
    const Value* props = field(def, "properties");
    const Value* required = field(def, "required");
    if (!props || !props->isObject()) return out;
    for (const auto& [key, prop] : props->asObject().entries()) {
        ParamDef p;
        p.name = key;
        if (required && required->isArray())
            for (const auto& r : required->asArray())
                if (r.isString() && r.asString() == key) p.required = true;
        p.schema = defs.empty() ? prop : inlineDataRefs(prop, defs, {});
        p.defaultValue = schemaDefault(p.schema);
        out.push_back(std::move(p));
    }
    return out;
}

bool isSchemaN(const std::string& name) {
    if (name.rfind("__schema", 0) != 0 || name.size() == 8) return false;
    return std::all_of(name.begin() + 8, name.end(), [](char c) { return c >= '0' && c <= '9'; });
}

}  // namespace

std::shared_ptr<const CompiledSchema> compileSchema(const Value& schema) {
    auto out = std::make_shared<CompiledSchema>();
    const Value* properties = field(schema, "properties");
    std::optional<std::unordered_set<std::string>> components;
    if (properties && properties->isObject()) {
        components.emplace();
        for (const auto& k : properties->asObject().keys()) components->insert(k);
    }
    const Value* actions = field(schema, "actions");
    std::unordered_set<std::string> actionNames = {"ActionExpression", "OpenUrl", "ToAssistant"};
    if (actions && actions->isObject())
        for (const auto& k : actions->asObject().keys()) actionNames.insert(k);
    DataDefs defs;
    const Value* defsV = field(schema, "$defs");
    if (defsV && defsV->isObject()) {
        for (const auto& [name, body] : defsV->asObject().entries()) {
            if (isSchemaN(name)) continue;
            const bool isData = components ? !components->count(name) : actionNames.count(name) > 0;
            if (isData) defs["#/$defs/" + name] = body;
        }
        for (const auto& [name, def] : defsV->asObject().entries()) {
            const bool skip = components ? !components->count(name) : defs.count("#/$defs/" + name) > 0;
            if (skip) continue;
            out->componentOrder.push_back(name);
            out->components[name] = compileParams(def, defs);
        }
    }
    out->callDefs = builtinCalls();
    const Value* functions = field(schema, "functions");
    if (functions && functions->isObject()) {
        for (const auto& [name, fn] : functions->asObject().entries()) {
            const Value* params = field(fn, "params");
            out->callDefs[name] =
                CallDef{CallDef::Kind::Function, compileParams(params ? *params : Value(), defs), false, false};
        }
        out->functions = *functions;
    }
    if (actions && actions->isObject()) {
        for (const auto& [name, a] : actions->asObject().entries()) {
            const Value* params = field(a, "params");
            out->callDefs[name] =
                CallDef{CallDef::Kind::Action, compileParams(params ? *params : Value(), defs), false, false};
        }
        out->actions = *actions;
    }
    return out;
}

std::shared_ptr<const CompiledSchema> builtinSchema() {
    static const std::shared_ptr<const CompiledSchema> s = [] {
        auto c = std::make_shared<CompiledSchema>();
        c->callDefs = builtinCalls();
        return std::shared_ptr<const CompiledSchema>(c);
    }();
    return s;
}

// ── preprocessing (parser.ts stripFences / stripComments / preprocess) ──

namespace {

bool isWordChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

/// Skip JavaScript `\s` from `i`.
std::size_t skipJsSpace(std::string_view s, std::size_t i) {
    while (i < s.size()) {
        std::size_t j = i;
        if (!js::isJsSpace(js::decodeUtf8(s, j))) break;
        i = j;
    }
    return i;
}

/// `/^\s*\$?[A-Za-z_]\w*\s*=(?!=)/.test(s)`
bool statementStart(std::string_view s) {
    std::size_t i = skipJsSpace(s, 0);
    if (i < s.size() && s[i] == '$') ++i;
    if (i >= s.size() || !((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') || s[i] == '_')) return false;
    while (i < s.size() && isWordChar(s[i])) ++i;
    i = skipJsSpace(s, i);
    if (i >= s.size() || s[i] != '=') return false;
    return !(i + 1 < s.size() && s[i + 1] == '=');
}

struct Fence {
    std::string tag;
    std::string rest;
};

/// FENCE_LINE = /^[ \t]*```[ \t]*([\w.+-]*)[ \t]*(.*?)[ \t]*\r?$/
std::optional<Fence> fenceLine(std::string_view line) {
    std::size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    if (line.substr(i, 3) != "```") return std::nullopt;
    i += 3;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    const std::size_t tagStart = i;
    while (i < line.size() && (isWordChar(line[i]) || line[i] == '.' || line[i] == '+' || line[i] == '-')) ++i;
    Fence f;
    f.tag = std::string(line.substr(tagStart, i - tagStart));
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    std::string_view rest = line.substr(i);
    if (!rest.empty() && rest.back() == '\r') rest.remove_suffix(1);
    while (!rest.empty() && (rest.back() == ' ' || rest.back() == '\t')) rest.remove_suffix(1);
    f.rest = std::string(rest);
    return f;
}

std::optional<std::string> openerCode(const std::string& tag, const std::string& rest) {
    if (statementStart(rest)) return rest;
    if (!tag.empty() && !rest.empty() && rest[0] == '=' && !(rest.size() > 1 && rest[1] == '='))
        return tag + " " + rest;
    return std::nullopt;
}

struct ScanState {
    bool open = false;
    int depth = 0;
};

void scanCode(std::string_view line, ScanState& st) {
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (st.open) {
            if (c == '\\')
                ++i;
            else if (c == '"')
                st.open = false;
        } else if (c == '"') {
            st.open = true;
        } else if (c == '(' || c == '[' || c == '{') {
            ++st.depth;
        } else if ((c == ')' || c == ']' || c == '}') && st.depth > 0) {
            --st.depth;
        }
    }
}

std::vector<std::string_view> splitLines(std::string_view s) {
    std::vector<std::string_view> out;
    std::size_t start = 0;
    while (true) {
        const auto nl = s.find('\n', start);
        if (nl == std::string_view::npos) {
            out.push_back(s.substr(start));
            break;
        }
        out.push_back(s.substr(start, nl - start));
        start = nl + 1;
    }
    return out;
}

std::string join(const std::vector<std::string>& parts) {
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i) out.push_back('\n');
        out += parts[i];
    }
    return out;
}

/// `block.replace(/^(\s*(\/\/|#)[^\n]*\n)+/, "")` then STATEMENT_START.
bool startsProgram(std::string_view block) {
    std::size_t p = 0;
    while (true) {
        const std::size_t q = skipJsSpace(block, p);
        if (!(block.substr(q, 2) == "//" || block.substr(q, 1) == "#")) break;
        const auto nl = block.find('\n', q);
        if (nl == std::string_view::npos) break;
        p = nl + 1;
    }
    return statementStart(block.substr(p));
}

std::string stripComments(std::string_view input) {
    char inStr = 0;
    std::string out;
    out.reserve(input.size());
    const auto lines = splitLines(input);
    for (std::size_t li = 0; li < lines.size(); ++li) {
        std::string_view line = lines[li];
        std::string_view kept = line;
        for (std::size_t i = 0; i < line.size(); ++i) {
            const char c = line[i];
            if (inStr) {
                if (c == '\\' && i + 1 < line.size()) {
                    ++i;
                    continue;
                }
                if (c == inStr) inStr = 0;
                continue;
            }
            if (c == '"' || c == '\'') {
                inStr = c;
                continue;
            }
            if ((c == '/' && i + 1 < line.size() && line[i + 1] == '/') || c == '#') {
                kept = js::trimEnd(line.substr(0, i));
                break;
            }
        }
        if (li) out.push_back('\n');
        out += kept;
    }
    return out;
}

}  // namespace

std::string stripFences(std::string_view input) {
    if (input.find("```") == std::string_view::npos) return std::string(input);
    std::vector<std::string> blocks;
    std::vector<std::string> outside;
    std::optional<std::vector<std::string>> body;
    bool script = false;
    ScanState scan;
    for (std::string_view line : splitLines(input)) {
        std::optional<Fence> fence = scan.open ? std::nullopt : fenceLine(line);
        if (!fence) {
            if (script) continue;
            (body ? *body : outside).emplace_back(line);
            if (scan.open || scan.depth > 0 || body.has_value() || statementStart(line)) scanCode(line, scan);
            continue;
        }
        scan.depth = 0;
        if (body) {
            if (!script) blocks.push_back(join(*body));
            body.reset();
            script = false;
            continue;
        }
        if (fence->rest.find("```") != std::string::npos) continue;
        auto code = openerCode(fence->tag, fence->rest);
        std::string lower = fence->tag;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c; });
        script = lower == "openui-js";
        body.emplace();
        if (code) body->push_back(*code);
    }
    if (body && !script) blocks.push_back(join(*body));
    if (std::any_of(blocks.begin(), blocks.end(), [](const std::string& b) { return startsProgram(b); }))
        return join(blocks);
    const bool unfenced =
        std::any_of(outside.begin(), outside.end(), [](const std::string& l) { return statementStart(l); });
    const bool allBlank =
        std::all_of(blocks.begin(), blocks.end(), [](const std::string& b) { return js::trim(b).empty(); });
    return unfenced || allBlank ? join(outside) : join(blocks);
}

std::string preprocess(std::string_view input) {
    const std::string stripped = stripComments(stripFences(js::trim(input)));
    return std::string(js::trim(stripped));
}

// ── statements and results ──

namespace {

enum class Kind { Value, State, Query, Mutation };

struct Statement {
    Kind kind = Kind::Value;
    std::string id;
    AstPtr expr;  // init for state; the call for query/mutation
};
using StatementPtr = std::shared_ptr<const Statement>;

/// Ordered map with JavaScript Map semantics: set() keeps the first insertion position.
class StmtMap {
public:
    void set(const std::string& id, StatementPtr s) {
        auto it = index_.find(id);
        if (it != index_.end()) {
            items_[it->second].second = std::move(s);
            return;
        }
        index_[id] = items_.size();
        items_.emplace_back(id, std::move(s));
    }
    [[nodiscard]] bool has(const std::string& id) const { return index_.count(id) > 0; }
    [[nodiscard]] const std::vector<std::pair<std::string, StatementPtr>>& items() const { return items_; }
    [[nodiscard]] std::size_t size() const { return items_.size(); }
    void clear() {
        items_.clear();
        index_.clear();
    }

private:
    std::vector<std::pair<std::string, StatementPtr>> items_;
    std::unordered_map<std::string, std::size_t> index_;
};

bool isComponentCall(const Ast* node) {
    return node && node->k == AstKind::Comp && !node->fn && !isBuiltinName(node->name) && !isReservedCall(node->name);
}

/// Parse and classify, stamping component ids (parser.ts buildResult does this once per expression).
StatementPtr makeStatement(const RawStmt& raw) {
    AstPtr expr = parseExpression(raw.tokens);
    // Stamp component ids on a private copy of the tree.
    std::function<AstPtr(const AstPtr&)> clone = [&](const AstPtr& p) -> AstPtr {
        if (!p) return p;
        auto c = std::make_shared<Ast>(*p);
        for (auto& a : c->args) a = clone(a);
        for (auto& [k, v] : c->entries) v = clone(v);
        c->a = clone(c->a);
        c->b = clone(c->b);
        c->c = clone(c->c);
        return c;
    };
    auto root = std::const_pointer_cast<Ast>(clone(expr));
    int n = 0;
    const Ast* top = root.get();
    walkAstMut(*root, [&](Ast& node) {
        if (isComponentCall(&node)) node.componentId = (&node == top) ? raw.id : raw.id + "." + std::to_string(n++);
    });
    auto stmt = std::make_shared<Statement>();
    stmt->id = raw.id;
    stmt->expr = root;
    if (root->k == AstKind::Comp && root->name == "Query")
        stmt->kind = Kind::Query;
    else if (root->k == AstKind::Comp && root->name == "Mutation")
        stmt->kind = Kind::Mutation;
    else if (raw.idTokenType == T::StateVar)
        stmt->kind = Kind::State;
    else
        stmt->kind = Kind::Value;
    return stmt;
}

std::vector<std::string> collectStateRefs(const AstPtr& node) {
    std::vector<std::string> out;
    if (!node) return out;
    std::unordered_set<std::string> seen;
    walkAst(*node, [&](const Ast& n) {
        if (n.k == AstKind::StateRef && seen.insert(n.name).second) out.push_back(n.name);
    });
    return out;
}

std::vector<std::string> collectQueryReads(std::initializer_list<AstPtr> nodes) {
    std::vector<std::string> out;
    std::unordered_set<std::string> seen;
    for (const auto& node : nodes) {
        if (!node) continue;
        walkAst(*node, [&](const Ast& n) {
            if (n.k == AstKind::RuntimeRef && n.refType == "query" && seen.insert(n.name).second) out.push_back(n.name);
        });
    }
    return out;
}

std::vector<std::vector<std::string>> findQueryCycles(const std::vector<QueryStatementInfo>& queries) {
    std::unordered_map<std::string, std::size_t> order;
    std::unordered_map<std::string, const std::vector<std::string>*> reads;
    for (std::size_t i = 0; i < queries.size(); ++i) {
        order[queries[i].statementId] = i;
        reads[queries[i].statementId] = &queries[i].waitFor;
    }
    std::unordered_set<std::string> done;
    std::vector<std::string> path;
    std::vector<std::vector<std::string>> cycles;
    std::function<void(const std::string&)> visit = [&](const std::string& id) {
        path.push_back(id);
        for (const auto& dep : *reads[id]) {
            auto at = std::find(path.begin(), path.end(), dep);
            if (at != path.end()) {
                std::vector<std::string> cycle(at, path.end());
                std::sort(cycle.begin(), cycle.end(),
                          [&](const auto& a, const auto& b) { return order[a] < order[b]; });
                cycles.push_back(std::move(cycle));
            } else if (reads.count(dep) && !done.count(dep)) {
                visit(dep);
            }
        }
        path.pop_back();
        done.insert(id);
    };
    for (const auto& q : queries)
        if (!done.count(q.statementId)) visit(q.statementId);
    return cycles;
}

bool onlyBuiltinFunctions(const Ast& node) {
    bool ok = true;
    walkAst(node, [&](const Ast& n) {
        if (n.k != AstKind::Comp) return;
        const CallDef* def = builtinSchema()->call(n.name);
        if (!def || def->kind != CallDef::Kind::Function) ok = false;
    });
    return ok;
}

Value stateDefault(const Value& value, const Object& declared) {
    if (value.isAst()) {
        if (!onlyBuiltinFunctions(*value.asAst())) return nullptr;
        EvaluationContext ctx;
        ctx.getState = [&](const std::string& name) {
            const Value v = declared.get(name);
            return v.isNullish() ? Value(nullptr) : v;
        };
        ctx.resolveRef = [](const std::string&) { return Value(nullptr); };
        return evaluate(value.asAst(), ctx);
    }
    if (value.isArray()) {
        Array out;
        for (const auto& item : value.asArray()) out.push_back(stateDefault(item, declared));
        return makeArray(std::move(out));
    }
    if (value.isObject()) {
        Object out;
        for (const auto& [k, v] : value.asObject().entries()) out.set(k, stateDefault(v, declared));
        return makeObject(std::move(out));
    }
    return value;
}

struct PartialRef {
    std::string name;
    std::unordered_set<const Statement*> stmts;
};

ParseResultPtr emptyResult(bool incomplete = true) {
    auto r = std::make_shared<ParseResult>();
    r->meta.incomplete = incomplete;
    return r;
}

ParseResultPtr buildResult(const StmtMap& stmtMap, bool wasIncomplete, std::size_t stmtCount, const CompiledSchema* cat,
                           const std::string& rootName, const PartialRef* partialRef) {
    // Entry
    std::optional<std::pair<std::string, bool>> entry;
    if (stmtMap.has("root")) {
        entry = std::make_pair(std::string("root"), false);
    } else if (!rootName.empty()) {
        for (const auto& [id, s] : stmtMap.items()) {
            if (s->kind == Kind::Value && isComponentCall(s->expr.get()) && s->expr->name == rootName) {
                entry = std::make_pair(id, true);
                break;
            }
        }
    }

    Syms syms;
    for (const auto& [id, s] : stmtMap.items()) syms[id] = {s->expr, syms.size()};

    auto result = std::make_shared<ParseResult>();
    std::vector<std::string> unres;
    std::vector<ValidationError> errors;
    std::unordered_set<std::string> unreached;
    std::vector<std::string> unreachedOrder;
    for (const auto& [id, s] : stmtMap.items()) {
        if (entry && id == entry->first) continue;
        if (s->kind != Kind::Value) continue;
        unreached.insert(id);
        unreachedOrder.push_back(id);
    }

    MatCtx ctx;
    ctx.syms = &syms;
    ctx.cat = cat;
    ctx.errors = &errors;
    ctx.unres = &unres;
    ctx.partial = wasIncomplete;
    ctx.referenceMemo = tReferenceMemo;
    ctx.maxWork = tMaxWork;
    if (entry) ctx.currentStatementId = entry->first;
    ctx.unreached = &unreached;

    if (entry) {
        const Value materialized = materializeValue(syms[entry->first].expr, ctx);
        if (materialized.isElement()) {
            result->root = withStatementId(materialized.elementPtr(), entry->first);
        } else if (materialized.isAst()) {
            bool found = false;
            walkAst(*materialized.asAst(), [&](const Ast& n) {
                if (isComponentCall(&n)) found = true;
            });
            if (found) result->rootExpression = materialized.asAst();
        }
    }

    // extractStatements
    for (const auto& [id, s] : stmtMap.items()) {
        switch (s->kind) {
            case Kind::State: {
                const Value m = materializeValue(s->expr, ctx);
                result->stateDeclarations.set(id, stateDefault(m, result->stateDeclarations));
                break;
            }
            case Kind::Query: {
                std::vector<AstPtr> args;
                {
                    auto prev = ctx.currentStatementId;
                    ctx.currentStatementId = id;
                    for (const auto& a : s->expr->args) args.push_back(materializeExpr(a, ctx));
                    ctx.currentStatementId = prev;
                }
                QueryStatementInfo q;
                q.statementId = id;
                q.toolAst = args.size() > 0 ? args[0] : nullptr;
                q.argsAst = args.size() > 1 ? args[1] : nullptr;
                q.defaultsAst = args.size() > 2 ? args[2] : nullptr;
                q.refreshAst = args.size() > 3 ? args[3] : nullptr;
                q.deps = collectStateRefs(q.argsAst);
                q.waitFor = collectQueryReads({q.toolAst, q.argsAst});
                result->queryStatements.push_back(std::move(q));
                break;
            }
            case Kind::Mutation: {
                std::vector<AstPtr> args;
                {
                    auto prev = ctx.currentStatementId;
                    ctx.currentStatementId = id;
                    for (const auto& a : s->expr->args) args.push_back(materializeExpr(a, ctx));
                    ctx.currentStatementId = prev;
                }
                MutationStatementInfo m;
                m.statementId = id;
                m.toolAst = args.size() > 0 ? args[0] : nullptr;
                m.argsAst = args.size() > 1 ? args[1] : nullptr;
                result->mutationStatements.push_back(std::move(m));
                break;
            }
            case Kind::Value:
                break;
        }
    }
    for (const auto& cycle : findQueryCycles(result->queryStatements)) {
        std::string joined;
        for (std::size_t i = 0; i < cycle.size(); ++i) joined += (i ? ", " : "") + cycle[i];
        auto prev = ctx.currentStatementId;
        ctx.currentStatementId = cycle[0];
        pushIssue(ctx, "Query", "", "query-cycle",
                  "Queries " + joined + " read each other's results, so none of them can run first. They do not run");
        ctx.currentStatementId = prev;
    }
    // Auto-declare
    for (const auto& [id, s] : stmtMap.items()) {
        std::vector<AstPtr> nodes;
        if (s->kind == Kind::Query || s->kind == Kind::Mutation)
            nodes = s->expr->args;
        else
            nodes = {s->expr};
        for (const auto& node : nodes) {
            for (const auto& dep : collectStateRefs(node)) {
                if (partialRef && dep == partialRef->name && partialRef->stmts.count(s.get())) continue;
                if (!result->stateDeclarations.has(dep)) result->stateDeclarations.set(dep, nullptr);
            }
        }
    }

    // no-root
    ctx.currentStatementId = entry ? std::optional<std::string>(entry->first) : std::nullopt;
    const std::string component = rootName;
    auto noRoot = [&](const std::string& reason) {
        std::string msg;
        if (reason == "not-component")
            msg = "root does not evaluate to a component";
        else if (reason == "fallback")
            msg = "No root statement. Rendering the first statement that calls the root component " + component;
        else
            msg = component.empty() ? "No root statement"
                                    : "No root statement, and no statement calls the root component " + component;
        pushIssue(ctx, component, "", "no-root", msg, reason == "fallback");
    };
    auto resolvesToComponentCall = [&](const AstPtr& start) {
        const Ast* node = start.get();
        std::unordered_set<std::string> seen;
        while (node && node->k == AstKind::Ref && !seen.count(node->name)) {
            seen.insert(node->name);
            auto it = syms.find(node->name);
            node = it == syms.end() ? nullptr : it->second.expr.get();
        }
        return isComponentCall(node);
    };
    if (!entry)
        noRoot("missing");
    else if (!result->root && !result->rootExpression && !resolvesToComponentCall(syms[entry->first].expr))
        noRoot("not-component");
    else if (entry->second)
        noRoot(result->root ? "fallback" : "missing");

    if (entry)
        for (const auto& id : unreachedOrder)
            if (unreached.count(id)) result->meta.orphaned.push_back(id);
    result->meta.incomplete = wasIncomplete;
    result->meta.unresolved = std::move(unres);
    result->meta.statementCount = stmtCount;
    result->meta.errors = std::move(errors);
    for (const auto& [id, s] : stmtMap.items()) result->statements.emplace_back(id, s->expr);
    return result;
}

}  // namespace

// ── Parser ──

Parser::Parser(std::shared_ptr<const CompiledSchema> schema, std::string rootName)
    : schema_(std::move(schema)), root_(std::move(rootName)) {}

ParseResultPtr Parser::parse(std::string_view input) const {
    const std::string trimmed = preprocess(input);
    if (trimmed.empty()) return emptyResult();
    const AutoClosed closed = autoClose(trimmed);
    const auto stmts = split(tokenize(closed.text));
    if (stmts.empty()) return emptyResult(closed.wasIncomplete);
    StmtMap map;
    for (const auto& s : stmts) map.set(s.id, makeStatement(s));
    return buildResult(map, closed.wasIncomplete, map.size(), schema_.get(), root_, nullptr);
}

// ── StreamParser ──

struct StreamParser::Impl {
    std::shared_ptr<const CompiledSchema> schema;
    std::string root;
    std::string buf;
    std::string cleaned;
    std::size_t completedEnd = 0;
    StmtMap completed;
    std::size_t completedCount = 0;

    void addStmt(std::string_view text) {
        const std::string_view t = js::trim(text);
        if (t.empty()) return;
        for (const auto& s : split(tokenize(t))) {
            completed.set(s.id, makeStatement(s));
            ++completedCount;
        }
    }

    void refreshCleaned() {
        std::string next = preprocess(buf);
        if (next.compare(0, completedEnd, cleaned, 0, completedEnd) != 0 || next.size() < completedEnd) {
            completedEnd = 0;
            completed.clear();
            completedCount = 0;
        }
        cleaned = std::move(next);
    }

    std::size_t scanNewCompleted() {
        int depth = 0;
        int ternary = 0;
        char inStr = 0;
        bool esc = false;
        std::size_t stmtStart = completedEnd;
        for (std::size_t i = completedEnd; i < cleaned.size(); ++i) {
            const char c = cleaned[i];
            if (esc) {
                esc = false;
                continue;
            }
            if (c == '\\' && inStr) {
                esc = true;
                continue;
            }
            if (inStr) {
                if (c == inStr) inStr = 0;
                continue;
            }
            if (c == '"' || c == '\'') {
                inStr = c;
                continue;
            }
            if (c == '(' || c == '[' || c == '{')
                ++depth;
            else if (c == ')' || c == ']' || c == '}')
                depth = std::max(0, depth - 1);
            else if (c == '?' && depth == 0)
                ++ternary;
            else if (c == ':' && depth == 0 && ternary > 0)
                --ternary;
            else if (c == '\n' && depth <= 0 && ternary <= 0) {
                std::size_t peek = i + 1;
                while (peek < cleaned.size() && (cleaned[peek] == ' ' || cleaned[peek] == '\t' ||
                                                 cleaned[peek] == '\r' || cleaned[peek] == '\n'))
                    ++peek;
                if (peek < cleaned.size() && (cleaned[peek] == '?' || (cleaned[peek] == ':' && ternary > 0))) continue;
                addStmt(std::string_view(cleaned).substr(stmtStart, i - stmtStart));
                stmtStart = i + 1;
                completedEnd = i + 1;
            }
        }
        return stmtStart;
    }

    ParseResultPtr current(bool complete) {
        refreshCleaned();
        const std::size_t pendingStart = scanNewCompleted();
        const std::string pendingText(js::trim(std::string_view(cleaned).substr(pendingStart)));
        if (pendingText.empty()) {
            if (completedCount == 0) return emptyResult();
            return buildResult(completed, false, completedCount, schema.get(), root, nullptr);
        }
        const AutoClosed closed = autoClose(pendingText);
        const auto stmts = split(tokenize(closed.text));
        if (stmts.empty()) {
            if (completedCount == 0) return emptyResult(closed.wasIncomplete);
            return buildResult(completed, closed.wasIncomplete, completedCount, schema.get(), root, nullptr);
        }
        StmtMap all = completed;
        PartialRef partial;
        for (const auto& s : stmts) {
            if (completed.has(s.id) && closed.wasIncomplete) continue;
            auto stmt = makeStatement(s);
            partial.stmts.insert(stmt.get());
            all.set(s.id, std::move(stmt));
        }
        // A `$name` ending the raw text may still be growing.
        std::string tail;
        if (!complete) {
            std::size_t e = buf.size();
            std::size_t b = e;
            while (b > 0 && isWordChar(buf[b - 1])) --b;
            if (b > 0 && b < e && buf[b - 1] == '$') tail = buf.substr(b - 1);
        }
        bool useTail = false;
        if (!tail.empty() && pendingText.size() >= tail.size() &&
            pendingText.compare(pendingText.size() - tail.size(), tail.size(), tail) == 0) {
            const std::string_view head = std::string_view(pendingText).substr(0, pendingText.size() - tail.size());
            bool seen = false;
            for (std::size_t p = head.find(tail); p != std::string_view::npos; p = head.find(tail, p + 1)) {
                const std::size_t after = p + tail.size();
                if (after >= head.size() || !isWordChar(head[after])) {
                    seen = true;
                    break;
                }
            }
            useTail = !seen;
        }
        if (useTail) partial.name = tail;
        return buildResult(all, closed.wasIncomplete, completedCount + stmts.size(), schema.get(), root,
                           useTail ? &partial : nullptr);
    }
};

StreamParser::StreamParser(std::shared_ptr<const CompiledSchema> schema, std::string rootName) : d_(new Impl) {
    d_->schema = std::move(schema);
    d_->root = std::move(rootName);
}
StreamParser::~StreamParser() = default;

ParseResultPtr StreamParser::push(std::string_view chunk, bool complete) {
    d_->buf.append(chunk);
    return d_->current(complete);
}

ParseResultPtr StreamParser::set(std::string_view fullText, bool complete) {
    if (fullText.size() < d_->buf.size() || fullText.compare(0, d_->buf.size(), d_->buf) != 0) reset();
    d_->buf.append(fullText.substr(d_->buf.size()));
    return d_->current(complete);
}

ParseResultPtr StreamParser::result(bool complete) {
    return d_->current(complete);
}

void StreamParser::reset() {
    d_->buf.clear();
    d_->cleaned.clear();
    d_->completedEnd = 0;
    d_->completed.clear();
    d_->completedCount = 0;
}

std::size_t StreamParser::completedStatements() const {
    return d_->completedCount;
}

}  // namespace openui

namespace openui {

Value toValue(const ValidationError& e) {
    Object o;
    o.set("code", e.code);
    o.set("component", e.component);
    o.set("path", e.path);
    o.set("message", e.message);
    if (e.statementId) o.set("statementId", *e.statementId);
    if (e.warning) o.set("severity", "warning");
    return makeObject(std::move(o));
}

namespace {
Value astOrNull(const AstPtr& a) {
    return a ? Value(a) : Value(nullptr);
}
Value strings(const std::vector<std::string>& v) {
    Array a;
    for (const auto& s : v) a.emplace_back(s);
    return makeArray(std::move(a));
}
}  // namespace

Value toValue(const ParseResult& r) {
    Object o;
    o.set("root", r.root ? Value(r.root) : Value(nullptr));
    if (r.rootExpression) o.set("rootExpression", Value(r.rootExpression));
    Object meta;
    meta.set("incomplete", r.meta.incomplete);
    meta.set("unresolved", strings(r.meta.unresolved));
    meta.set("orphaned", strings(r.meta.orphaned));
    meta.set("statementCount", static_cast<double>(r.meta.statementCount));
    Array errors;
    for (const auto& e : r.meta.errors) errors.push_back(toValue(e));
    meta.set("errors", makeArray(std::move(errors)));
    o.set("meta", makeObject(std::move(meta)));
    o.set("stateDeclarations", makeObject(r.stateDeclarations));
    Array queries;
    for (const auto& q : r.queryStatements) {
        Object qo;
        qo.set("statementId", q.statementId);
        qo.set("toolAST", astOrNull(q.toolAst));
        qo.set("argsAST", astOrNull(q.argsAst));
        qo.set("defaultsAST", astOrNull(q.defaultsAst));
        qo.set("refreshAST", astOrNull(q.refreshAst));
        if (!q.deps.empty()) qo.set("deps", strings(q.deps));
        if (!q.waitFor.empty()) qo.set("waitFor", strings(q.waitFor));
        qo.set("complete", q.complete);
        queries.push_back(makeObject(std::move(qo)));
    }
    o.set("queryStatements", makeArray(std::move(queries)));
    Array mutations;
    for (const auto& m : r.mutationStatements) {
        Object mo;
        mo.set("statementId", m.statementId);
        mo.set("toolAST", astOrNull(m.toolAst));
        mo.set("argsAST", astOrNull(m.argsAst));
        mutations.push_back(makeObject(std::move(mo)));
    }
    o.set("mutationStatements", makeArray(std::move(mutations)));
    return makeObject(std::move(o));
}

}  // namespace openui

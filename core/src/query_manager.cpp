// SPDX-License-Identifier: MIT
// A port of lang-core runtime/queryManager.ts. `await` points become callbacks re-posted through
// the scheduler, so a provider that answers synchronously still completes after the caller
// returns, as a resolved promise would.
#include "openui/query_manager.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "openui/js.hpp"
#include "openui/json.hpp"

namespace openui {

namespace {

struct QueryEntry {
    std::string toolName;
    Value args;
    Value defaults;
    std::string cacheKey;
    std::optional<std::string> prevCacheKey;
    bool loading = false;
    bool everFetched = false;
    double refreshInterval = 0;
    std::optional<Scheduler::TimerId> timer;
    bool needsRefetch = false;
    bool waiting = false;
    std::vector<std::string> waitFor;
    std::optional<OpenUIError> error;
    /// The error is from evaluating the statement (QueryNode::evalError), not from a fetch.
    bool evalFailed = false;
};

struct MutationEntry {
    std::string toolName;
    Value result;
    std::optional<OpenUIError> error;
};

struct CacheEntry {
    Value data;  // undefined: no data yet
    bool inFlight = false;
    bool failed = false;
};

Value mutationResult(const char* status) {
    Object o;
    o.set("status", status);
    return makeObject(std::move(o));
}

void stable(const Value& v, std::string& out);

void stableValue(const Value& v, std::string& out) {
    if (v.isUndefined()) {
        out += "\"__undefined__\"";
        return;
    }
    if (v.isNumber()) {
        const double n = v.asNumber();
        if (std::isnan(n))
            out += "\"__NaN__\"";
        else if (n == INFINITY)
            out += "\"__Inf__\"";
        else if (n == -INFINITY)
            out += "\"__-Inf__\"";
        else
            out += js::numberToString(n);
        return;
    }
    stable(v, out);
}

/// JSON.stringify with a replacer that sorts object keys and marks undefined/NaN/Infinity.
void stable(const Value& v, std::string& out) {
    if (v.isArray()) {
        out.push_back('[');
        bool first = true;
        for (const auto& x : v.asArray()) {
            if (!first) out.push_back(',');
            first = false;
            stableValue(x, out);
        }
        out.push_back(']');
        return;
    }
    if (v.isObject()) {
        std::vector<std::string> keys = v.asObject().keys();
        // Object.keys(...).sort(): UTF-16 code unit order; byte order of UTF-8 agrees except
        // for supplementary characters, which statement keys do not contain.
        std::sort(keys.begin(), keys.end());
        // The sorted object is rebuilt, so array-index keys come first again.
        Object sorted;
        for (const auto& k : keys) sorted.set(k, v.asObject().get(k));
        out.push_back('{');
        bool first = true;
        for (const auto& [k, x] : sorted.entries()) {
            if (!first) out.push_back(',');
            first = false;
            out += json::quote(k);
            out.push_back(':');
            stableValue(x, out);
        }
        out.push_back('}');
        return;
    }
    if (v.isObjectLike()) {
        // Elements, plans, bindings, AST: their JSON shape, keys sorted.
        stable(*json::parse(json::stringify(v)), out);
        return;
    }
    out += json::stringify(v);
}

std::string buildCacheKey(const std::string& toolName, const Value& args, const Value& deps) {
    std::string key = toolName + "::";
    std::string a;
    stableValue(args, a);
    key += a;
    if (!deps.isNullish()) {
        std::string d;
        stableValue(deps, d);
        key += "::" + d;
    }
    return key;
}

/// Evaluate a tool-name expression as `evaluate(ast) as string`: anything else is kept as its
/// string conversion only for cache keys and messages.
std::string toolNameOf(const Value& v) {
    if (v.isString()) return v.asString();
    if (v.isUndefined()) return "undefined";
    return js::toString(v);
}

}  // namespace

std::string QueryManager::stableStringify(const Value& v) {
    std::string out;
    stableValue(v, out);
    return out;
}

struct QueryManager::Impl : std::enable_shared_from_this<Impl> {
    std::shared_ptr<ToolProvider> provider;
    std::shared_ptr<Scheduler> scheduler;
    // Insertion-ordered maps, like JS Map.
    std::vector<std::pair<std::string, QueryEntry>> queries;
    std::vector<std::pair<std::string, MutationEntry>> mutations;
    std::map<std::string, std::shared_ptr<CacheEntry>> cache;
    std::map<ListenerId, std::function<void()>> listeners;
    ListenerId nextListener = 1;

    Value snapshot;
    std::string snapshotJson;
    std::vector<OpenUIError> snapshotErrors;
    std::uint64_t version = 0;
    bool disposed = false;
    std::uint64_t generation = 0;

    std::vector<QueryStatementInfo> statements;
    std::optional<std::function<QueryNode(const QueryStatementInfo&)>> toNode;
    std::map<std::string, QueryNode> nodes;
    std::map<std::string, std::map<std::string, Value>> seen;

    Impl() { rebuildSnapshot(); }

    QueryEntry* query(const std::string& id) {
        for (auto& [k, q] : queries)
            if (k == id) return &q;
        return nullptr;
    }
    const QueryEntry* query(const std::string& id) const {
        for (const auto& [k, q] : queries)
            if (k == id) return &q;
        return nullptr;
    }
    MutationEntry* mutation(const std::string& id) {
        for (auto& [k, m] : mutations)
            if (k == id) return &m;
        return nullptr;
    }
    const MutationEntry* mutation(const std::string& id) const {
        for (const auto& [k, m] : mutations)
            if (k == id) return &m;
        return nullptr;
    }
    CacheEntry* cacheEntry(const std::string& key) const {
        auto it = cache.find(key);
        return it == cache.end() ? nullptr : it->second.get();
    }

    // ── snapshot ──

    bool rebuildSnapshot() {
        Object out;
        Array loading, refetching, errorsV;
        std::vector<OpenUIError> errs;
        out.set("__openui_loading", Value());  // placeholders keep the key order
        out.set("__openui_refetching", Value());
        out.set("__openui_errors", Value());
        for (const auto& [sid, q] : queries) {
            out.set(sid, getResult(sid));
            if (isPending(sid)) {
                loading.emplace_back(sid);
                if (q.everFetched) refetching.emplace_back(sid);
            }
            if (q.error) {
                errs.push_back(*q.error);
                errorsV.push_back(q.error->toValue());
            }
        }
        for (const auto& [sid, m] : mutations) {
            out.set(sid, m.result);
            if (m.error) {
                errs.push_back(*m.error);
                errorsV.push_back(m.error->toValue());
            }
        }
        out.set("__openui_loading", makeArray(std::move(loading)));
        out.set("__openui_refetching", makeArray(std::move(refetching)));
        out.set("__openui_errors", makeArray(std::move(errorsV)));
        Value next = makeObject(std::move(out));
        std::string nextJson = json::stringify(next);
        if (!snapshot.isUndefined() && nextJson == snapshotJson) return false;
        snapshot = std::move(next);
        snapshotJson = std::move(nextJson);
        snapshotErrors = std::move(errs);
        ++version;
        return true;
    }

    void notify() {
        std::vector<std::function<void()>> current;
        for (const auto& [id, l] : listeners) current.push_back(l);
        for (const auto& l : current) l();
    }

    // ── fetch ──

    void executeFetch(const std::string& cacheKey, const std::string& statementId) {
        if (!provider) return;
        QueryEntry* q = query(statementId);
        if (!q) return;
        const std::string fetchKey = cacheKey;
        const std::string toolName = q->toolName;
        const Value args = q->args;
        auto& slot = cache[fetchKey];
        if (!slot) slot = std::make_shared<CacheEntry>();
        std::shared_ptr<CacheEntry> entry = slot;
        entry->inFlight = true;
        q->loading = true;
        rebuildSnapshot();
        notify();

        std::weak_ptr<Impl> weak = shared_from_this();
        std::shared_ptr<Scheduler> sched = scheduler;
        const Object argObj = args.isObject() ? args.asObject() : Object{};
        provider->callTool(toolName, argObj, [weak, sched, fetchKey, statementId, toolName, entry](ToolResult r) {
            sched->post([weak, fetchKey, statementId, toolName, entry, r = std::move(r)]() mutable {
                if (auto self = weak.lock()) self->fetchDone(fetchKey, statementId, toolName, entry, std::move(r));
            });
        });
    }

    void fetchDone(const std::string& fetchKey, const std::string& statementId, const std::string& toolName,
                   const std::shared_ptr<CacheEntry>& entry, ToolResult r) {
        QueryEntry* current = query(statementId);
        bool stale = !current || current->cacheKey != fetchKey;
        if (r.isOk()) {
            // A disposed manager skips the result, but `finally` still runs (it clears inFlight,
            // which a re-attached manager relies on).
            if (disposed) {
            } else if (stale) {
                entry->inFlight = false;
            } else {
                entry->data = r.data.isUndefined() ? Value(nullptr) : r.data;
                entry->failed = false;
                current->everFetched = true;
                for (auto& [sid, other] : queries)
                    if (other.cacheKey == fetchKey) other.error.reset();
                if (current->prevCacheKey && *current->prevCacheKey != fetchKey) {
                    const std::string prevKey = *current->prevCacheKey;
                    current->prevCacheKey.reset();
                    cleanupCacheEntry(prevKey);
                }
            }
        } else {
            OpenUIError failure;
            failure.source = "query";
            failure.component = "Query";
            failure.toolName = toolName;
            if (r.kind == ToolResult::Kind::NotFound) {
                failure.code = "tool-not-found";
                failure.message = "Query tool \"" + toolName + "\" not found";
                if (!r.available.empty()) {
                    std::string list;
                    for (std::size_t i = 0; i < r.available.size(); ++i) list += (i ? ", " : "") + r.available[i];
                    failure.hint = "Available tools: " + list;
                }
            } else if (r.kind == ToolResult::Kind::McpError) {
                failure.code = "mcp-error";
                failure.message = "Query \"" + toolName + "\" returned an error: " + r.message;
            } else {
                failure.code = "tool-error";
                failure.message = "Query \"" + toolName + "\" failed: " + r.message;
            }
            for (auto& [sid, q] : queries) {
                if (q.cacheKey != fetchKey) continue;
                OpenUIError e = failure;
                e.statementId = sid;
                q.error = e;
                entry->failed = true;
            }
        }
        // finally
        entry->inFlight = false;
        current = query(statementId);
        if (current && current->cacheKey == fetchKey) {
            current->loading = false;
            if (rebuildSnapshot()) notify();
            current = query(statementId);
            if (current && current->needsRefetch) {
                current->needsRefetch = false;
                executeFetch(current->cacheKey, statementId);
            }
        } else {
            if (rebuildSnapshot()) notify();
        }
        reevaluateReaders();
    }

    void cleanupCacheEntry(const std::string& key) {
        for (const auto& [sid, q] : queries)
            if (q.cacheKey == key || (q.prevCacheKey && *q.prevCacheKey == key)) return;
        cache.erase(key);
    }

    // ── evaluation ──

    QueryNode buildNode(const QueryStatementInfo& s) {
        std::map<std::string, Value> reads;
        for (const auto& id : s.waitFor) reads[id] = getData(id);
        QueryNode node = (*toNode)(s);
        seen[s.statementId] = std::move(reads);
        nodes[s.statementId] = node;
        return node;
    }

    void reevaluateReaders() {
        for (std::size_t round = 0; round <= statements.size(); ++round) {
            if (disposed || !toNode) return;
            std::set<std::string> stale;
            for (const auto& s : statements) {
                for (const auto& id : s.waitFor) {
                    auto seenIt = seen.find(s.statementId);
                    const Value before =
                        seenIt == seen.end() ? Value() : (seenIt->second.count(id) ? seenIt->second.at(id) : Value());
                    if (!getData(id).sameValue(before)) {
                        stale.insert(s.statementId);
                        break;
                    }
                }
            }
            if (stale.empty()) return;
            std::vector<QueryNode> next;
            const auto stmts = statements;  // buildNode may not mutate statements, but be safe
            for (const auto& s : stmts)
                next.push_back(stale.count(s.statementId) ? buildNode(s) : nodes[s.statementId]);
            applyNodes(next);
        }
    }

    void applyNodes(const std::vector<QueryNode>& queryNodes) {
        if (disposed) return;
        std::set<std::string> active;
        for (const auto& n : queryNodes) active.insert(n.statementId);
        for (std::size_t i = 0; i < queries.size();) {
            if (!active.count(queries[i].first)) {
                QueryEntry q = std::move(queries[i].second);
                queries.erase(queries.begin() + static_cast<long>(i));
                if (q.timer) scheduler->stopTimer(*q.timer);
                cleanupCacheEntry(q.cacheKey);
                if (q.prevCacheKey) cleanupCacheEntry(*q.prevCacheKey);
            } else {
                ++i;
            }
        }
        for (const auto& node : queryNodes) {
            if (!node.complete) continue;
            if (node.evalError) {
                // Not run: its expression failed. Its error stands in for a result, so the rest of
                // the response still renders (lang-core throws out of the whole commit here).
                QueryEntry* q = query(node.statementId);
                if (!q) {
                    queries.emplace_back(node.statementId, QueryEntry{});
                    q = query(node.statementId);
                }
                if (q->timer) {
                    scheduler->stopTimer(*q->timer);
                    q->timer.reset();
                }
                q->refreshInterval = 0;
                q->toolName.clear();
                OpenUIError e;
                e.source = "query";
                e.code = "runtime-error";
                e.component = "Query";
                e.statementId = node.statementId;
                e.message = "Query " + node.statementId + " could not be evaluated: " + *node.evalError;
                e.hint = "Check the Query's tool name and arguments";
                q->error = std::move(e);
                q->evalFailed = true;
                continue;
            }
            const std::string cacheKey = buildCacheKey(node.toolName, node.args, node.deps);
            if (QueryEntry* existing = query(node.statementId)) {
                if (existing->cacheKey != cacheKey) existing->prevCacheKey = existing->cacheKey;
                existing->toolName = node.toolName;
                existing->args = node.args;
                existing->defaults = node.defaults;
                existing->cacheKey = cacheKey;
            } else {
                QueryEntry q;
                q.toolName = node.toolName;
                q.args = node.args;
                q.defaults = node.defaults;
                q.cacheKey = cacheKey;
                queries.emplace_back(node.statementId, std::move(q));
            }
            QueryEntry* q = query(node.statementId);
            if (q->evalFailed) {
                q->evalFailed = false;
                q->error.reset();
            }
            q->waitFor = node.waitFor;
            q->waiting = std::any_of(node.waitFor.begin(), node.waitFor.end(),
                                     [&](const std::string& dep) { return getData(dep).isUndefined(); });
            if (q->waiting) continue;

            const CacheEntry* entry = cacheEntry(cacheKey);
            const bool settled = entry && (!entry->data.isUndefined() || entry->failed);
            if (provider && !settled && !(entry && entry->inFlight)) {
                executeFetch(cacheKey, node.statementId);
                q = query(node.statementId);
            }

            const double newInterval = node.refreshInterval.isUndefined() || node.refreshInterval.isNull()
                                           ? 0
                                           : js::toNumber(node.refreshInterval);
            if (!(newInterval == q->refreshInterval) && !(std::isnan(newInterval) && std::isnan(q->refreshInterval))) {
                if (q->timer) {
                    scheduler->stopTimer(*q->timer);
                    q->timer.reset();
                }
                if (newInterval > 0) {
                    std::weak_ptr<Impl> weak = shared_from_this();
                    const std::string sid = node.statementId;
                    q->timer = scheduler->startTimer(newInterval * 1000, [weak, sid] {
                        auto self = weak.lock();
                        if (!self || self->disposed || !self->provider) return;
                        QueryEntry* qe = self->query(sid);
                        if (!qe || qe->waiting) return;
                        const CacheEntry* e = self->cacheEntry(qe->cacheKey);
                        if (!(e && e->inFlight)) self->executeFetch(qe->cacheKey, sid);
                    });
                }
                q->refreshInterval = newInterval;
            }
        }
        if (rebuildSnapshot()) notify();
    }

    // ── accessors ──

    Value getData(const std::string& id) const {
        const QueryEntry* q = query(id);
        if (!q) return Value();
        const CacheEntry* e = cacheEntry(q->cacheKey);
        Value data = e ? e->data : Value();
        if (!data.isUndefined() || !q->prevCacheKey) return data;
        const CacheEntry* prev = cacheEntry(*q->prevCacheKey);
        return prev ? prev->data : Value();
    }

    bool isPending(const std::string& id, std::set<std::string>& visited) const {
        const QueryEntry* q = query(id);
        if (!q || visited.count(id)) return false;
        visited.insert(id);
        if (q->loading) return true;
        if (!q->waiting) return false;
        for (const auto& dep : q->waitFor)
            if (isPending(dep, visited)) return true;
        return false;
    }
    bool isPending(const std::string& id) const {
        std::set<std::string> visited;
        return isPending(id, visited);
    }

    Value getResult(const std::string& id) const {
        const QueryEntry* q = query(id);
        if (!q) return nullptr;
        Value data = getData(id);
        return data.isUndefined() ? q->defaults : data;
    }

    void invalidate(const std::vector<std::string>& ids) {
        if (disposed || !provider) return;
        std::vector<std::string> targets;
        if (!ids.empty()) {
            for (const auto& id : ids)
                if (query(id)) targets.push_back(id);
        } else {
            for (const auto& [sid, q] : queries) targets.push_back(sid);
        }
        for (const auto& sid : targets) {
            QueryEntry* q = query(sid);
            if (!q || q->waiting) continue;
            const CacheEntry* e = cacheEntry(q->cacheKey);
            if (e && e->inFlight)
                q->needsRefetch = true;
            else
                executeFetch(q->cacheKey, sid);
        }
    }

    // ── mutations ──

    void registerMutations(const std::vector<MutationNode>& nodesIn) {
        std::set<std::string> active;
        for (const auto& n : nodesIn) active.insert(n.statementId);
        mutations.erase(
            std::remove_if(mutations.begin(), mutations.end(), [&](const auto& m) { return !active.count(m.first); }),
            mutations.end());
        for (const auto& node : nodesIn) {
            if (MutationEntry* existing = mutation(node.statementId)) {
                if (existing->toolName != node.toolName) {
                    existing->toolName = node.toolName;
                    Object o;
                    o.set("status", "idle");
                    o.set("data", nullptr);
                    o.set("error", nullptr);
                    existing->result = makeObject(std::move(o));
                    existing->error.reset();
                }
            } else {
                mutations.emplace_back(node.statementId,
                                       MutationEntry{node.toolName, mutationResult("idle"), std::nullopt});
            }
        }
        if (rebuildSnapshot()) notify();
    }

    void fireMutation(const std::string& statementId, const Object& args, const std::function<void(bool)>& done,
                      const std::vector<std::string>& refresh) {
        if (disposed || !provider) return done(false);
        MutationEntry* m = mutation(statementId);
        if (!m) return done(false);
        const Value& status = m->result.isObject() ? m->result.asObject().get("status") : Value();
        if (status.isString() && status.asString() == "loading") return done(false);
        const std::uint64_t gen = generation;
        m->result = mutationResult("loading");
        rebuildSnapshot();
        notify();
        const std::string toolName = m->toolName;
        std::weak_ptr<Impl> weak = shared_from_this();
        std::shared_ptr<Scheduler> sched = scheduler;
        provider->callTool(toolName, args, [weak, sched, statementId, toolName, gen, refresh, done](ToolResult r) {
            sched->post([weak, statementId, toolName, gen, refresh, done, r = std::move(r)]() {
                auto self = weak.lock();
                if (!self) return done(false);
                self->mutationDone(statementId, toolName, gen, refresh, done, r);
            });
        });
    }

    void mutationDone(const std::string& statementId, const std::string& toolName, std::uint64_t gen,
                      const std::vector<std::string>& refresh, const std::function<void(bool)>& done,
                      const ToolResult& r) {
        if (disposed || gen != generation) return done(false);
        MutationEntry* m = mutation(statementId);
        bool success = false;
        if (r.isOk()) {
            Object o;
            o.set("status", "success");
            o.set("data", r.data);
            if (m) {
                m->result = makeObject(std::move(o));
                m->error.reset();
            }
            success = true;
        } else if (m) {
            const std::string msg = r.kind == ToolResult::Kind::McpError ? "MCP tool error: " + r.message : r.message;
            Object o;
            o.set("status", "error");
            o.set("error", msg);
            m->result = makeObject(std::move(o));
            OpenUIError e;
            e.source = "mutation";
            e.statementId = statementId;
            e.component = "Mutation";
            e.toolName = m->toolName;
            if (r.kind == ToolResult::Kind::NotFound) {
                e.code = "tool-not-found";
                e.message = "Mutation tool \"" + m->toolName + "\" not found";
                if (!r.available.empty()) {
                    std::string list;
                    for (std::size_t i = 0; i < r.available.size(); ++i) list += (i ? ", " : "") + r.available[i];
                    e.hint = "Available tools: " + list;
                }
            } else if (r.kind == ToolResult::Kind::McpError) {
                e.code = "mcp-error";
                e.message = "Mutation \"" + m->toolName + "\" returned an error: " + r.message;
            } else {
                e.code = "tool-error";
                e.message = "Mutation \"" + m->toolName + "\" failed: " + msg;
            }
            m->error = e;
        }
        (void)toolName;
        rebuildSnapshot();
        notify();
        if (success && !refresh.empty()) invalidate(refresh);
        done(success);
    }
};

QueryManager::QueryManager(std::shared_ptr<ToolProvider> provider, std::shared_ptr<Scheduler> scheduler)
    : d_(std::make_shared<Impl>()) {
    d_->provider = std::move(provider);
    d_->scheduler = std::move(scheduler);
}

QueryManager::~QueryManager() {
    dispose();
}

void QueryManager::evaluateStatements(const std::vector<QueryStatementInfo>& statements,
                                      const EvaluationContext& context, const ExtraDeps& extraDeps) {
    if (d_->disposed) return;
    d_->statements = statements;
    d_->toNode = [context, extraDeps](const QueryStatementInfo& s) {
        QueryNode n;
        n.statementId = s.statementId;
        n.complete = s.complete;
        n.waitFor = s.waitFor;
        try {
            n.toolName = s.toolAst ? toolNameOf(evaluate(s.toolAst, context)) : "";
        } catch (const std::exception& e) {
            n.evalError = e.what();
            return n;
        }
        auto fail = [&](std::string why) {
            n.evalError = std::move(why);
            n.args = Value(nullptr);
            n.defaults = Value(nullptr);
            n.deps = Value();
            n.refreshInterval = Value();
            return n;
        };
        try {
            Object deps;
            for (const auto& ref : s.deps) deps.set(ref, context.getState(ref));
            if (extraDeps) {
                const Value extra = extraDeps(n.toolName);
                if (extra.isObject())
                    for (const auto& [k, v] : extra.asObject().entries()) deps.set(k, v);
            }
            n.args = s.argsAst ? evaluate(s.argsAst, context) : Value(nullptr);
            n.defaults = s.defaultsAst ? evaluate(s.defaultsAst, context) : Value(nullptr);
            n.refreshInterval = s.refreshAst ? evaluate(s.refreshAst, context) : Value();
            if (deps.size() > 0) n.deps = makeObject(std::move(deps));
        } catch (const std::exception& e) {
            return fail(e.what());
        }
        // They are kept as JSON (the cache key, the snapshot), and an action plan among them
        // prints its expressions, which share parts: bounded like every such text (D16).
        for (const Value* v : {&n.args, &n.defaults, &n.deps})
            if (!json::printsWithin(*v, json::kMaxSharedText))
                return fail("its arguments, defaults or dependencies are more than 16 MiB as JSON");
        return n;
    };
    d_->nodes.clear();
    d_->seen.clear();
    std::vector<QueryNode> built;
    for (const auto& s : statements) built.push_back(d_->buildNode(s));
    d_->applyNodes(built);
    d_->reevaluateReaders();
}

void QueryManager::evaluateQueries(const std::vector<QueryNode>& nodes) {
    d_->statements.clear();
    d_->toNode.reset();
    d_->nodes.clear();
    d_->seen.clear();
    d_->applyNodes(nodes);
}

Value QueryManager::getResult(const std::string& id) const {
    return d_->getResult(id);
}

std::optional<std::pair<std::string, Value>> QueryManager::getCall(const std::string& id) const {
    const QueryEntry* q = d_->query(id);
    if (!q) return std::nullopt;
    return std::make_pair(q->toolName, q->args);
}

bool QueryManager::isLoading(const std::string& id) const {
    return d_->isPending(id);
}

bool QueryManager::isAnyLoading() const {
    return std::any_of(d_->queries.begin(), d_->queries.end(), [](const auto& q) { return q.second.loading; });
}

void QueryManager::invalidate(const std::vector<std::string>& ids) {
    d_->invalidate(ids);
}

void QueryManager::registerMutations(const std::vector<MutationNode>& nodes) {
    d_->registerMutations(nodes);
}

void QueryManager::fireMutation(const std::string& id, const Object& args, const std::function<void(bool)>& done,
                                const std::vector<std::string>& refresh) {
    d_->fireMutation(id, args, done, refresh);
}

Value QueryManager::getMutationResult(const std::string& id) const {
    const MutationEntry* m = d_->mutation(id);
    return m ? m->result : Value();
}

QueryManager::ListenerId QueryManager::subscribe(std::function<void()> listener) {
    const ListenerId id = d_->nextListener++;
    d_->listeners[id] = std::move(listener);
    return id;
}

void QueryManager::unsubscribe(ListenerId id) {
    d_->listeners.erase(id);
}

const Value& QueryManager::snapshot() const {
    return d_->snapshot;
}
std::uint64_t QueryManager::version() const {
    return d_->version;
}
const std::vector<OpenUIError>& QueryManager::errors() const {
    return d_->snapshotErrors;
}
bool QueryManager::hasProvider() const {
    return d_->provider != nullptr;
}

void QueryManager::activate() {
    d_->disposed = false;
}

void QueryManager::dispose() {
    if (!d_) return;
    d_->disposed = true;
    ++d_->generation;
    d_->listeners.clear();
    for (auto& [sid, q] : d_->queries) {
        if (q.timer) {
            d_->scheduler->stopTimer(*q.timer);
            q.timer.reset();
        }
        q.refreshInterval = 0;
        q.loading = false;
        q.needsRefetch = false;
    }
    d_->mutations.clear();
}

}  // namespace openui

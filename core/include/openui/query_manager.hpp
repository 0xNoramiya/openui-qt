// SPDX-License-Identifier: MIT
// Reactive data fetching for Query() and Mutation() (lang-core runtime/queryManager.ts).
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "openui/errors.hpp"
#include "openui/evaluator.hpp"
#include "openui/parser.hpp"
#include "openui/runtime_support.hpp"

namespace openui {

/// An evaluated query (`QueryNode`).
struct QueryNode {
    std::string statementId;
    std::string toolName;
    Value args;
    Value defaults;
    /// Part of the cache key: a change refetches. Undefined when there are none.
    Value deps;
    /// Seconds; undefined when absent.
    Value refreshInterval;
    bool complete = true;
    std::vector<std::string> waitFor;
    /// Set when the query's tool, args, defaults or refresh interval could not be evaluated: the
    /// query does not run and reports this as its error (docs/SPEC_NOTES.md D18).
    std::optional<std::string> evalError;
};

struct MutationNode {
    std::string statementId;
    std::string toolName;
};

/// Runs `ParseResult.queryStatements` and mutations against a tool provider.
///
/// Semantics follow lang-core exactly: queries are cached by `tool::stableStringify(args)::deps`,
/// a changed key keeps showing the previous data while the new key loads, a failed key is not
/// refetched until invalidated, a query that reads another query's result waits for it and is
/// re-evaluated when that result changes, and `fireMutation` reports false (halting an action
/// plan) on no provider, unknown mutation, double submit, failure or disposal.
class QueryManager {
public:
    QueryManager(std::shared_ptr<ToolProvider> provider, std::shared_ptr<Scheduler> scheduler);
    ~QueryManager();
    QueryManager(const QueryManager&) = delete;
    QueryManager& operator=(const QueryManager&) = delete;

    using ExtraDeps = std::function<Value(const std::string& toolName)>;

    /// `context` is read on every evaluation, so it must return live values.
    void evaluateStatements(const std::vector<QueryStatementInfo>& statements, const EvaluationContext& context,
                            const ExtraDeps& extraDeps = {});
    void evaluateQueries(const std::vector<QueryNode>& nodes);
    /// The fetched data, the previous key's data while loading, else the defaults; null if unknown.
    [[nodiscard]] Value getResult(const std::string& statementId) const;
    [[nodiscard]] std::optional<std::pair<std::string, Value>> getCall(const std::string& statementId) const;
    [[nodiscard]] bool isLoading(const std::string& statementId) const;
    [[nodiscard]] bool isAnyLoading() const;
    void invalidate(const std::vector<std::string>& statementIds = {});
    void registerMutations(const std::vector<MutationNode>& nodes);
    /// `done(ok)`; ok is false when the plan must halt.
    void fireMutation(const std::string& statementId, const Object& evaluatedArgs,
                      const std::function<void(bool)>& done, const std::vector<std::string>& refreshQueryIds = {});
    /// `{status, data?, error?}`, or undefined for an unknown mutation.
    [[nodiscard]] Value getMutationResult(const std::string& statementId) const;

    using ListenerId = std::uint64_t;
    ListenerId subscribe(std::function<void()> listener);
    void unsubscribe(ListenerId id);
    /// `{__openui_loading, __openui_refetching, __openui_errors, <id>: result...}`.
    [[nodiscard]] const Value& snapshot() const;
    [[nodiscard]] std::uint64_t version() const;
    /// The errors in the snapshot (query and mutation failures).
    [[nodiscard]] const std::vector<OpenUIError>& errors() const;
    [[nodiscard]] bool hasProvider() const;

    void activate();
    void dispose();

    /// `stableStringify`: JSON with sorted keys and markers for undefined/NaN/Infinity.
    static std::string stableStringify(const Value& v);

private:
    struct Impl;
    std::shared_ptr<Impl> d_;
};

}  // namespace openui

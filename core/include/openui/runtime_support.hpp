// SPDX-License-Identifier: MIT
// Async plumbing for the runtime: a scheduler (the host's event loop), tool providers, and the
// reactive store (lang-core runtime/store.ts, runtime/toolProvider.ts, runtime/mcp.ts).
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "openui/value.hpp"

namespace openui {

// ─── Scheduler ───

/// The host's event loop. Everything the runtime does runs on the thread that owns it; `post` must
/// be callable from any thread when tool providers complete elsewhere.
class Scheduler {
public:
    using TimerId = std::uint64_t;
    virtual ~Scheduler() = default;
    /// Run `task` later on the owner thread, after the current call stack (a JS microtask/task).
    virtual void post(std::function<void()> task) = 0;
    /// Run `task` every `intervalMs` until stopped.
    virtual TimerId startTimer(double intervalMs, std::function<void()> task) = 0;
    virtual void stopTimer(TimerId id) = 0;
};

/// A deterministic scheduler for tests and the CLI: tasks run when `run()` is called; timers
/// fire against a virtual clock advanced by `advance()`.
class ManualScheduler final : public Scheduler {
public:
    void post(std::function<void()> task) override;
    TimerId startTimer(double intervalMs, std::function<void()> task) override;
    void stopTimer(TimerId id) override;
    /// Run posted tasks (and the tasks they post) until the queue is empty. Returns the count.
    std::size_t run(std::size_t limit = 100000);
    /// Move the virtual clock, firing due timers (running posted tasks after each).
    void advance(double ms);
    [[nodiscard]] bool idle() const { return queue_.empty(); }
    [[nodiscard]] double now() const { return now_; }

private:
    struct Timer {
        double interval;
        double next;
        std::function<void()> task;
    };
    std::vector<std::function<void()>> queue_;
    std::map<TimerId, Timer> timers_;
    TimerId nextId_ = 1;
    double now_ = 0;
};

// ─── Tools ───

/// The outcome of a tool call. The kinds map to lang-core's error codes: `NotFound` is
/// ToolNotFoundError ("tool-not-found"), `McpError` is McpToolError ("mcp-error"), `Error` is any
/// other failure ("tool-error").
struct ToolResult {
    enum class Kind { Ok, NotFound, McpError, Error };
    Kind kind = Kind::Ok;
    Value data;
    /// Error text: the exception message, or the MCP tool's error text.
    std::string message;
    /// For NotFound: the tools the provider has.
    std::vector<std::string> available;

    static ToolResult ok(Value data);
    static ToolResult notFound(const std::string& tool, std::vector<std::string> available);
    static ToolResult mcpError(std::string text);
    static ToolResult error(std::string message);
    [[nodiscard]] bool isOk() const { return kind == Kind::Ok; }
};

using ToolCallback = std::function<void(ToolResult)>;

/// Runs Query() and Mutation() tools. `done` may be called synchronously, later, or from another
/// thread (the runtime re-posts it through its scheduler). It must be called exactly once.
class ToolProvider {
public:
    virtual ~ToolProvider() = default;
    virtual void callTool(const std::string& name, const Object& args, ToolCallback done) = 0;
};

/// A function map: `{ tool_name: (args, done) => ... }` (lang-core's function-map provider).
class FunctionToolProvider : public ToolProvider {
public:
    using AsyncFn = std::function<void(const Object& args, ToolCallback done)>;
    using SyncFn = std::function<Value(const Object& args)>;
    void add(const std::string& name, AsyncFn fn);
    /// A synchronous tool; throwing reports a "tool-error".
    void addSync(const std::string& name, SyncFn fn);
    void remove(const std::string& name);
    [[nodiscard]] std::vector<std::string> names() const;
    void callTool(const std::string& name, const Object& args, ToolCallback done) override;

private:
    std::vector<std::string> order_;
    std::unordered_map<std::string, AsyncFn> fns_;
};

/// `extractToolResult`: the data of an MCP `tools/call` result (`structuredContent`, else the
/// text content parsed as JSON, else the text), or McpError when `isError`.
ToolResult extractMcpToolResult(const Value& callToolResult);

/// The message lang-core puts in ToolNotFoundError.
std::string toolNotFoundMessage(const std::string& tool, const std::vector<std::string>& available);

// ─── Store ───

/// Reactive state (`$variables` and form state). Insertion-ordered like a JS Map.
class Store {
public:
    using Listener = std::function<void()>;
    using ListenerId = std::uint64_t;

    [[nodiscard]] const Value& get(const std::string& name) const;
    /// `pristine` restores a declared default that a later parse may still replace.
    void set(const std::string& name, const Value& value, bool pristine = false);
    ListenerId subscribe(Listener listener);
    void unsubscribe(ListenerId id);
    /// The state as an object; the same object until something changes.
    [[nodiscard]] const Value& snapshot() const { return snapshot_; }
    /// Increments on every change (the snapshot's identity).
    [[nodiscard]] std::uint64_t version() const { return version_; }
    void initialize(const Object& defaults, const Object& persisted);
    void dispose();

private:
    void rebuildSnapshot();
    void notify();
    std::vector<std::pair<std::string, Value>> state_;
    std::unordered_map<std::string, std::size_t> index_;
    std::unordered_set<std::string> pristine_;
    std::map<ListenerId, Listener> listeners_;
    ListenerId nextListener_ = 1;
    Value snapshot_ = makeObject({});
    std::uint64_t version_ = 0;
};

}  // namespace openui

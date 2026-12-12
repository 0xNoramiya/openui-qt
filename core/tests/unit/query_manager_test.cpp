// SPDX-License-Identifier: MIT
// Port of lang-core runtime/__tests__/queryManager.test.ts. vi.useFakeTimers() maps to
// ManualScheduler's virtual clock; `flushMicrotasks` to ManualScheduler::run().
#include <memory>

#include "openui/query_manager.hpp"
#include "openui/runtime_support.hpp"
#include "runtime_test_support.hpp"
#include "test.hpp"

using namespace openui;
using openui_test::J;

namespace {

QueryNode node(const std::string& statementId, double refreshInterval = 0) {
    QueryNode n;
    n.statementId = statementId;
    n.toolName = "get_data";
    n.args = makeObject({});
    n.defaults = makeObject({});
    n.deps = nullptr;
    n.refreshInterval = refreshInterval;
    n.complete = true;
    return n;
}

/// `vi.fn().mockResolvedValue({ ok: true })`, counting calls.
struct Counting : ToolProvider {
    int calls = 0;
    void callTool(const std::string&, const Object&, ToolCallback done) override {
        ++calls;
        done(ToolResult::ok(J(R"({"ok": true})")));
    }
};

struct Fixture {
    std::shared_ptr<Counting> tools = std::make_shared<Counting>();
    std::shared_ptr<ManualScheduler> scheduler = std::make_shared<ManualScheduler>();
    QueryManager qm{tools, scheduler};
    void flushMicrotasks() {
        for (int i = 0; i < 5; ++i) scheduler->run();
    }
    void advance(double ms) {
        scheduler->advance(ms);
        scheduler->run();
    }
};

}  // namespace

TEST("queryManager: fires the refresh timer periodically on a steady mount") {
    Fixture f;
    f.qm.evaluateQueries({node("q1", 5)});
    f.flushMicrotasks();
    const int afterMount = f.tools->calls;

    f.advance(5000);
    f.flushMicrotasks();
    CHECK(f.tools->calls > afterMount);

    const int afterFirstTick = f.tools->calls;
    f.advance(5000);
    f.flushMicrotasks();
    CHECK(f.tools->calls > afterFirstTick);
}

TEST("queryManager: re-creates the refresh timer after dispose() + re-evaluate (StrictMode re-attach)") {
    Fixture f;
    // Mount 1
    f.qm.evaluateQueries({node("q1", 5)});
    f.flushMicrotasks();
    // StrictMode cleanup
    f.qm.dispose();
    // StrictMode re-attach
    f.qm.activate();
    f.qm.evaluateQueries({node("q1", 5)});
    f.flushMicrotasks();

    const int before = f.tools->calls;
    f.advance(5000);
    f.flushMicrotasks();
    CHECK(f.tools->calls > before);
}

TEST("queryManager: clears the timer when the interval is removed") {
    Fixture f;
    f.qm.evaluateQueries({node("q1", 5)});
    f.flushMicrotasks();
    // Drop the refresh interval
    f.qm.evaluateQueries({node("q1", 0)});
    f.flushMicrotasks();

    const int before = f.tools->calls;
    f.advance(30000);
    f.flushMicrotasks();
    CHECK_EQ(f.tools->calls, before);
}

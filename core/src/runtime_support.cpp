// SPDX-License-Identifier: MIT
#include "openui/runtime_support.hpp"

#include <algorithm>
#include <stdexcept>

#include "openui/json.hpp"

namespace openui {

// ─── ManualScheduler ───

void ManualScheduler::post(std::function<void()> task) {
    queue_.push_back(std::move(task));
}

Scheduler::TimerId ManualScheduler::startTimer(double intervalMs, std::function<void()> task) {
    const TimerId id = nextId_++;
    timers_[id] = Timer{intervalMs, now_ + intervalMs, std::move(task)};
    return id;
}

void ManualScheduler::stopTimer(TimerId id) {
    timers_.erase(id);
}

std::size_t ManualScheduler::run(std::size_t limit) {
    std::size_t n = 0;
    while (!queue_.empty() && n < limit) {
        auto task = std::move(queue_.front());
        queue_.erase(queue_.begin());
        task();
        ++n;
    }
    return n;
}

void ManualScheduler::advance(double ms) {
    const double target = now_ + ms;
    while (true) {
        auto due = std::min_element(timers_.begin(), timers_.end(),
                                    [](const auto& a, const auto& b) { return a.second.next < b.second.next; });
        if (due == timers_.end() || due->second.next > target) break;
        now_ = due->second.next;
        due->second.next += std::max(due->second.interval, 1.0);
        auto task = due->second.task;  // the timer may be stopped by its own task
        task();
        run();
    }
    now_ = target;
}

// ─── Tools ───

ToolResult ToolResult::ok(Value data) {
    ToolResult r;
    r.data = std::move(data);
    return r;
}

std::string toolNotFoundMessage(const std::string& tool, const std::vector<std::string>& available) {
    std::string list;
    for (std::size_t i = 0; i < available.size(); ++i) list += (i ? ", " : "") + available[i];
    return "[openui] No handler for tool \"" + tool + "\". Available: " + (list.empty() ? "(none)" : list);
}

ToolResult ToolResult::notFound(const std::string& tool, std::vector<std::string> available) {
    ToolResult r;
    r.kind = Kind::NotFound;
    r.message = toolNotFoundMessage(tool, available);
    r.available = std::move(available);
    return r;
}

ToolResult ToolResult::mcpError(std::string text) {
    ToolResult r;
    r.kind = Kind::McpError;
    r.message = std::move(text);
    return r;
}

ToolResult ToolResult::error(std::string message) {
    ToolResult r;
    r.kind = Kind::Error;
    r.message = std::move(message);
    return r;
}

void FunctionToolProvider::add(const std::string& name, AsyncFn fn) {
    if (!fns_.count(name)) order_.push_back(name);
    fns_[name] = std::move(fn);
}

void FunctionToolProvider::addSync(const std::string& name, SyncFn fn) {
    add(name, [fn = std::move(fn)](const Object& args, const ToolCallback& done) {
        Value result;
        try {
            result = fn(args);
        } catch (const std::exception& e) {
            done(ToolResult::error(e.what()));
            return;
        }
        done(ToolResult::ok(std::move(result)));
    });
}

void FunctionToolProvider::remove(const std::string& name) {
    fns_.erase(name);
    order_.erase(std::remove(order_.begin(), order_.end(), name), order_.end());
}

std::vector<std::string> FunctionToolProvider::names() const {
    return order_;
}

void FunctionToolProvider::callTool(const std::string& name, const Object& args, ToolCallback done) {
    auto it = fns_.find(name);
    if (it == fns_.end()) {
        done(ToolResult::notFound(name, order_));
        return;
    }
    it->second(args, std::move(done));
}

ToolResult extractMcpToolResult(const Value& result) {
    const Object empty;
    const Object& r = result.isObject() ? result.asObject() : empty;
    const Value& content = r.get("content");
    auto texts = [&] {
        std::vector<std::string> out;
        if (content.isArray())
            for (const auto& c : content.asArray()) {
                if (!c.isObject() || !c.asObject().get("type").strictEquals(Value("text"))) continue;
                const Value& t = c.asObject().get("text");
                out.push_back(t.isString() ? t.asString() : std::string());
            }
        return out;
    };
    const Value& isError = r.get("isError");
    if (isError.isBool() && isError.asBool()) {
        std::string text;
        const auto parts = texts();
        for (std::size_t i = 0; i < parts.size(); ++i) text += (i ? "\n" : "") + parts[i];
        return ToolResult::mcpError(text.empty() ? "Unknown error" : text);
    }
    const Value& structured = r.get("structuredContent");
    if (!structured.isNullish()) return ToolResult::ok(structured);
    const auto parts = texts();
    if (!parts.empty()) {
        std::string text;
        for (const auto& p : parts) text += p;
        if (auto parsed = json::parse(text)) return ToolResult::ok(*parsed);
        return ToolResult::ok(text);
    }
    return ToolResult::ok(nullptr);
}

// ─── Store ───

const Value& Store::get(const std::string& name) const {
    static const Value undefined;
    auto it = index_.find(name);
    return it == index_.end() ? undefined : state_[it->second].second;
}

namespace {
/// store.ts set(): Object.is, then a shallow compare of plain objects.
bool unchanged(const Value& existing, const Value& value) {
    if (existing.sameValue(value)) return true;
    if (!existing.isObject() || !value.isObject()) return false;
    const Object& a = value.asObject();
    const Object& b = existing.asObject();
    if (a.size() != b.size()) return false;
    // `existing[k]` of a missing key is undefined, as in JS.
    for (const auto& [k, v] : a.entries())
        if (!v.sameValue(b.get(k))) return false;
    return true;
}
}  // namespace

void Store::set(const std::string& name, const Value& value, bool pristine) {
    if (pristine)
        pristine_.insert(name);
    else
        pristine_.erase(name);
    auto it = index_.find(name);
    if (it != index_.end()) {
        if (unchanged(state_[it->second].second, value)) return;
        state_[it->second].second = value;
    } else {
        index_[name] = state_.size();
        state_.emplace_back(name, value);
    }
    rebuildSnapshot();
    notify();
}

Store::ListenerId Store::subscribe(Listener listener) {
    const ListenerId id = nextListener_++;
    listeners_[id] = std::move(listener);
    return id;
}

void Store::unsubscribe(ListenerId id) {
    listeners_.erase(id);
}

void Store::initialize(const Object& defaults, const Object& persisted) {
    bool changed = false;
    auto put = [&](const std::string& key, const Value& v) {
        auto it = index_.find(key);
        if (it != index_.end()) {
            state_[it->second].second = v;
        } else {
            index_[key] = state_.size();
            state_.emplace_back(key, v);
        }
    };
    for (const auto& [key, v] : persisted.entries()) {
        pristine_.erase(key);
        auto it = index_.find(key);
        if (it == index_.end() || !state_[it->second].second.sameValue(v)) {
            put(key, v);
            changed = true;
        }
    }
    for (const auto& [key, v] : defaults.entries()) {
        auto it = index_.find(key);
        if (it == index_.end()) {
            put(key, v);
            pristine_.insert(key);
            changed = true;
        } else if (pristine_.count(key) && !state_[it->second].second.sameValue(v)) {
            put(key, v);
            changed = true;
        }
    }
    if (changed) {
        rebuildSnapshot();
        notify();
    }
}

void Store::dispose() {
    state_.clear();
    index_.clear();
    pristine_.clear();
    listeners_.clear();
    snapshot_ = makeObject({});
    ++version_;
}

void Store::rebuildSnapshot() {
    Object o;
    for (const auto& [k, v] : state_) o.set(k, v);
    snapshot_ = makeObject(std::move(o));
    ++version_;
}

void Store::notify() {
    // Copy: a listener may unsubscribe itself or others.
    std::vector<Listener> current;
    current.reserve(listeners_.size());
    for (const auto& [id, l] : listeners_) current.push_back(l);
    for (const auto& l : current) l();
}

}  // namespace openui

// SPDX-License-Identifier: MIT
// One message's runtime (lang-core runtime/renderer/*: runtime.ts, actions.ts, state.ts, errors.ts,
// tools.ts, functions.ts). Framework ports drive it: render → mount (first time) or commit, and
// render again when it notifies. It owns the parser, store, query manager and error list.
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "openui/errors.hpp"
#include "openui/evaluator.hpp"
#include "openui/form_validation.hpp"
#include "openui/message.hpp"
#include "openui/parser.hpp"
#include "openui/query_manager.hpp"
#include "openui/runtime_support.hpp"

namespace openui {

/// A component library as the runtime needs it: the JSON Schema, the root component, which props
/// are two-way bindable, function implementations and the prompt spec.
struct RuntimeLibrary {
    Value schema;
    std::string root;
    std::shared_ptr<const CompiledSchema> compiled;
    /// component → bindable props (signatures with `$binding<...>`).
    std::map<std::string, std::set<std::string>> bindable;
    FunctionMap functions;
    /// `library.toSpec()` when known (for prompts), else undefined.
    Value spec;
    Value promptOptions;
    std::vector<std::string> componentNames;

    [[nodiscard]] bool isReactive(const std::string& component, const std::string& prop) const;
    [[nodiscard]] SchemaContext schemaContext() const;

    /// From a library dump (`{ root, spec, schema, promptOptions }`, see library/*.json) or a
    /// fixture library (`{ root, schema, components: { Name: { signature } } }`).
    static std::shared_ptr<RuntimeLibrary> fromJson(const Value& json);
};

/// What `onAction` receives.
struct ActionEvent {
    std::string type;
    Object params;
    std::string humanFriendlyMessage;
    Value formState;  // undefined when absent
    std::optional<std::string> formName;
    [[nodiscard]] Value toValue() const;
};

/// What `continue_conversation` and `open_url` are called.
namespace action_type {
inline constexpr const char* ContinueConversation = "continue_conversation";
inline constexpr const char* OpenUrl = "open_url";
}  // namespace action_type

struct RendererCallbacks {
    std::function<void(const ActionEvent&)> onAction;
    std::function<void(const Value& state)> onStateUpdate;
    /// Current errors; called with [] once they clear.
    std::function<void(const std::vector<OpenUIError>&)> onError;
    /// The raw (unevaluated) parse result, once per new result.
    std::function<void(const ParseResultPtr&)> onParseResult;
};

/// `resolveStateField`: a prop that may be a `$binding` or a form field.
struct StateField {
    std::string name;
    Value value;
    std::function<void(const Value&)> setValue;
    bool isReactive = false;
};

/// A component's default value, persisted once streaming finishes unless the user set one.
struct DefaultValueRequest {
    std::optional<std::string> formName;
    std::optional<std::string> componentType;
    std::string name;
    Value existingValue;
    Value defaultValue;
    bool shouldTriggerSaveCallback = false;
};

/// What the renderer draws.
struct RendererTree {
    ElementPtr root;
    bool isQueryLoading = false;
    std::vector<OpenUIError> queryErrors;
};

/// A boundary's render failure.
struct RenderFailure {
    std::string component;
    std::string message;
};

/// Unwraps `{ value, componentType }` form entries.
Value unwrapFieldValue(const Value& v);

/// Form validation for one form (lang-core runtime/field-validator.ts).
class FieldValidator {
public:
    std::function<void()> onChange;
    [[nodiscard]] std::optional<std::string> fieldError(const std::string& name) const;
    /// Every field's error (nullopt: none).
    [[nodiscard]] const std::map<std::string, std::optional<std::string>>& errors() const { return errors_; }
    bool validateField(const std::string& name, const Value& value, const std::vector<ParsedRule>& rules);
    void registerField(const std::string& name, std::vector<ParsedRule> rules, std::function<Value()> getValue);
    void unregisterField(const std::string& name);
    bool validateForm();
    void clearFieldError(const std::string& name);

private:
    struct Registration {
        std::vector<ParsedRule> rules;
        std::function<Value()> getValue;
    };
    std::map<std::string, std::optional<std::string>> errors_;
    std::vector<std::pair<std::string, Registration>> fields_;
};

struct RendererOptions {
    std::shared_ptr<const RuntimeLibrary> library;
    std::shared_ptr<Scheduler> scheduler;
    /// Restored state (`$` keys are bindings, other keys forms). Read on every render.
    std::function<Value()> initialState;
    /// The app's tool provider. Switching to or from null builds a new query manager.
    std::function<std::shared_ptr<ToolProvider>()> toolProvider;
    std::function<RendererCallbacks()> callbacks;
    /// Per render: past them, part of the tree comes back empty and a runtime error says why.
    EvaluationLimits limits;
};

class RendererRuntime {
public:
    explicit RendererRuntime(RendererOptions options);
    ~RendererRuntime();
    RendererRuntime(const RendererRuntime&) = delete;
    RendererRuntime& operator=(const RendererRuntime&) = delete;

    /// Parse and evaluate. Repeated calls with unchanged inputs and state reuse the last result.
    const RendererTree& render(const std::string* response, bool isStreaming);
    void mount();
    void commit();
    void unmount();
    using ListenerId = std::uint64_t;
    /// Store and query notifications: render again.
    ListenerId subscribe(std::function<void()> listener);
    void unsubscribe(ListenerId id);
    /// Refetch the failed queries.
    void retry();

    // ── The view: what components read and call ──

    /// Streaming, or a framed response not complete yet: components disable interactions.
    [[nodiscard]] bool isStreaming() const;
    [[nodiscard]] const RendererTree& tree() const;
    [[nodiscard]] ParseResultPtr parseResult() const;
    [[nodiscard]] Store& store();
    [[nodiscard]] QueryManager& queryManager();
    [[nodiscard]] const EvaluationContext& evaluationContext() const;
    [[nodiscard]] const RuntimeLibrary& library() const;

    /// Run a button's action: a plan, a legacy `{type, params}` config, or nothing (send the label).
    /// `done` runs when the plan finished or halted.
    void triggerAction(const std::string& userMessage, const std::optional<std::string>& formName, const Value& action,
                       std::function<void()> done = {});
    [[nodiscard]] Value getFieldValue(const std::optional<std::string>& formName, const std::string& name) const;
    void setFieldValue(const std::optional<std::string>& formName, const std::optional<std::string>& componentType,
                       const std::string& name, const Value& value, bool shouldTriggerSaveCallback = true);
    void applyDefault(const DefaultValueRequest& request);
    /// `useStateField`: resolve a prop that may be bound to a `$variable`.
    [[nodiscard]] StateField resolveStateField(const std::string& name, const Value& bindingValue,
                                               const std::optional<std::string>& formName) const;
    /// A delegate failed to render (or rendered again: null). Ignored while streaming.
    void setRenderError(const void* owner, const std::optional<RenderFailure>& failure);

    /// Statistics: evaluations performed (the benchmark's statement-to-tree cost).
    [[nodiscard]] std::uint64_t evaluations() const;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

/// The error reporter (runtime/renderer/errors.ts), exposed for tests.
class ErrorReporter {
public:
    struct Input {
        const std::string* response = nullptr;
        bool isStreaming = false;
        ParseResultPtr result;
        const RuntimeLibrary* library = nullptr;
        std::optional<OpenUIError> parseError;
        std::vector<OpenUIError> runtimeErrors;
        std::vector<OpenUIError> queryErrors;
        bool settled = true;
    };
    void report(const Input& input, const std::function<void(const std::vector<OpenUIError>&)>& onError);
    /// True when the reported list changes.
    bool setRenderError(const void* owner, const std::optional<RenderFailure>& failure, bool isStreaming);
    void clearRenderErrors();
    /// The text lang-core logs when there is no onError.
    static std::string formatErrorsMessage(const std::vector<OpenUIError>& errors);

private:
    std::string lastErrorKey_;
    std::vector<std::pair<const void*, OpenUIError>> renderErrors_;
    std::set<const void*> failedWhileStreaming_;
    std::set<const void*> afterStream_;
};

}  // namespace openui

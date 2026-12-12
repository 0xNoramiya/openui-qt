// SPDX-License-Identifier: MIT
// Runtime evaluation of materialized trees (lang-core runtime/evaluator.ts, evaluate-prop.ts,
// evaluate-tree.ts, parser/builtins.ts).
#pragma once

#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "openui/ast.hpp"
#include "openui/errors.hpp"
#include "openui/parser.hpp"
#include "openui/value.hpp"

namespace openui {

/// A library function: its schema entry (`{ description, params, returns }`) plus the
/// implementation, called with the arguments keyed by param name. Throw to report an error.
struct RuntimeFunction {
    Value schema;
    std::function<Value(const Object& args)> fn;
};
using FunctionMap = std::unordered_map<std::string, RuntimeFunction>;

/// Thrown for JavaScript TypeErrors the reference would throw; caught per prop.
struct EvalError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct EvaluationContext {
    std::function<Value(const std::string&)> getState;
    std::function<Value(const std::string&)> resolveRef;
    /// `$value` injection for two-way bindings.
    const Object* extraScope = nullptr;
    const FunctionMap* functions = nullptr;
    /// `schema.actions` (object) or undefined.
    Value actions;
    std::function<void(const std::string&)> reportError;
    /// Evaluated elements allowed per evaluateRoot (0: no limit). References that fan out make a
    /// tree exponentially larger than its text, and every occurrence of an element with dynamic
    /// props is evaluated; past the budget, elements come back empty and a `tree-too-large`
    /// runtime error is reported (docs/SPEC_NOTES.md D14; lang-core has no limit).
    std::size_t maxElements = 20000;
    /// Remaining budget, shared by the whole evaluation (set by evaluateRoot).
    std::shared_ptr<std::size_t> elementBudget;
};

/// Which props bind to state (`$binding<...>` in the signature).
struct SchemaContext {
    std::function<bool(const std::string& component, const std::string& prop)> isReactive;
};

Value evaluate(const AstPtr& node, const EvaluationContext& ctx, const SchemaContext* schema = nullptr);

/// Prop evaluation of a whole element tree. Runtime errors go to `errors`.
ElementPtr evaluateElementProps(const ElementPtr& el, const EvaluationContext& ctx, const SchemaContext& schema,
                                std::vector<OpenUIError>* errors);
/// `evaluateRoot`: the root element, or the element a runtime entry expression picks.
ElementPtr evaluateRoot(const ParseResult& result, const EvaluationContext& ctx, const SchemaContext& schema,
                        std::vector<OpenUIError>* errors);

/// Drops custom steps no real call made (`ownSteps`).
PlanPtr ownSteps(const PlanPtr& plan);

namespace builtins {
/// Names of the built-in functions in prompt order, with descriptions and signatures.
struct Info {
    const char* name;
    const char* description;
    const char* signature;
};
const std::vector<Info>& functions();
const std::vector<Info>& steps();
}  // namespace builtins

}  // namespace openui

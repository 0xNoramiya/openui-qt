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

/// Thrown when evaluation nests deeper than EvaluationContext::maxDepth (D19); caught per prop,
/// as lang-core's RangeError for an exhausted call stack is.
struct EvaluationTooDeep : EvalError {
    using EvalError::EvalError;
};

/// Thrown when an evaluation passes EvaluationContext::maxSteps or maxWeight (D17).
struct EvaluationTooLarge : EvalError {
    using EvalError::EvalError;
};

/// What one evaluation may still spend; shared by every context copied from its outermost one.
/// What one evaluation may do (docs/SPEC_NOTES.md D14, D17); 0 is no limit. lang-core has none.
/// Real programs stay far below: a 1 000-row table whose rows hold a few expressions each takes
/// 43 000 steps and 11 000 elements; the documentation's programs, under 50 steps.
struct EvaluationLimits {
    /// Evaluated elements; past it they come back empty (`tree-too-large`).
    std::size_t maxElements = 20'000;
    /// Expressions evaluated. One a program reaches through several references, or inside nested
    /// @Each loops, is evaluated once per path: exponential in the program's length. At about a
    /// microsecond a step, this bounds an evaluation to a few tenths of a second.
    std::size_t maxSteps = 500'000;
    /// The largest valueWeight an expression may produce: shared values can stand for
    /// exponentially large ones, and anything that prints, compares or displays a value expands it.
    std::size_t maxWeight = 2'000'000;
    /// Nested evaluations (an expression inside an expression or an element, an element inside
    /// an element). A state whose default contains an element that reads that state nests without
    /// end; past this, the innermost prop fails with a runtime error (D19). The deepest program
    /// the materializer builds is far shallower than this.
    std::size_t maxDepth = 256;
};

struct EvaluationBudget {
    std::size_t elements = 0;
    std::size_t steps = 0;
    /// Evaluations under way (see maxDepth).
    std::size_t depth = 0;
    bool elementsLimited = false;
    bool stepsLimited = false;
    bool elementsExhausted = false;
    /// maxSteps or maxWeight was passed: evaluation stopped with EvaluationTooLarge.
    bool tooLarge = false;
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
    std::size_t maxElements = EvaluationLimits{}.maxElements;
    /// Expressions evaluated per evaluation (0: no limit). An expression a program reaches through
    /// several references, or inside nested @Each loops, is evaluated once per path, which is
    /// exponential in the program's length (lang-core has no limit).
    std::size_t maxSteps = EvaluationLimits{}.maxSteps;
    /// The largest valueWeight an expression may produce (0: no limit): shared values can stand for
    /// exponentially large ones, and anything that prints, compares or displays a value expands it.
    /// Past maxSteps or maxWeight, evaluation throws EvaluationTooLarge; evaluateRoot reports it
    /// once as an `evaluation-too-large` runtime error (docs/SPEC_NOTES.md D17).
    std::size_t maxWeight = EvaluationLimits{}.maxWeight;
    /// Nested evaluations allowed (0: no limit); past it, EvaluationTooDeep fails the innermost
    /// prop, which reports a runtime error (docs/SPEC_NOTES.md D19).
    std::size_t maxDepth = EvaluationLimits{}.maxDepth;
    /// Remaining budget, shared by one whole evaluation: set by the outermost evaluate(),
    /// evaluateElementProps() or evaluateRoot() when absent.
    std::shared_ptr<EvaluationBudget> budget;
};

/// `ctx`, with a fresh budget when it has none.
EvaluationContext withBudget(const EvaluationContext& ctx);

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

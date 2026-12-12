// SPDX-License-Identifier: MIT
// The core value type. Mirrors the values @openuidev/lang-core passes around: JSON values plus
// `undefined`, element nodes, unevaluated AST, action plans and two-way binding markers.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace openui {

struct Ast;
class Object;
struct Element;
struct ActionPlan;
struct Binding;
class Value;
class Array;

using AstPtr = std::shared_ptr<const Ast>;

using ArrayPtr = std::shared_ptr<const Array>;
using ObjectPtr = std::shared_ptr<const Object>;
using ElementPtr = std::shared_ptr<const Element>;
using PlanPtr = std::shared_ptr<const ActionPlan>;
using BindingPtr = std::shared_ptr<const Binding>;

/// JavaScript's `undefined`. Distinct from `null`: JSON drops it from objects.
struct Undefined {
    bool operator==(const Undefined&) const { return true; }
};

/// A value. Arrays, objects and the other heap kinds are immutable once built and shared by
/// pointer, so copying a Value is cheap and pointer equality is JavaScript identity.
class Value {
public:
    using Storage = std::variant<Undefined, std::nullptr_t, bool, double, std::string, ArrayPtr, ObjectPtr, ElementPtr,
                                 AstPtr, PlanPtr, BindingPtr>;

    Value() : v_(Undefined{}) {}
    Value(Undefined u) : v_(u) {}
    Value(std::nullptr_t) : v_(nullptr) {}
    Value(bool b) : v_(b) {}
    Value(double d) : v_(d) {}
    Value(int i) : v_(static_cast<double>(i)) {}
    Value(std::int64_t i) : v_(static_cast<double>(i)) {}
    Value(std::size_t i) : v_(static_cast<double>(i)) {}
    Value(const char* s) : v_(std::string(s)) {}
    Value(std::string s) : v_(std::move(s)) {}
    Value(std::string_view s) : v_(std::string(s)) {}
    Value(Array a);
    Value(Object o);
    Value(ArrayPtr a) : v_(std::move(a)) {}
    Value(ObjectPtr o) : v_(std::move(o)) {}
    Value(ElementPtr e) : v_(std::move(e)) {}
    Value(AstPtr a) : v_(std::move(a)) {}
    Value(PlanPtr p) : v_(std::move(p)) {}
    Value(BindingPtr b) : v_(std::move(b)) {}

    [[nodiscard]] bool isUndefined() const { return std::holds_alternative<Undefined>(v_); }
    [[nodiscard]] bool isNull() const { return std::holds_alternative<std::nullptr_t>(v_); }
    /// `value == null` in JavaScript: null or undefined.
    [[nodiscard]] bool isNullish() const { return isUndefined() || isNull(); }
    [[nodiscard]] bool isBool() const { return std::holds_alternative<bool>(v_); }
    [[nodiscard]] bool isNumber() const { return std::holds_alternative<double>(v_); }
    [[nodiscard]] bool isString() const { return std::holds_alternative<std::string>(v_); }
    [[nodiscard]] bool isArray() const { return std::holds_alternative<ArrayPtr>(v_); }
    [[nodiscard]] bool isObject() const { return std::holds_alternative<ObjectPtr>(v_); }
    [[nodiscard]] bool isElement() const { return std::holds_alternative<ElementPtr>(v_); }
    [[nodiscard]] bool isAst() const { return std::holds_alternative<AstPtr>(v_); }
    [[nodiscard]] bool isPlan() const { return std::holds_alternative<PlanPtr>(v_); }
    [[nodiscard]] bool isBinding() const { return std::holds_alternative<BindingPtr>(v_); }
    /// `typeof v === "object" && v !== null` for the kinds JS code treats as objects.
    [[nodiscard]] bool isObjectLike() const {
        return isArray() || isObject() || isElement() || isAst() || isPlan() || isBinding();
    }

    [[nodiscard]] bool asBool() const { return std::get<bool>(v_); }
    [[nodiscard]] double asNumber() const { return std::get<double>(v_); }
    [[nodiscard]] const std::string& asString() const { return std::get<std::string>(v_); }
    [[nodiscard]] const Array& asArray() const { return *std::get<ArrayPtr>(v_); }
    [[nodiscard]] const ArrayPtr& arrayPtr() const { return std::get<ArrayPtr>(v_); }
    [[nodiscard]] const Object& asObject() const { return *std::get<ObjectPtr>(v_); }
    [[nodiscard]] const ObjectPtr& objectPtr() const { return std::get<ObjectPtr>(v_); }
    [[nodiscard]] const Element& asElement() const { return *std::get<ElementPtr>(v_); }
    [[nodiscard]] const ElementPtr& elementPtr() const { return std::get<ElementPtr>(v_); }
    [[nodiscard]] const AstPtr& asAst() const { return std::get<AstPtr>(v_); }
    [[nodiscard]] const ActionPlan& asPlan() const { return *std::get<PlanPtr>(v_); }
    [[nodiscard]] const PlanPtr& planPtr() const { return std::get<PlanPtr>(v_); }
    [[nodiscard]] const Binding& asBinding() const { return *std::get<BindingPtr>(v_); }
    [[nodiscard]] const BindingPtr& bindingPtr() const { return std::get<BindingPtr>(v_); }

    [[nodiscard]] const Storage& storage() const { return v_; }
    [[nodiscard]] std::size_t index() const { return v_.index(); }

    /// JavaScript `===` (SameValue for primitives except NaN, identity for heap kinds).
    [[nodiscard]] bool strictEquals(const Value& other) const;
    /// `Object.is`.
    [[nodiscard]] bool sameValue(const Value& other) const;
    /// Structural equality of the JSON form (what `isDeepStrictEqual` after a JSON round trip sees).
    [[nodiscard]] bool deepEquals(const Value& other) const;

private:
    Storage v_;
};

/// A JavaScript array: a vector of values that also carries its weight (see valueWeight) once
/// makeArray has wrapped it.
class Array : public std::vector<Value> {
public:
    using std::vector<Value>::vector;
    Array() = default;
    Array(std::vector<Value> v) : std::vector<Value>(std::move(v)) {}  // NOLINT(google-explicit-constructor)

private:
    friend Value makeArray(Array a);
    friend std::size_t valueWeight(const Value& v);
    std::size_t weight_ = 1;
};

/// An ordered string-keyed map with JavaScript property order: array-index keys ("0", "12", ...)
/// first in ascending numeric order, then other keys in insertion order. Setting an existing key
/// keeps its position.
class Object {
public:
    using Entry = std::pair<std::string, Value>;

    Object() = default;
    Object(std::initializer_list<Entry> init);

    void set(std::string key, Value value);
    bool erase(std::string_view key);
    [[nodiscard]] const Value* find(std::string_view key) const;
    [[nodiscard]] bool has(std::string_view key) const { return find(key) != nullptr; }
    /// The value, or undefined when absent.
    /// The value at `key`, or a shared undefined. The reference lives as long as this object is unchanged.
    [[nodiscard]] const Value& get(std::string_view key) const;
    [[nodiscard]] const std::vector<Entry>& entries() const { return entries_; }
    [[nodiscard]] std::size_t size() const { return entries_.size(); }
    [[nodiscard]] bool empty() const { return entries_.empty(); }
    [[nodiscard]] std::vector<std::string> keys() const;

private:
    friend Value makeObject(Object o);
    friend ElementPtr makeElement(Element e);
    friend std::size_t valueWeight(const Value& v);
    std::vector<Entry> entries_;
    std::size_t indexKeys_ = 0;  // entries_[0, indexKeys_) are array-index keys, sorted
    std::size_t weight_ = 1;     // set by makeObject / makeElement
};

/// True for canonical array-index strings: "0" or a non-zero-leading decimal below 2^32 - 1.
bool isArrayIndexKey(std::string_view key, std::uint32_t* out = nullptr);

/// A component instance: `{ type: "element", typeName, props, ... }` in lang-core.
struct Element {
    std::string typeName;
    Object props;
    std::optional<std::string> statementId;
    std::optional<std::string> componentId;
    bool partial = false;
    /// lang-core's `hasDynamicProps`; nullopt means "unknown, treat as dynamic".
    std::optional<bool> hasDynamicProps;
    /// Set by makeElement (see valueWeight).
    std::size_t weight = 1;
};

/// One step of an action plan (lang-core `ActionStep`).
struct ActionStep {
    enum class Type { Run, ContinueConversation, OpenUrl, Set, Reset, Custom };
    Type type = Type::ContinueConversation;
    // Run
    std::string statementId;
    std::string refType;  // "query" | "mutation"
    // ContinueConversation
    std::string message;
    Value context;  // undefined when absent
    // OpenUrl
    std::string url;
    // Set
    std::string target;
    AstPtr valueAst;
    // Reset
    std::vector<std::string> targets;
    // Custom
    std::string name;
    Object params;
    /// Made by a real call (`customSteps` WeakSet in lang-core); data cannot pose as an action.
    bool fromCall = false;
};

struct ActionPlan {
    std::vector<std::shared_ptr<const ActionStep>> steps;
};

/// lang-core's ReactiveAssign: `{ __reactive: "assign", target, expr }`.
struct Binding {
    std::string target;
    AstPtr expr;
};

// ── construction helpers ──
Value makeArray(Array a);
Value makeObject(Object o);
ElementPtr makeElement(Element e);

/// The size of a value with every shared part counted each time it appears: 1 per scalar, 1 per
/// 16 bytes of a string, and a container's own 1 plus its members'. Computed when a container is
/// made, so this is O(1). Values share parts freely, so a value a few nodes big can stand for an
/// exponentially larger tree; the core bounds this weight wherever a program can multiply it
/// (docs/SPEC_NOTES.md D17), and anything that expands a value can check it first.
std::size_t valueWeight(const Value& v);
/// Sum of two weights, saturating instead of wrapping.
inline std::size_t addWeight(std::size_t a, std::size_t b) {
    return b > SIZE_MAX - a ? SIZE_MAX : a + b;
}

}  // namespace openui

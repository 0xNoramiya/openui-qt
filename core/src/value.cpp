// SPDX-License-Identifier: MIT
#include "openui/value.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "openui/ast.hpp"
#include "openui/json.hpp"

namespace openui {

Value::Value(Array a) : v_(std::make_shared<const Array>(std::move(a))) {}
Value::Value(Object o) : v_(std::make_shared<const Object>(std::move(o))) {}

std::size_t valueWeight(const Value& v) {
    if (v.isString()) return 1 + v.asString().size() / 16;
    if (v.isArray()) return v.asArray().weight_;
    if (v.isObject()) return v.asObject().weight_;
    if (v.isElement()) return v.asElement().weight;
    return 1;
}

namespace {
std::size_t membersWeight(const Object& o) {
    std::size_t w = 1;
    for (const auto& [k, v] : o.entries()) w = addWeight(w, addWeight(1 + k.size() / 16, valueWeight(v)));
    return w;
}
}  // namespace

Value makeArray(Array a) {
    std::size_t w = 1;
    for (const auto& x : a) w = addWeight(w, valueWeight(x));
    a.weight_ = w;
    return Value(std::make_shared<const Array>(std::move(a)));
}
Value makeObject(Object o) {
    o.weight_ = membersWeight(o);
    return Value(std::make_shared<const Object>(std::move(o)));
}
ElementPtr makeElement(Element e) {
    e.props.weight_ = membersWeight(e.props);
    e.weight = addWeight(1, e.props.weight_);
    return std::make_shared<const Element>(std::move(e));
}

bool Value::strictEquals(const Value& other) const {
    if (v_.index() != other.v_.index()) return false;
    return std::visit(
        [&](const auto& x) -> bool {
            using T = std::decay_t<decltype(x)>;
            const auto& y = std::get<T>(other.v_);
            if constexpr (std::is_same_v<T, double>) {
                return x == y;  // NaN !== NaN, +0 === -0
            } else {
                return x == y;  // pointer identity for heap kinds
            }
        },
        v_);
}

bool Value::sameValue(const Value& other) const {
    if (isNumber() && other.isNumber()) {
        const double a = asNumber();
        const double b = other.asNumber();
        if (std::isnan(a) && std::isnan(b)) return true;
        if (a == 0 && b == 0) return std::signbit(a) == std::signbit(b);
        return a == b;
    }
    return strictEquals(other);
}

namespace {

bool deepEq(const Value& a, const Value& b);

bool objectsDeepEqual(const Object& x, const Object& y) {
    // Members whose value is undefined are absent in JSON.
    auto defined = [](const Object& o) {
        std::size_t n = 0;
        for (const auto& [k, v] : o.entries())
            if (!v.isUndefined()) ++n;
        return n;
    };
    if (defined(x) != defined(y)) return false;
    for (const auto& [k, v] : x.entries()) {
        if (v.isUndefined()) continue;
        const Value* w = y.find(k);
        if (!w || w->isUndefined() || !deepEq(v, *w)) return false;
    }
    return true;
}

bool deepEq(const Value& a, const Value& b) {
    // JSON maps undefined array members to null and non-finite numbers to null.
    auto norm = [](const Value& v) -> Value {
        if (v.isUndefined()) return nullptr;
        if (v.isNumber() && !std::isfinite(v.asNumber())) return nullptr;
        return v;
    };
    const Value x = norm(a);
    const Value y = norm(b);
    if (x.index() != y.index()) return false;
    if (x.isNull()) return true;
    if (x.isBool()) return x.asBool() == y.asBool();
    if (x.isNumber()) return x.asNumber() == y.asNumber();
    if (x.isString()) return x.asString() == y.asString();
    if (x.isArray()) {
        const Array& p = x.asArray();
        const Array& q = y.asArray();
        if (p.size() != q.size()) return false;
        for (std::size_t i = 0; i < p.size(); ++i)
            if (!deepEq(p[i], q[i])) return false;
        return true;
    }
    if (x.isObject()) return objectsDeepEqual(x.asObject(), y.asObject());
    if (x.isElement()) {
        // Every field the JSON form of an element carries.
        const Element& p = x.asElement();
        const Element& q = y.asElement();
        return p.typeName == q.typeName && p.statementId == q.statementId && p.componentId == q.componentId &&
               p.partial == q.partial && p.hasDynamicProps == q.hasDynamicProps && objectsDeepEqual(p.props, q.props);
    }
    // AST nodes, plans and bindings: equal when their JSON forms are (two parses build equal but
    // distinct nodes). Compared without printing: a materialized expression's text can be
    // exponentially longer than its nodes.
    if (x.strictEquals(y)) return true;
    return json::samePrintedForm(x, y);
}

}  // namespace

bool Value::deepEquals(const Value& other) const {
    return deepEq(*this, other);
}

// ── Object ──

bool isArrayIndexKey(std::string_view key, std::uint32_t* out) {
    if (key.empty() || key.size() > 10) return false;
    if (key.size() > 1 && key[0] == '0') return false;
    std::uint64_t n = 0;
    for (char c : key) {
        if (c < '0' || c > '9') return false;
        n = n * 10 + static_cast<std::uint64_t>(c - '0');
    }
    if (n >= 4294967295ULL) return false;
    if (out) *out = static_cast<std::uint32_t>(n);
    return true;
}

Object::Object(std::initializer_list<Entry> init) {
    for (const auto& [k, v] : init) set(k, v);
}

void Object::set(std::string key, Value value) {
    for (auto& e : entries_) {
        if (e.first == key) {
            e.second = std::move(value);
            return;
        }
    }
    std::uint32_t idx = 0;
    if (isArrayIndexKey(key, &idx)) {
        auto pos = std::upper_bound(entries_.begin(), entries_.begin() + static_cast<long>(indexKeys_), idx,
                                    [](std::uint32_t n, const Entry& e) {
                                        std::uint32_t m = 0;
                                        isArrayIndexKey(e.first, &m);
                                        return n < m;
                                    });
        entries_.insert(pos, Entry{std::move(key), std::move(value)});
        ++indexKeys_;
        return;
    }
    entries_.emplace_back(std::move(key), std::move(value));
}

bool Object::erase(std::string_view key) {
    for (auto it = entries_.begin(); it != entries_.end(); ++it) {
        if (it->first == key) {
            if (static_cast<std::size_t>(it - entries_.begin()) < indexKeys_) --indexKeys_;
            entries_.erase(it);
            return true;
        }
    }
    return false;
}

const Value* Object::find(std::string_view key) const {
    for (const auto& e : entries_)
        if (e.first == key) return &e.second;
    return nullptr;
}

const Value& Object::get(std::string_view key) const {
    static const Value undefined;
    const Value* v = find(key);
    return v ? *v : undefined;
}

std::vector<std::string> Object::keys() const {
    std::vector<std::string> out;
    out.reserve(entries_.size());
    for (const auto& e : entries_) out.push_back(e.first);
    return out;
}

// ── Ast ──

AstPtr Ast::null() {
    static const AstPtr n = [] {
        auto a = std::make_shared<Ast>();
        a->k = AstKind::Null;
        return AstPtr(a);
    }();
    return n;
}
AstPtr Ast::string(std::string v) {
    auto a = std::make_shared<Ast>();
    a->k = AstKind::Str;
    a->str = std::move(v);
    return a;
}
AstPtr Ast::number(double v) {
    auto a = std::make_shared<Ast>();
    a->k = AstKind::Num;
    a->num = v;
    return a;
}
AstPtr Ast::boolean_(bool v) {
    auto a = std::make_shared<Ast>();
    a->k = AstKind::Bool;
    a->boolean = v;
    return a;
}

namespace {
// A materialized expression shares nodes: a catalog call's mappedProps hold the very nodes in its
// args, and an inlined reference appears wherever it is used. lang-core's walkAST visits a node
// once per path, which is exponential in the nesting depth (SPEC_NOTES D16); this visits each node
// once. Every caller collects into a set or an any/all flag, and a node seen again has its whole
// subtree seen already, so the first-visit order, and with it every result, is unchanged.
//
// Only a node with more than one owner can be reached twice (each parent holds a pointer to it),
// so only those are recorded: a statement's own tree is walked without any bookkeeping.
template <class Node, class Fn>
void walkImpl(Node& node, const Fn& visit, std::unordered_set<const Ast*>& seen) {
    visit(node);
    auto child = [&](const AstPtr& p) {
        if (!p) return;
        if (p.use_count() > 1 && !seen.insert(p.get()).second) return;
        if constexpr (std::is_const_v<Node>) {
            walkImpl(*p, visit, seen);
        } else {
            walkImpl(const_cast<Ast&>(*p), visit, seen);
        }
    };
    switch (node.k) {
        case AstKind::Comp:
            for (const auto& a : node.args) child(a);
            for (const auto& [k, v] : node.mappedProps) child(v);
            break;
        case AstKind::Arr:
            for (const auto& a : node.args) child(a);
            break;
        case AstKind::Obj:
            for (const auto& [k, v] : node.entries) child(v);
            break;
        case AstKind::BinOp:
            child(node.a);
            child(node.b);
            break;
        case AstKind::UnaryOp:
        case AstKind::Member:
        case AstKind::Assign:
            child(node.a);
            break;
        case AstKind::Ternary:
            child(node.a);
            child(node.b);
            child(node.c);
            break;
        case AstKind::Index:
            child(node.a);
            child(node.b);
            break;
        default:
            break;
    }
}
}  // namespace

void walkAst(const Ast& node, const std::function<void(const Ast&)>& visit) {
    std::unordered_set<const Ast*> seen;
    walkImpl(node, visit, seen);
}
void walkAstMut(Ast& node, const std::function<void(Ast&)>& visit) {
    std::unordered_set<const Ast*> seen;
    walkImpl(node, visit, seen);
}

AstPtr toLiteralAst(const Value& value) {
    if (value.isNullish()) return Ast::null();
    if (value.isString()) return Ast::string(value.asString());
    if (value.isNumber()) return Ast::number(value.asNumber());
    if (value.isBool()) return Ast::boolean_(value.asBool());
    if (value.isArray()) {
        auto a = std::make_shared<Ast>();
        a->k = AstKind::Arr;
        for (const auto& e : value.asArray()) a->args.push_back(toLiteralAst(e));
        return a;
    }
    if (value.isObject()) {
        auto a = std::make_shared<Ast>();
        a->k = AstKind::Obj;
        for (const auto& [k, v] : value.asObject().entries()) a->entries.emplace_back(k, toLiteralAst(v));
        return a;
    }
    // Elements, plans and bindings are objects in JS: their own enumerable keys. Rare in a
    // loop variable; keep them as opaque null like lang-core keeps unknown kinds.
    return Ast::null();
}

std::optional<Value> literalValue(const Ast& node) {
    switch (node.k) {
        case AstKind::Str:
            return Value(node.str);
        case AstKind::Num:
            return Value(node.num);
        case AstKind::Bool:
            return Value(node.boolean);
        case AstKind::Null:
            return Value(nullptr);
        case AstKind::Arr: {
            Array out;
            for (const auto& e : node.args) {
                auto lit = literalValue(*e);
                if (!lit) return std::nullopt;
                out.push_back(std::move(*lit));
            }
            return makeArray(std::move(out));
        }
        case AstKind::Obj: {
            Object out;
            for (const auto& [k, e] : node.entries) {
                auto lit = literalValue(*e);
                if (!lit) return std::nullopt;
                if (k == "__proto__") continue;  // `v[k] = ...` sets the prototype, not a key
                out.set(k, std::move(*lit));
            }
            return makeObject(std::move(out));
        }
        default:
            return std::nullopt;
    }
}

bool isRuntimeExpr(const Ast& node) {
    switch (node.k) {
        case AstKind::StateRef:
        case AstKind::RuntimeRef:
        case AstKind::BinOp:
        case AstKind::UnaryOp:
        case AstKind::Ternary:
        case AstKind::Member:
        case AstKind::Index:
        case AstKind::Assign:
            return true;
        default:
            return false;
    }
}

}  // namespace openui

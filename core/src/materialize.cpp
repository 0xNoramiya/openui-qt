// SPDX-License-Identifier: MIT
#include "materialize.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>

#include "openui/js.hpp"
#include "openui/json.hpp"
#include "syntax.hpp"

namespace openui::detail {

// ── schema introspection (validation.ts) ──

const Value* field(const Value& schema, std::string_view key) {
    if (!schema.isObject()) return nullptr;
    return schema.asObject().find(key);
}

Value schemaDefault(const Value& property) {
    if (!property.isObject()) return Value();
    return property.asObject().get("default");
}

namespace {

std::optional<std::string> refName(const Value& s) {
    const Value* r = field(s, "$ref");
    if (!r || !r->isString()) return std::nullopt;
    const std::string& ref = r->asString();
    const auto slash = ref.rfind('/');
    return slash == std::string::npos ? ref : ref.substr(slash + 1);
}

bool isComposite(const Value& s) {
    return field(s, "$ref") || field(s, "anyOf") || field(s, "oneOf") || field(s, "allOf");
}

struct ScalarInfo {
    std::string expectedType;  // "" when none
    std::optional<Array> enumValues;
};

ScalarInfo scalarInfo(const Value& s) {
    ScalarInfo info;
    if (const Value* e = field(s, "enum"); e && e->isArray()) {
        info.enumValues = e->asArray();
        return info;
    }
    if (const Value* c = field(s, "const")) {
        info.enumValues = Array{*c};
        return info;
    }
    if (const Value* t = field(s, "type"); t && t->isString()) {
        const std::string& ty = t->asString();
        if (ty == "string")
            info.expectedType = "string";
        else if (ty == "number" || ty == "integer")
            info.expectedType = "number";
        else if (ty == "boolean")
            info.expectedType = "boolean";
    }
    return info;
}

std::string jsType(const Value& v) {
    return v.isArray() ? "array" : std::string(js::typeOf(v));
}

bool sameValueZero(const Value& a, const Value& b) {
    if (a.isNumber() && b.isNumber()) {
        const double x = a.asNumber(), y = b.asNumber();
        return x == y || (x != x && y != y);
    }
    return a.strictEquals(b);
}

std::string joinJson(const Array& vals, const char* sep) {
    std::string out;
    for (std::size_t i = 0; i < vals.size(); ++i) {
        if (i) out += sep;
        out += json::stringify(vals[i]);
    }
    return out;
}

std::optional<std::string> typeFromSchema(const Value& p) {
    if (!p.isObject()) return std::nullopt;
    if (auto r = refName(p)) return r;
    const ScalarInfo leaf = scalarInfo(p);
    if (leaf.enumValues) return joinJson(*leaf.enumValues, "|");
    if (!leaf.expectedType.empty()) return leaf.expectedType;
    if (const Value* t = field(p, "type"); t && t->isString()) return t->asString();
    return std::nullopt;
}

}  // namespace

std::string buildParamsSignature(const std::string& component, const std::vector<ParamDef>& params) {
    std::string out = component + "(";
    for (std::size_t i = 0; i < params.size(); ++i) {
        if (i) out += ", ";
        const ParamDef& p = params[i];
        const std::string marked = p.required ? p.name + "*" : p.name;
        const auto type = typeFromSchema(p.schema);
        out += type ? marked + ": " + *type : marked;
    }
    return out + ")";
}

std::string typeMismatchMessage(const std::string& path, const std::string& expected, const std::string& actual) {
    return "field \"" + path + "\" expects " + expected + " but got " + actual;
}

void pushIssue(MatCtx& ctx, const std::string& component, const std::string& path, const std::string& code,
               const std::string& message, bool warning) {
    if (!ctx.errors) return;
    ValidationError e;
    e.code = code;
    e.component = component;
    e.path = path;
    e.message = message;
    e.statementId = ctx.currentStatementId;
    e.warning = warning;
    ctx.log({{}, e, nullptr});
    ctx.errors->push_back(std::move(e));
}

VRes resolveInvalidValue(bool required, const Value& defaultValue) {
    if (!defaultValue.isUndefined()) return {false, defaultValue};
    if (required) return {true, Value()};
    return {false, Value()};
}

namespace {

bool validateElementPosition(const Element& el, const Value& s, const std::string& component, const std::string& path,
                             MatCtx& ctx) {
    if (isComposite(s)) return false;
    const Value* type = field(s, "type");
    const Value* en = field(s, "enum");
    if ((type && type->isString()) || (en && en->isArray()) || field(s, "const")) {
        const std::string expected = (type && type->isString()) ? type->asString() : "a literal value";
        pushIssue(ctx, component, path, "type-mismatch",
                  typeMismatchMessage(path, expected, "component \"" + el.typeName + "\""));
        return true;
    }
    return false;
}

std::vector<std::optional<std::string>> slotRefNames(const Value& s) {
    std::vector<std::optional<std::string>> out;
    const Value* list = field(s, "anyOf");
    if (!list) list = field(s, "oneOf");
    if (list) {
        if (list->isArray())
            for (const auto& o : list->asArray()) out.push_back(refName(o));
        return out;
    }
    out.push_back(refName(s));
    return out;
}

bool isOnlyComponentSlot(const Value& s, const MatCtx& ctx) {
    const auto names = slotRefNames(s);
    if (names.empty() || !ctx.cat) return false;
    return std::all_of(names.begin(), names.end(),
                       [&](const auto& n) { return n && ctx.cat->component(*n) != nullptr; });
}

bool containsRequired(const Value* required, const std::string& key) {
    if (!required || !required->isArray()) return false;
    for (const auto& r : required->asArray())
        if (r.isString() && r.asString() == key) return true;
    return false;
}

VRes validateObjectValue(const Value& value, const Value& s, const std::string& component, const std::string& path,
                         MatCtx& ctx) {
    if (!value.isObjectLike() || value.isArray()) {
        pushIssue(ctx, component, path, "type-mismatch", typeMismatchMessage(path, "object", jsType(value)));
        return {true, Value()};
    }
    if (!value.isObject()) return {false, value};  // plans, bindings: opaque objects
    const Object& obj = value.asObject();
    std::optional<Object> out;
    static const Value kNoProps = makeObject({});
    const Value* propsV = field(s, "properties");
    const Value& props = (propsV && propsV->isObject()) ? *propsV : kNoProps;
    const Value* required = field(s, "required");
    bool invalid = false;
    if (!ctx.partial && required && required->isArray()) {
        for (const auto& keyV : required->asArray()) {
            const std::string key = js::toString(keyV);
            const Value* present = obj.find(key);
            if (!present || present->isNullish()) {
                const Value fallback = schemaDefault(props.asObject().get(key));
                if (!fallback.isUndefined()) {
                    if (!out) out = obj;
                    out->set(key, fallback);
                    continue;
                }
                pushIssue(ctx, component, path + "/" + key, present ? "null-required" : "missing-required",
                          present ? "required field \"" + path + "/" + key + "\" cannot be null"
                                  : "missing required field \"" + path + "/" + key + "\"");
                invalid = true;
            }
        }
    }
    for (const auto& [key, sub] : props.asObject().entries()) {
        const Value* cur = obj.find(key);
        if (!cur) continue;
        VRes next = validateSchemaValue(*cur, sub, component, path + "/" + key, ctx);
        if (next.invalid) {
            next = resolveInvalidValue(containsRequired(required, key), schemaDefault(sub));
            if (next.invalid) {
                invalid = true;
                continue;
            }
        }
        if (next.value.strictEquals(*cur)) continue;
        if (!out) out = obj;
        if (next.value.isUndefined())
            out->erase(key);
        else
            out->set(key, next.value);
    }
    if (invalid) return {true, Value()};
    return {false, out ? makeObject(std::move(*out)) : value};
}

VRes validateArrayValue(const Value& value, const Value& s, const std::string& component, const std::string& path,
                        MatCtx& ctx) {
    if (!value.isArray()) {
        pushIssue(ctx, component, path, "type-mismatch", typeMismatchMessage(path, "array", jsType(value)));
        return {true, Value()};
    }
    const Value* items = field(s, "items");
    if (!items || !items->isObject()) return {false, value};
    const Array& arr = value.asArray();
    std::optional<Array> out;
    for (std::size_t i = 0; i < arr.size(); ++i) {
        VRes next = validateSchemaValue(arr[i], *items, component, path + "/" + std::to_string(i), ctx);
        const bool changed = next.invalid || !next.value.strictEquals(arr[i]);
        if (changed && !out) out = Array(arr.begin(), arr.begin() + static_cast<long>(i));
        if (out && !next.invalid) out->push_back(next.value);
    }
    return {false, out ? makeArray(std::move(*out)) : value};
}

bool validateLeafValue(const Value& value, const Value& s, const std::string& component, const std::string& path,
                       MatCtx& ctx) {
    const ScalarInfo leaf = scalarInfo(s);
    if (leaf.expectedType.empty() && !leaf.enumValues) return false;
    if (leaf.enumValues && ctx.partial) return false;
    const std::string actual(js::typeOf(value));
    if (leaf.enumValues) {
        if (actual != "string" && actual != "number" && actual != "boolean") return false;
        for (const auto& e : *leaf.enumValues)
            if (sameValueZero(e, value)) return false;
        pushIssue(
            ctx, component, path, "type-mismatch",
            typeMismatchMessage(path, "one of [" + joinJson(*leaf.enumValues, ", ") + "]", json::stringify(value)));
        return true;
    }
    if (leaf.expectedType != actual) {
        pushIssue(ctx, component, path, "type-mismatch", typeMismatchMessage(path, leaf.expectedType, jsType(value)));
        return true;
    }
    return false;
}

}  // namespace

VRes validateSchemaValue(const Value& value, const Value& schema, const std::string& component, const std::string& path,
                         MatCtx& ctx) {
    if (!schema.isObject()) return {false, value};
    if (value.isNullish()) return {false, value};
    if (value.isAst()) return {false, value};
    if (value.isElement()) {
        if (validateElementPosition(value.asElement(), schema, component, path, ctx)) return {true, Value()};
        return {false, value};
    }
    if (isComposite(schema)) {
        if (!isOnlyComponentSlot(schema, ctx)) return {false, value};
        std::string expected;
        const auto names = slotRefNames(schema);
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (i) expected += " | ";
            expected += names[i].value_or("undefined");
        }
        const std::string actual = value.isArray()        ? "array"
                                   : value.isObjectLike() ? "plain object"
                                                          : std::string(js::typeOf(value));
        pushIssue(ctx, component, path, "type-mismatch", typeMismatchMessage(path, expected, actual));
        return {true, Value()};
    }
    const Value* type = field(schema, "type");
    if (type && type->isString() && type->asString() == "object")
        return validateObjectValue(value, schema, component, path, ctx);
    if (type && type->isString() && type->asString() == "array")
        return validateArrayValue(value, schema, component, path, ctx);
    if (validateLeafValue(value, schema, component, path, ctx)) return {true, Value()};
    return {false, value};
}

// ── materialize.ts ──

AstEntries nameArgs(const std::vector<AstPtr>& args, const std::vector<ParamDef>& params) {
    AstEntries named;
    for (std::size_t i = 0; i < params.size() && i < args.size(); ++i) {
        const std::string& n = params[i].name;
        auto it = std::find_if(named.begin(), named.end(), [&](const auto& e) { return e.first == n; });
        if (it != named.end())
            it->second = args[i];
        else
            named.emplace_back(n, args[i]);
    }
    return named;
}

bool containsDynamicValue(const Value& v) {
    if (!v.isObjectLike()) return false;
    if (v.isAst()) return true;
    if (v.isArray()) {
        for (const auto& e : v.asArray())
            if (containsDynamicValue(e)) return true;
        return false;
    }
    if (v.isElement()) {
        const Element& el = v.asElement();
        if (el.hasDynamicProps) return *el.hasDynamicProps;
        for (const auto& [k, p] : el.props.entries())
            if (containsDynamicValue(p)) return true;
        return false;
    }
    if (v.isObject()) {
        const Object& o = v.asObject();
        if (const Value* steps = o.find("steps"); steps && steps->isArray()) return true;
        for (const auto& [k, p] : o.entries())
            if (containsDynamicValue(p)) return true;
        return false;
    }
    return true;  // plans and bindings are runtime values
}

ElementPtr withStatementId(const ElementPtr& el, const std::string& id) {
    if (el->statementId && *el->statementId == id) return el;
    Element copy = *el;
    copy.statementId = id;
    return makeElement(std::move(copy));
}

namespace {

std::string componentList(const MatCtx& ctx) {
    std::string out;
    if (!ctx.cat) return out;
    for (std::size_t i = 0; i < ctx.cat->componentOrder.size(); ++i) {
        if (i) out += ", ";
        out += ctx.cat->componentOrder[i];
    }
    return out;
}

void pushUnknownComponent(MatCtx& ctx, const std::string& name) {
    std::string msg = "Unknown component \"" + name + "\" — not found in catalog or builtins";
    if (ctx.cat && !ctx.cat->componentOrder.empty()) msg += ". Available components: " + componentList(ctx);
    pushIssue(ctx, name, "", "unknown-component", msg);
}

void pushUnknownFunction(MatCtx& ctx, const std::string& name) {
    pushIssue(ctx, name, "", "unknown-function",
              "Unknown function \"@" + name + "\": not a built-in or action step. The call evaluates to null");
}

bool isRuntimeCall(const std::string& name, const MatCtx& ctx) {
    return (ctx.cat ? ctx.cat->call(name) : builtinSchema()->call(name)) != nullptr || isReservedCall(name);
}

const CallDef* callDef(const std::string& name, const MatCtx& ctx) {
    return ctx.cat ? ctx.cat->call(name) : builtinSchema()->call(name);
}

template <class Fn>
auto withStatement(MatCtx& ctx, const std::string& id, Fn&& fn) {
    auto prev = ctx.currentStatementId;
    ctx.currentStatementId = id;
    struct Restore {
        MatCtx& c;
        std::optional<std::string> p;
        ~Restore() { c.currentStatementId = std::move(p); }
    } restore{ctx, std::move(prev)};
    return fn();
}

AstPtr makePh(const std::string& name) {
    auto a = std::make_shared<Ast>();
    a->k = AstKind::Ph;
    a->name = name;
    return a;
}

// A node's share of the budget, in valueWeight's units (a string literal counts its bytes).
std::size_t nodeWeight(const Ast& node) {
    return node.k == AstKind::Str ? 1 + node.str.size() / 16 : 1;
}

// Spends `n` units of the materialization budget; false once it is used up (D17).
bool spend(MatCtx& ctx, std::size_t n) {
    if (ctx.overBudget) return false;
    ctx.work = n > SIZE_MAX - ctx.work ? SIZE_MAX : ctx.work + n;
    if (ctx.maxWork == 0 || ctx.work <= ctx.maxWork) return true;
    ctx.overBudget = true;
    pushIssue(ctx, "", "", "program-too-large",
              "The program materializes to more than " + std::to_string(ctx.maxWork) +
                  " nodes (statements that reference each other repeatedly multiply it); the rest is dropped");
    return false;
}

// Reports again what a memoized statement reported (MatCtx::Memo), depth first and in order.
void replay(const MatCtx::Replay& r, MatCtx& ctx) {
    std::vector<std::pair<const MatCtx::Replay*, std::size_t>> stack{{&r, 0}};
    while (!stack.empty()) {
        auto& [cur, i] = stack.back();
        if (i == cur->pieces.size()) {
            stack.pop_back();
            continue;
        }
        const MatCtx::Replay::Piece& p = cur->pieces[i++];
        if (p.nested)
            stack.emplace_back(p.nested.get(), 0);
        else if (p.error) {
            if (ctx.errors) ctx.errors->push_back(*p.error);
        } else
            ctx.unres->push_back(p.unres);
    }
}

using Keys = MatCtx::Keys;

// The key of a statement in ctx.syms in `value:` or `expr:` mode.
std::size_t keyOf(MatCtx& ctx, const Sym& sym, bool valueMode) {
    if (ctx.keyWords == 0) {
        ctx.keyWords = (2 * ctx.syms->size() + 63) / 64;
        ctx.visitedKeys.assign(ctx.keyWords, 0);
        ctx.resolvedKeys.assign(ctx.keyWords, 0);
        ctx.memoSets.reserve(2 * ctx.syms->size() * ctx.keyWords);  // a set per statement and mode
    }
    return 2 * sym.index + (valueMode ? 1 : 0);
}
void setKey(std::uint64_t* k, std::size_t i) {
    k[i / 64] |= std::uint64_t{1} << (i % 64);
}
void clearKey(std::uint64_t* k, std::size_t i) {
    k[i / 64] &= ~(std::uint64_t{1} << (i % 64));
}
void addKeys(std::uint64_t* into, const std::uint64_t* k, std::size_t words) {
    for (std::size_t i = 0; i < words; ++i) into[i] |= k[i];
}
std::size_t countResolved(const MatCtx& ctx, const std::uint64_t* touched) {
    std::size_t n = 0;
    for (std::size_t i = 0; i < ctx.keyWords; ++i) n += std::popcount(touched[i] & ctx.resolvedKeys[i]);
    return n;
}
// Whether materializing the statement again now would come out as `m` did (MatCtx::Memo).
bool appliesNow(const MatCtx& ctx, const MatCtx::Memo& m) {
    const std::uint64_t* touched = ctx.memoSet(m.touched);
    const std::uint64_t* hits = ctx.memoSet(m.hits);
    for (std::size_t i = 0; i < ctx.keyWords; ++i)
        if ((touched[i] & ctx.visitedKeys[i]) != hits[i]) return false;
    return countResolved(ctx, touched) == m.resolvedSeen;
}

Value resolveRef(const std::string& name, MatCtx& ctx, bool valueMode) {
    if (ctx.overBudget) return valueMode ? Value(nullptr) : Value(Ast::null());
    auto it = ctx.syms->find(name);
    const bool cycle = it != ctx.syms->end() && ctx.visited.count(name);
    std::size_t key = 0;
    if (it != ctx.syms->end()) {
        key = keyOf(ctx, it->second, valueMode);
        if (!ctx.frames.empty()) setKey(ctx.innermostTouched(), key);
    }
    if (cycle || it == ctx.syms->end()) {
        ctx.unres->push_back(name);
        ctx.log({name, std::nullopt, nullptr});
        return valueMode ? Value(nullptr) : Value(makePh(name));
    }
    const AstPtr& target = it->second.expr;
    if (ctx.unreached) ctx.unreached->erase(name);
    if (target->k == AstKind::Comp && isReservedCall(target->name)) {
        auto r = std::make_shared<Ast>();
        r->k = AstKind::RuntimeRef;
        r->name = name;
        r->refType = target->name == "Mutation" ? "mutation" : "query";
        return Value(AstPtr(r));
    }
    MatCtx::MemoSlot& slot = ctx.memo[(valueMode ? "value:" : "expr:") + name];
    const MatCtx::Memo* hit = slot.resolved ? &*slot.resolved : nullptr;
    if (!hit && !ctx.referenceMemo)
        for (const auto& m : slot.conditional)
            if (appliesNow(ctx, m)) {
                hit = &m;
                break;
            }
    if (hit) {
        if (!spend(ctx, hit->work)) return valueMode ? Value(nullptr) : Value(Ast::null());
        if (hit->replay) {
            replay(*hit->replay, ctx);
            ctx.log({{}, std::nullopt, hit->replay});
        }
        if (!ctx.frames.empty()) addKeys(ctx.innermostTouched(), ctx.memoSet(hit->touched), ctx.keyWords);
        return hit->value;
    }
    ctx.visited.insert(name);
    setKey(ctx.visitedKeys.data(), key & ~std::size_t{1});
    setKey(ctx.visitedKeys.data(), key | 1);
    struct Unvisit {
        MatCtx& c;
        const std::string& n;
        std::size_t k;
        ~Unvisit() {
            c.visited.erase(n);
            clearKey(c.visitedKeys.data(), k & ~std::size_t{1});
            clearKey(c.visitedKeys.data(), k | 1);
        }
    } unvisit{ctx, name, key};
    return withStatement(ctx, name, [&] {
        const std::size_t before = ctx.unres->size();
        const std::size_t workBefore = ctx.work;
        ctx.frames.emplace_back();
        ctx.touchedSets.resize(ctx.frames.size() * ctx.keyWords, 0);  // zeroed: it was cut back at the last pop
        struct Unwind {                                               // when materializing throws
            MatCtx& c;
            bool done = false;
            ~Unwind() {
                if (done) return;
                c.frames.pop_back();
                c.touchedSets.resize(c.frames.size() * c.keyWords);
            }
        } unwind{ctx};
        Value value = valueMode ? materializeValue(target, ctx) : Value(materializeExpr(target, ctx));
        if (valueMode && value.isElement()) value = Value(withStatementId(value.elementPtr(), name));
        const std::uint64_t* touched = ctx.innermostTouched();
        MatCtx::Memo m{value, ctx.work - workBefore, nullptr, ctx.memoSets.size(), 0, 0};
        ctx.memoSets.insert(ctx.memoSets.end(), touched, touched + ctx.keyWords);
        MatCtx::Frame frame = std::move(ctx.frames.back());
        ctx.frames.pop_back();
        ctx.touchedSets.resize(ctx.frames.size() * ctx.keyWords);
        unwind.done = true;
        if (!ctx.frames.empty()) addKeys(ctx.innermostTouched(), ctx.memoSet(m.touched), ctx.keyWords);
        if (ctx.unres->size() == before) {
            // Resolved: kept for every later use, as in lang-core, where a hit reports nothing.
            setKey(ctx.resolvedKeys.data(), key);
            slot.resolved = std::move(m);  // unordered_map references survive rehashing
            return value;
        }
        // Materialized again at each use in lang-core, so what it reported recurs, in an
        // enclosing statement's repeat too.
        auto done = std::make_shared<const MatCtx::Replay>(std::move(frame.log));
        ctx.log({{}, std::nullopt, done});
        if (ctx.referenceMemo || ctx.conditionalCount >= MatCtx::kMaxConditional ||
            slot.conditional.size() >= MatCtx::kMaxConditionalPerStatement)
            return value;
        m.replay = std::move(done);
        m.hits = ctx.memoSets.size();
        for (std::size_t i = 0; i < ctx.keyWords; ++i)
            ctx.memoSets.push_back(ctx.memoSets[m.touched + i] & ctx.visitedKeys[i]);
        clearKey(ctx.memoSets.data() + m.hits,
                 key & ~std::size_t{1});  // itself: being materialized wherever it is used
        clearKey(ctx.memoSets.data() + m.hits, key | 1);
        m.resolvedSeen = countResolved(ctx, ctx.memoSet(m.touched));
        slot.conditional.push_back(std::move(m));
        ++ctx.conditionalCount;
        return value;
    });
}

std::optional<AstEntries> mapCallArgs(const std::string& name, const std::vector<AstPtr>& args, const CallDef& def,
                                      MatCtx& ctx) {
    const auto& params = def.params;
    if (args.size() > params.size()) {
        pushIssue(ctx, name, "", "excess-args",
                  name + " takes " + std::to_string(params.size()) + " arg(s), got " + std::to_string(args.size()) +
                      " (" + std::to_string(args.size() - params.size()) + " excess dropped)");
    }
    AstEntries mapped = nameArgs(args, params);
    auto find = [&](const std::string& n) {
        return std::find_if(mapped.begin(), mapped.end(), [&](const auto& e) { return e.first == n; });
    };
    bool invalid = false;
    const std::size_t errorsBefore = ctx.errors ? ctx.errors->size() : 0;
    for (const auto& p : params) {
        auto it = find(p.name);
        const bool hasArg = it != mapped.end();
        std::optional<Value> lit = hasArg ? literalValue(*it->second) : std::optional<Value>(Value());
        if (!lit) continue;
        if (lit->isNullish()) {
            if (!p.required || !p.defaultValue.isUndefined()) continue;
            const std::string path = "/" + p.name;
            const std::string sig = buildParamsSignature(name, params);
            pushIssue(ctx, name, path, hasArg ? "null-required" : "missing-required",
                      hasArg ? "required field \"" + path + "\" cannot be null — signature: " + sig
                             : "missing required field \"" + path + "\" — signature: " + sig);
            invalid = true;
            continue;
        }
        VRes next = validateSchemaValue(*lit, p.schema, name, "/" + p.name, ctx);
        if (next.invalid) next = resolveInvalidValue(p.required, p.defaultValue);
        if (next.invalid) {
            invalid = true;
        } else if (next.value.isUndefined()) {
            mapped.erase(it);
        } else if (!next.value.strictEquals(*lit)) {
            it->second = toLiteralAst(next.value);
        }
    }
    if (def.kind == CallDef::Kind::Action && ctx.errors && ctx.errors->size() > errorsBefore) invalid = true;
    if (invalid) return std::nullopt;
    return mapped;
}

template <class ArgFn>
AstPtr materializeCall(const Ast& node, MatCtx& ctx, ArgFn&& argFn) {
    std::vector<AstPtr> args;
    args.reserve(node.args.size());
    for (const auto& a : node.args) args.push_back(argFn(a));
    const CallDef* def = callDef(node.name, ctx);
    auto copy = std::make_shared<Ast>(node);
    copy->args = std::move(args);
    if (!def || def->lazy) return copy;
    std::optional<AstEntries> mapped = def->builtin ? std::optional<AstEntries>(nameArgs(copy->args, def->params))
                                                    : mapCallArgs(node.name, copy->args, *def, ctx);
    if (mapped) {
        copy->hasMapped = true;
        copy->mappedProps = std::move(*mapped);
        return copy;
    }
    if (def->kind == CallDef::Kind::Action) {
        auto arr = std::make_shared<Ast>();
        arr->k = AstKind::Arr;
        auto act = std::make_shared<Ast>();
        act->k = AstKind::Comp;
        act->name = "Action";
        act->args.push_back(arr);
        return act;
    }
    return Ast::null();
}

AstPtr materializeExprInternal(const AstPtr& node, MatCtx& ctx, const std::unordered_set<std::string>& scoped);

AstPtr materializeLazyBuiltin(const Ast& node, MatCtx& ctx, const std::unordered_set<std::string>& scoped) {
    const CallDef* def = callDef(node.name, ctx);
    if (!def || def->kind != CallDef::Kind::Function || !def->lazy || node.args.size() < 3) return nullptr;
    const Ast& varArg = *node.args[1];
    std::string varName;
    if (varArg.k == AstKind::Ref)
        varName = varArg.name;
    else if (varArg.k == AstKind::Str)
        varName = varArg.str;
    if (varName.empty()) return nullptr;
    auto next = scoped;
    next.insert(varName);
    auto copy = std::make_shared<Ast>(node);
    for (std::size_t i = 0; i < copy->args.size(); ++i)
        if (i != 1) copy->args[i] = materializeExprInternal(node.args[i], ctx, next);
    return copy;
}

AstPtr materializeExprInternal(const AstPtr& nodePtr, MatCtx& ctx, const std::unordered_set<std::string>& scoped) {
    if (!spend(ctx, nodeWeight(*nodePtr))) return Ast::null();
    const Ast& node = *nodePtr;
    auto rec = [&](const AstPtr& p) { return p ? materializeExprInternal(p, ctx, scoped) : p; };
    switch (node.k) {
        case AstKind::Ref:
            if (scoped.count(node.name)) return nodePtr;
            return resolveRef(node.name, ctx, false).asAst();
        case AstKind::Ph:
            return nodePtr;
        case AstKind::Comp: {
            if (node.fn && !isRuntimeCall(node.name, ctx)) {
                pushUnknownFunction(ctx, node.name);
                return Ast::null();
            }
            if (auto lazy = materializeLazyBuiltin(node, ctx, scoped)) return lazy;
            if (isRuntimeCall(node.name, ctx)) return materializeCall(node, ctx, rec);
            auto copy = std::make_shared<Ast>(node);
            for (auto& a : copy->args) a = rec(a);
            if (const auto* params = ctx.cat ? ctx.cat->component(node.name) : nullptr) {
                copy->hasMapped = true;
                copy->mappedProps.clear();
                for (std::size_t i = 0; i < params->size() && i < copy->args.size(); ++i) {
                    const std::string& n = (*params)[i].name;
                    auto it = std::find_if(copy->mappedProps.begin(), copy->mappedProps.end(),
                                           [&](const auto& e) { return e.first == n; });
                    if (it != copy->mappedProps.end())
                        it->second = copy->args[i];
                    else
                        copy->mappedProps.emplace_back(n, copy->args[i]);
                }
                return copy;
            }
            pushUnknownComponent(ctx, node.name);
            return copy;
        }
        case AstKind::Arr: {
            auto copy = std::make_shared<Ast>(node);
            for (auto& a : copy->args) a = rec(a);
            return copy;
        }
        case AstKind::Obj: {
            auto copy = std::make_shared<Ast>(node);
            for (auto& [k, v] : copy->entries) v = rec(v);
            return copy;
        }
        case AstKind::BinOp:
        case AstKind::Index: {
            auto copy = std::make_shared<Ast>(node);
            copy->a = rec(node.a);
            copy->b = rec(node.b);
            return copy;
        }
        case AstKind::UnaryOp:
        case AstKind::Member:
        case AstKind::Assign: {
            auto copy = std::make_shared<Ast>(node);
            copy->a = rec(node.a);
            return copy;
        }
        case AstKind::Ternary: {
            auto copy = std::make_shared<Ast>(node);
            copy->a = rec(node.a);
            copy->b = rec(node.b);
            copy->c = rec(node.c);
            return copy;
        }
        default:
            return nodePtr;
    }
}

}  // namespace

AstPtr materializeExpr(const AstPtr& node, MatCtx& ctx) {
    return materializeExprInternal(node, ctx, {});
}

Value materializeValue(const AstPtr& nodePtr, MatCtx& ctx) {
    if (!spend(ctx, nodeWeight(*nodePtr))) return nullptr;
    const Ast& node = *nodePtr;
    switch (node.k) {
        case AstKind::Ref:
            return resolveRef(node.name, ctx, true);
        case AstKind::Str:
            return node.str;
        case AstKind::Num:
            return node.num;
        case AstKind::Bool:
            return node.boolean;
        case AstKind::Null:
        case AstKind::Ph:
            return nullptr;
        case AstKind::Arr: {
            Array items;
            for (const auto& e : node.args) {
                if (e->k == AstKind::Ph) continue;
                Value v = materializeValue(e, ctx);
                if (v.isNull() && (e->k == AstKind::Comp || e->k == AstKind::Ref)) continue;
                items.push_back(std::move(v));
            }
            return makeArray(std::move(items));
        }
        case AstKind::Obj: {
            Object o;
            for (const auto& [k, v] : node.entries) {
                Value m = materializeValue(v, ctx);
                if (k == "__proto__") continue;
                o.set(k, std::move(m));
            }
            return makeObject(std::move(o));
        }
        case AstKind::Comp: {
            const std::string& name = node.name;
            if (node.fn && !isRuntimeCall(name, ctx)) {
                pushUnknownFunction(ctx, name);
                return nullptr;
            }
            if (isReservedCall(name)) {
                pushIssue(ctx, name, "", "inline-reserved",
                          name + "() must be declared as a top-level statement, not used inline as a value");
                return nullptr;
            }
            if (isRuntimeCall(name, ctx)) {
                if (auto lazy = materializeLazyBuiltin(node, ctx, {})) return Value(lazy);
                return Value(materializeCall(node, ctx, [&](const AstPtr& a) { return materializeExpr(a, ctx); }));
            }
            const auto* params = ctx.cat ? ctx.cat->component(name) : nullptr;
            if (!params) {
                pushUnknownComponent(ctx, name);
                return nullptr;
            }
            Object props;
            bool dropComponent = false;
            for (std::size_t i = 0; i < params->size() && i < node.args.size(); ++i) {
                const ParamDef& param = (*params)[i];
                Value value = materializeValue(node.args[i], ctx);
                props.set(param.name, value);
                if (param.schema.isUndefined()) continue;
                VRes next = validateSchemaValue(value, param.schema, name, "/" + param.name, ctx);
                if (next.invalid) {
                    next = resolveInvalidValue(param.required, param.defaultValue);
                    if (next.invalid)
                        dropComponent = true;
                    else if (next.value.isUndefined())
                        props.erase(param.name);
                }
                if (!next.invalid && !next.value.isUndefined()) props.set(param.name, next.value);
            }
            if (node.args.size() > params->size()) {
                pushIssue(ctx, name, "", "excess-args",
                          name + " takes " + std::to_string(params->size()) + " arg(s), got " +
                              std::to_string(node.args.size()) + " (" +
                              std::to_string(node.args.size() - params->size()) + " excess dropped)");
            }
            std::vector<const ParamDef*> stillInvalid;
            for (const auto& p : *params) {
                if (!p.required) continue;
                const Value* cur = props.find(p.name);
                if (cur && !cur->isNull()) continue;
                if (!p.defaultValue.isUndefined()) {
                    props.set(p.name, p.defaultValue);
                    continue;
                }
                stillInvalid.push_back(&p);
            }
            if (!stillInvalid.empty()) {
                const std::string sig = buildParamsSignature(name, *params);
                for (const auto* p : stillInvalid) {
                    const std::string path = "/" + p->name;
                    const bool present = props.has(p->name);
                    pushIssue(ctx, name, path, present ? "null-required" : "missing-required",
                              present ? "required field \"" + path + "\" cannot be null — signature: " + sig
                                      : "missing required field \"" + path + "\" — signature: " + sig);
                }
                return nullptr;
            }
            if (dropComponent) return nullptr;
            bool dynamic = false;
            for (const auto& [k, v] : props.entries())
                if (containsDynamicValue(v)) {
                    dynamic = true;
                    break;
                }
            Element el;
            el.typeName = name;
            el.props = std::move(props);
            el.partial = ctx.partial;
            el.hasDynamicProps = dynamic;
            if (!node.componentId.empty()) el.componentId = node.componentId;
            return Value(makeElement(std::move(el)));
        }
        default:
            if (isRuntimeExpr(node)) return Value(materializeExpr(nodePtr, ctx));
            return Value(nodePtr);
    }
}

}  // namespace openui::detail

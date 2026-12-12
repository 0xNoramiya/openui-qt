// SPDX-License-Identifier: MIT
#include "openui/evaluator.hpp"

#include <algorithm>
#include <cmath>

#include "materialize.hpp"
#include "openui/js.hpp"
#include "openui/json.hpp"
#include "syntax.hpp"

namespace openui {

namespace {

using detail::MatCtx;

const char* const kBuiltinFns[] = {"Count", "First",  "Last",  "Sum", "Avg",   "Min",  "Max",
                                   "Sort",  "Filter", "Round", "Abs", "Floor", "Ceil", "Each"};
const char* const kSteps[] = {"Run", "ToAssistant", "OpenUrl", "Set", "Reset", "Action"};

bool isBuiltinFn(const std::string& n) {
    return std::any_of(std::begin(kBuiltinFns), std::end(kBuiltinFns), [&](const char* x) { return n == x; });
}
bool isStepName(const std::string& n) {
    return std::any_of(std::begin(kSteps), std::end(kSteps), [&](const char* x) { return n == x; });
}
/// Names that resolve on `BUILTINS[...]` through Object.prototype (and then throw).
bool isProtoName(const std::string& n) {
    return detail::isReservedCall(n) && n != "Query" && n != "Mutation";
}

/// `obj[key]` for the kinds an expression can hold.
Value getProp(const Value& obj, const std::string& key) {
    if (obj.isObject()) return obj.asObject().get(key);
    if (obj.isArray()) {
        const Array& a = obj.asArray();
        if (key == "length") return static_cast<double>(a.size());
        std::uint32_t idx = 0;
        if (isArrayIndexKey(key, &idx) && idx < a.size()) return a[idx];
        return Value();
    }
    if (obj.isString()) {
        const std::string& s = obj.asString();
        if (key == "length") return static_cast<double>(js::utf16Length(s));
        std::uint32_t idx = 0;
        if (isArrayIndexKey(key, &idx)) {
            std::string ch = js::utf16At(s, idx);
            if (!ch.empty()) return ch;
        }
        return Value();
    }
    if (obj.isElement()) {
        const Element& e = obj.asElement();
        if (key == "type") return "element";
        if (key == "typeName") return e.typeName;
        if (key == "props") return makeObject(e.props);
        if (key == "partial") return e.partial;
        if (key == "statementId" && e.statementId) return *e.statementId;
        if (key == "componentId" && e.componentId) return *e.componentId;
        if (key == "hasDynamicProps" && e.hasDynamicProps) return *e.hasDynamicProps;
        return Value();
    }
    return Value();
}

/// Field path lookup used by @Sort/@Filter (`resolveField`).
Value resolveField(const Value& obj, const std::string& path) {
    if (path.empty() || obj.isNullish()) return Value();
    if (path.find('.') == std::string::npos) return getProp(obj, path);
    Value cur = obj;
    std::size_t start = 0;
    while (true) {
        const auto dot = path.find('.', start);
        const std::string part = path.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        if (cur.isNullish()) return Value();
        cur = getProp(cur, part);
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    return cur;
}

Value elementwise(const Value& v, const std::function<double(double)>& fn) {
    if (v.isArray()) {
        Array out;
        for (const auto& item : v.asArray()) out.push_back(elementwise(item, fn));
        return makeArray(std::move(out));
    }
    return fn(js::toNumber(v));
}

double sumOf(const Array& a) {
    double s = 0;
    for (const auto& x : a) s += js::toNumber(x);
    return s;
}

/// JavaScript Math.round: half rounds up (towards +Infinity).
double jsRound(double x) {
    if (!std::isfinite(x) || x == 0) return x;
    const double f = std::floor(x);
    const double r = (x - f >= 0.5) ? f + 1 : f;
    if (r == 0 && x < 0) return -0.0;
    return r;
}

bool isNumericLike(const Value& v) {
    return v.isNumber() || (v.isString() && !v.asString().empty() && !std::isnan(js::stringToNumber(v.asString())));
}

Value callBuiltin(const std::string& name, const Object& args) {
    Value array = args.get(name == "Sum" || name == "Avg" || name == "Min" || name == "Max" ? "numbers" : "array");
    if (name == "Count") return array.isArray() ? Value(static_cast<double>(array.asArray().size())) : Value(0.0);
    if (name == "First") {
        if (!array.isArray()) return nullptr;
        const Array& a = array.asArray();
        return a.empty() || a.front().isNullish() ? Value(nullptr) : a.front();
    }
    if (name == "Last") {
        if (!array.isArray()) return nullptr;
        const Array& a = array.asArray();
        return a.empty() || a.back().isNullish() ? Value(nullptr) : a.back();
    }
    if (name == "Sum") return array.isArray() ? sumOf(array.asArray()) : 0.0;
    if (name == "Avg")
        return array.isArray() && !array.asArray().empty()
                   ? sumOf(array.asArray()) / static_cast<double>(array.asArray().size())
                   : 0.0;
    if (name == "Min" || name == "Max") {
        if (!array.isArray() || array.asArray().empty()) return 0.0;
        const Array& a = array.asArray();
        double acc = js::toNumber(a[0]);
        for (const auto& b : a) {
            const double n = js::toNumber(b);
            if (std::isnan(acc) || std::isnan(n))
                acc = NAN;
            else
                acc = name == "Min" ? std::min(acc, n) : std::max(acc, n);
        }
        return acc;
    }
    if (name == "Sort") {
        if (!array.isArray()) return array;
        const Value fieldV = args.get("field");
        const std::string f = fieldV.isNullish() ? "" : js::toString(fieldV);
        const Value dirV = args.get("direction");
        const bool desc = (dirV.isNullish() ? std::string("asc") : js::toString(dirV)) == "desc";
        Array out = array.asArray();
        std::stable_sort(out.begin(), out.end(), [&](const Value& a, const Value& b) {
            const Value av = f.empty() ? a : resolveField(a, f);
            const Value bv = f.empty() ? b : resolveField(b, f);
            double cmp = 0;
            if (isNumericLike(av) && isNumericLike(bv)) {
                cmp = js::toNumber(av) - js::toNumber(bv);
            } else {
                cmp = js::localeCompare(av.isNullish() ? "" : js::toString(av), bv.isNullish() ? "" : js::toString(bv));
            }
            if (desc) cmp = -cmp;
            return cmp < 0;  // NaN differences compare as equal (V8 treats NaN as 0)
        });
        return makeArray(std::move(out));
    }
    if (name == "Filter") {
        if (!array.isArray()) return makeArray({});
        const Value fieldV = args.get("field");
        const std::string f = fieldV.isNullish() ? "" : js::toString(fieldV);
        const Value opV = args.get("operator");
        const std::string o = opV.isNullish() ? "==" : js::toString(opV);
        const Value value = args.get("value");
        Array out;
        for (const auto& item : array.asArray()) {
            const Value v = f.empty() ? item : resolveField(item, f);
            bool keep = false;
            if (o == "==")
                keep = js::looseEquals(v, value);
            else if (o == "!=")
                keep = !js::looseEquals(v, value);
            else if (o == ">")
                keep = js::toNumber(v) > js::toNumber(value);
            else if (o == "<")
                keep = js::toNumber(v) < js::toNumber(value);
            else if (o == ">=")
                keep = js::toNumber(v) >= js::toNumber(value);
            else if (o == "<=")
                keep = js::toNumber(v) <= js::toNumber(value);
            else if (o == "contains") {
                const std::string hay = v.isNullish() ? "" : js::toString(v);
                const std::string needle = value.isNullish() ? "" : js::toString(value);
                keep = hay.find(needle) != std::string::npos;
            }
            if (keep) out.push_back(item);
        }
        return makeArray(std::move(out));
    }
    if (name == "Round") {
        const Value dec = args.get("decimals");
        const double d = dec.isNullish() ? 0 : js::toNumber(dec);
        const double factor = std::pow(10.0, d);
        return elementwise(args.get("number"), [&](double n) { return jsRound(n * factor) / factor; });
    }
    if (name == "Abs") return elementwise(args.get("number"), [](double n) { return std::fabs(n); });
    if (name == "Floor") return elementwise(args.get("number"), [](double n) { return std::floor(n); });
    if (name == "Ceil") return elementwise(args.get("number"), [](double n) { return std::ceil(n); });
    return nullptr;
}

const std::vector<ParamDef>& builtinParams(const std::string& name) {
    static const std::vector<ParamDef> none;
    const CallDef* def = builtinSchema()->call(name);
    return def ? def->params : none;
}

Object evaluateArgs(const Ast& node, const EvaluationContext& ctx, const std::vector<ParamDef>& params) {
    const AstEntries named = node.hasMapped ? node.mappedProps : detail::nameArgs(node.args, params);
    Object args;
    for (const auto& [k, v] : named) args.set(k, evaluate(v, ctx));
    return args;
}

Object callArgs(const Ast& node, const EvaluationContext& ctx, const Value& params) {
    std::vector<ParamDef> names;
    if (const Value* props = detail::field(params, "properties"); props && props->isObject())
        for (const auto& [k, v] : props->asObject().entries()) names.push_back(ParamDef{k, false, {}, {}});
    Object args = evaluateArgs(node, ctx, names);
    const Value* required = detail::field(params, "required");
    auto isRequired = [&](const std::string& key) {
        if (!required || !required->isArray()) return false;
        for (const auto& r : required->asArray())
            if (r.isString() && r.asString() == key) return true;
        return false;
    };
    for (const auto& key : args.keys())
        if (args.get(key).isNull() && !isRequired(key)) args.erase(key);
    return args;
}

/// `checkValue`: validates and reports `@name: message`. nullopt is INVALID.
std::optional<Value> checkValue(const Value& value, const Value& schema, const std::string& name,
                                const std::string& path, const EvaluationContext& ctx, bool strict) {
    std::vector<ValidationError> errors;
    MatCtx mctx;
    mctx.errors = &errors;
    mctx.partial = false;
    const detail::VRes checked = detail::validateSchemaValue(value, schema, name, path, mctx);
    for (const auto& e : errors)
        if (ctx.reportError) ctx.reportError("@" + name + ": " + e.message);
    if (strict && !errors.empty()) return std::nullopt;
    if (checked.invalid) return std::nullopt;
    return checked.value;
}

bool missesRequired(const Object& args, const Value& params) {
    const Value* required = detail::field(params, "required");
    if (!required || !required->isArray()) return false;
    const Value* props = detail::field(params, "properties");
    for (const auto& keyV : required->asArray()) {
        const std::string key = js::toString(keyV);
        if (!args.get(key).isNullish()) continue;
        const Value prop = props && props->isObject() ? props->asObject().get(key) : Value();
        if (detail::schemaDefault(prop).isUndefined()) return true;
    }
    return false;
}

Value callFunction(const std::string& name, const RuntimeFunction& def, const Ast& node, const EvaluationContext& ctx) {
    const Value params = def.schema.isObject() ? def.schema.asObject().get("params") : Value();
    const Object raw = callArgs(node, ctx, params);
    if (missesRequired(raw, params)) return nullptr;
    auto args = checkValue(makeObject(raw), params, name, "", ctx, false);
    if (!args) return nullptr;
    Value result;
    try {
        result = def.fn(args->isObject() ? args->asObject() : Object{});
    } catch (const std::exception& e) {
        if (ctx.reportError) ctx.reportError("@" + name + " threw: " + e.what());
        return nullptr;
    }
    const Value returns = def.schema.isObject() ? def.schema.asObject().get("returns") : Value();
    if (returns.isUndefined()) return result;
    auto checked = checkValue(result, returns, name, "/returns", ctx, false);
    if (!checked) return nullptr;
    return checked->isNullish() ? Value(nullptr) : *checked;
}

std::shared_ptr<ActionStep> stepFromData(const Object& o) {
    const Value type = o.get("type");
    if (!type.isString()) return nullptr;
    auto s = std::make_shared<ActionStep>();
    const std::string& t = type.asString();
    if (t == "continue_conversation") {
        s->type = ActionStep::Type::ContinueConversation;
        s->message = js::toString(o.get("message"));
        s->context = o.get("context");
    } else if (t == "open_url") {
        s->type = ActionStep::Type::OpenUrl;
        s->url = js::toString(o.get("url"));
    } else if (t == "run") {
        s->type = ActionStep::Type::Run;
        s->statementId = js::toString(o.get("statementId"));
        s->refType = js::toString(o.get("refType"));
    } else if (t == "reset") {
        s->type = ActionStep::Type::Reset;
        const Value targets = o.get("targets");
        if (targets.isArray())
            for (const auto& x : targets.asArray()) s->targets.push_back(js::toString(x));
    } else if (t == "custom_action") {
        s->type = ActionStep::Type::Custom;
        s->name = js::toString(o.get("name"));
        s->fromCall = false;
    } else {
        return nullptr;
    }
    return s;
}

PlanPtr flattenPlans(const Array& values) {
    auto plan = std::make_shared<ActionPlan>();
    for (const auto& v : values) {
        if (v.isPlan()) {
            for (const auto& s : v.asPlan().steps) plan->steps.push_back(s);
        } else if (v.isObject() && v.asObject().has("type")) {
            if (auto s = stepFromData(v.asObject())) plan->steps.push_back(s);
        }
    }
    return ownSteps(plan);
}

PlanPtr singlePlan(std::shared_ptr<ActionStep> step) {
    auto plan = std::make_shared<ActionPlan>();
    if (step) plan->steps.push_back(std::move(step));
    return plan;
}

std::shared_ptr<ActionStep> lazyStep(const std::string& name, const std::vector<AstPtr>& args) {
    auto s = std::make_shared<ActionStep>();
    if (name == "Run") {
        if (args.empty() || args[0]->k != AstKind::RuntimeRef) return nullptr;
        s->type = ActionStep::Type::Run;
        s->statementId = args[0]->name;
        s->refType = args[0]->refType;
        return s;
    }
    if (name == "Set") {
        if (args.size() < 2 || args[0]->k != AstKind::StateRef) return nullptr;
        s->type = ActionStep::Type::Set;
        s->target = args[0]->name;
        s->valueAst = args[1];
        return s;
    }
    if (name == "Reset") {
        s->type = ActionStep::Type::Reset;
        for (const auto& a : args)
            if (a->k == AstKind::StateRef) s->targets.push_back(a->name);
        if (s->targets.empty()) return nullptr;
        return s;
    }
    return nullptr;
}

Value evaluateActionCall(const Ast& node, const EvaluationContext& ctx) {
    if (node.name == "Action") {
        const Value list = node.args.empty() ? makeArray({}) : evaluate(node.args[0], ctx);
        static const Array empty;
        return Value(flattenPlans(list.isArray() ? list.asArray() : empty));
    }
    if (node.name == "ToAssistant") {
        const Object a = evaluateArgs(node, ctx, builtinParams(node.name));
        auto s = std::make_shared<ActionStep>();
        s->type = ActionStep::Type::ContinueConversation;
        const Value msg = a.get("message");
        s->message = msg.isNullish() ? "" : js::toString(msg);
        const Value c = a.get("context");
        s->context = c.isNullish() ? Value() : c;
        return Value(singlePlan(s));
    }
    if (node.name == "OpenUrl") {
        const Object a = evaluateArgs(node, ctx, builtinParams(node.name));
        auto s = std::make_shared<ActionStep>();
        s->type = ActionStep::Type::OpenUrl;
        const Value url = a.get("url");
        s->url = url.isNullish() ? "" : js::toString(url);
        return Value(singlePlan(s));
    }
    return Value(singlePlan(lazyStep(node.name, node.args)));
}

AstPtr substituteRef(const AstPtr& nodePtr, const std::string& var, const Value& value);

AstPtr substituteRef(const AstPtr& nodePtr, const std::string& var, const Value& value) {
    if (!nodePtr) return nodePtr;
    const Ast& node = *nodePtr;
    auto sub = [&](const AstPtr& p) { return substituteRef(p, var, value); };
    switch (node.k) {
        case AstKind::Ref:
            return node.name == var ? toLiteralAst(value) : nodePtr;
        case AstKind::Member: {
            AstPtr obj = sub(node.a);
            if (obj && obj->k == AstKind::Obj) {
                for (const auto& [k, v] : obj->entries)
                    if (k == node.str) return v;
            }
            auto copy = std::make_shared<Ast>(node);
            copy->a = obj;
            return copy;
        }
        case AstKind::Index:
        case AstKind::BinOp: {
            auto copy = std::make_shared<Ast>(node);
            copy->a = sub(node.a);
            copy->b = sub(node.b);
            return copy;
        }
        case AstKind::UnaryOp:
        case AstKind::Assign: {
            auto copy = std::make_shared<Ast>(node);
            copy->a = sub(node.a);
            return copy;
        }
        case AstKind::Ternary: {
            auto copy = std::make_shared<Ast>(node);
            copy->a = sub(node.a);
            copy->b = sub(node.b);
            copy->c = sub(node.c);
            return copy;
        }
        case AstKind::Arr: {
            auto copy = std::make_shared<Ast>(node);
            for (auto& a : copy->args) a = sub(a);
            return copy;
        }
        case AstKind::Obj: {
            auto copy = std::make_shared<Ast>(node);
            for (auto& [k, v] : copy->entries) v = sub(v);
            return copy;
        }
        case AstKind::Comp: {
            auto copy = std::make_shared<Ast>(node);
            for (auto& a : copy->args) a = sub(a);
            for (auto& [k, v] : copy->mappedProps) v = sub(v);
            return copy;
        }
        default:
            return nodePtr;
    }
}

ElementPtr evaluateElementInline(const ElementPtr& el, const EvaluationContext& ctx, const SchemaContext& schema);

Value evaluatePropCore(const Value& value, const EvaluationContext& ctx, const SchemaContext& schema, bool reactive,
                       const std::function<ElementPtr(const ElementPtr&)>& recurseElement,
                       const std::function<Value(const Value&, bool)>& recurse);

Value bindingFor(const std::string& target) {
    auto expr = std::make_shared<Ast>();
    expr->k = AstKind::StateRef;
    expr->name = "$value";
    return Value(std::make_shared<const Binding>(Binding{target, expr}));
}

Value evaluatePropValueImpl(const Value& value, const EvaluationContext& ctx, const SchemaContext& schema,
                            bool reactive, const std::function<ElementPtr(const ElementPtr&)>& recurseElement,
                            const std::function<Value(const Value&, bool)>& recurse) {
    if (value.isNullish() || !value.isObjectLike()) return value;
    if (value.isBinding()) {
        if (reactive) return value;
        const Value s = ctx.getState(value.asBinding().target);
        return s.isNullish() ? Value(nullptr) : s;
    }
    if (value.isAst()) {
        const Ast& ast = *value.asAst();
        if (ast.k == AstKind::StateRef && reactive) return bindingFor(ast.name);
        Value result = evaluate(value.asAst(), ctx, &schema);
        if (result.isElement()) return Value(recurseElement(result.elementPtr()));
        if (result.isArray()) {
            Array out;
            for (const auto& item : result.asArray())
                out.push_back(item.isElement() ? Value(recurseElement(item.elementPtr())) : item);
            return makeArray(std::move(out));
        }
        if (result.isBinding() && !reactive) {
            const Value s = ctx.getState(result.asBinding().target);
            return s.isNullish() ? Value(nullptr) : s;
        }
        return result;
    }
    if (value.isArray()) {
        Array out;
        for (const auto& v : value.asArray()) out.push_back(recurse(v, reactive));
        return makeArray(std::move(out));
    }
    if (value.isElement()) return Value(recurseElement(value.elementPtr()));
    if (value.isPlan()) return value;
    if (value.isObject()) {
        const Object& obj = value.asObject();
        bool needsEval = false;
        for (const auto& [k, v] : obj.entries())
            if (v.isObjectLike()) {
                needsEval = true;
                break;
            }
        if (!needsEval) return value;
        Object out;
        for (const auto& [k, v] : obj.entries()) out.set(k, recurse(v, reactive));
        return makeObject(std::move(out));
    }
    return value;
}

Value evaluatePropCore(const Value& value, const EvaluationContext& ctx, const SchemaContext& schema, bool reactive,
                       const std::function<ElementPtr(const ElementPtr&)>& recurseElement,
                       const std::function<Value(const Value&, bool)>& recurse) {
    Value result = evaluatePropValueImpl(value, ctx, schema, reactive, recurseElement, recurse);
    if (result.isPlan()) return Value(ownSteps(result.planPtr()));
    // lang-core's isActionPlan is any object with a `steps` array: a plain object read from data
    // loses its custom steps too (none of them was made by a real call).
    if (result.isObject()) {
        const Value& steps = result.asObject().get("steps");
        if (steps.isArray()) {
            auto custom = [](const Value& s) {
                return s.isObject() && s.asObject().get("type").strictEquals(Value("custom_action"));
            };
            const Array& list = steps.asArray();
            if (std::any_of(list.begin(), list.end(), custom)) {
                Array own;
                for (const auto& s : list)
                    if (!custom(s)) own.push_back(s);
                Object copy = result.asObject();
                copy.set("steps", makeArray(std::move(own)));  // `{ ...plan, steps }` keeps the key's position
                return makeObject(std::move(copy));
            }
        }
    }
    return result;
}

bool reactiveProp(const SchemaContext& schema, const std::string& component, const std::string& prop) {
    return schema.isReactive && schema.isReactive(component, prop);
}

Value evaluatePropInline(const Value& value, const EvaluationContext& ctx, const SchemaContext& schema, bool reactive) {
    return evaluatePropCore(
        value, ctx, schema, reactive, [&](const ElementPtr& el) { return evaluateElementInline(el, ctx, schema); },
        [&](const Value& v, bool r) { return evaluatePropInline(v, ctx, schema, r); });
}

/// Spends one unit of the element budget; false when it is used up (the element is not expanded).
bool spendElement(const EvaluationContext& ctx) {
    if (!ctx.budget || !ctx.budget->elementsLimited) return true;
    if (ctx.budget->elements == 0) {
        ctx.budget->elementsExhausted = true;
        return false;
    }
    --ctx.budget->elements;
    return true;
}

ElementPtr emptied(const ElementPtr& el) {
    Element copy = *el;
    copy.props = Object{};
    copy.partial = true;
    return makeElement(std::move(copy));
}

ElementPtr evaluateElementInline(const ElementPtr& el, const EvaluationContext& ctx, const SchemaContext& schema) {
    if (el->hasDynamicProps && !*el->hasDynamicProps) return el;
    if (!spendElement(ctx)) return emptied(el);
    Element copy = *el;
    Object props;
    for (const auto& [k, v] : el->props.entries())
        props.set(k, evaluatePropInline(v, ctx, schema, reactiveProp(schema, el->typeName, k)));
    copy.props = std::move(props);
    return makeElement(std::move(copy));
}

Value evaluateLazyBuiltin(const std::string& name, const std::vector<AstPtr>& args, const EvaluationContext& ctx,
                          const SchemaContext* schema) {
    if (name != "Each") return nullptr;
    if (args.size() < 3) return makeArray({});
    const Value arr = evaluate(args[0], ctx);
    if (!arr.isArray()) return makeArray({});
    std::string var;
    if (args[1]->k == AstKind::Ref)
        var = args[1]->name;
    else if (args[1]->k == AstKind::Str)
        var = args[1]->str;
    if (var.empty()) return makeArray({});
    const AstPtr& tpl = args[2];
    // Shared, not copied: a context is copied for every item and every element below it, and a
    // copied resolver would copy the whole chain of enclosing @Each resolvers with it (O(depth)
    // per copy; found by fuzzing with 14 nested @Each).
    const auto parent = std::make_shared<const std::function<Value(const std::string&)>>(ctx.resolveRef);
    Array out;
    for (const auto& item : arr.asArray()) {
        const AstPtr substituted = substituteRef(tpl, var, item);
        EvaluationContext child = ctx;
        child.resolveRef = [&item, &var, parent](const std::string& ref) -> Value {
            if (ref == var) return item;
            return (*parent)(ref);
        };
        Value result = evaluate(substituted, child, schema);
        if (schema && result.isElement()) result = Value(evaluateElementInline(result.elementPtr(), child, *schema));
        out.push_back(std::move(result));
    }
    return makeArray(std::move(out));
}

}  // namespace

PlanPtr ownSteps(const PlanPtr& plan) {
    const bool allOwn = std::all_of(plan->steps.begin(), plan->steps.end(),
                                    [](const auto& s) { return s->type != ActionStep::Type::Custom || s->fromCall; });
    if (allOwn) return plan;
    auto out = std::make_shared<ActionPlan>();
    for (const auto& s : plan->steps)
        if (s->type != ActionStep::Type::Custom || s->fromCall) out->steps.push_back(s);
    return out;
}

namespace {
Value evaluateNode(const AstPtr& nodePtr, const EvaluationContext& ctx, const SchemaContext* schema);

[[noreturn]] void stopTooLarge(const EvaluationContext& ctx, const std::string& message) {
    ctx.budget->tooLarge = true;
    throw EvaluationTooLarge(message);
}

/// One nested evaluation, for as long as it runs (EvaluationLimits::maxDepth, D19).
class DepthGuard {
public:
    explicit DepthGuard(const EvaluationContext& ctx) : budget_(*ctx.budget) {
        if (ctx.maxDepth && budget_.depth >= ctx.maxDepth)
            throw EvaluationTooDeep("evaluation nests deeper than " + std::to_string(ctx.maxDepth) +
                                    " levels (does a value contain itself, such as a state whose default "
                                    "reads that state?)");
        ++budget_.depth;
    }
    ~DepthGuard() { --budget_.depth; }
    DepthGuard(const DepthGuard&) = delete;
    DepthGuard& operator=(const DepthGuard&) = delete;

private:
    EvaluationBudget& budget_;
};
}  // namespace

EvaluationContext withBudget(const EvaluationContext& ctx) {
    EvaluationContext c = ctx;
    if (!c.budget) {
        auto b = std::make_shared<EvaluationBudget>();
        b->elements = c.maxElements;
        b->elementsLimited = c.maxElements != 0;
        b->steps = c.maxSteps;
        b->stepsLimited = c.maxSteps != 0;
        c.budget = std::move(b);
    }
    return c;
}

Value evaluate(const AstPtr& nodePtr, const EvaluationContext& ctx, const SchemaContext* schema) {
    if (!ctx.budget) return evaluate(nodePtr, withBudget(ctx), schema);
    EvaluationBudget& budget = *ctx.budget;
    if (budget.tooLarge) throw EvaluationTooLarge("evaluation stopped: it is too large");
    if (budget.stepsLimited) {
        if (budget.steps == 0)
            stopTooLarge(ctx, "evaluation takes more than " + std::to_string(ctx.maxSteps) +
                                  " steps (statements that reference each other repeatedly, or nested @Each, "
                                  "multiply it)");
        --budget.steps;
    }
    const DepthGuard depth(ctx);
    Value value = evaluateNode(nodePtr, ctx, schema);
    if (ctx.maxWeight && valueWeight(value) > ctx.maxWeight)
        stopTooLarge(ctx, "a value is larger than " + std::to_string(ctx.maxWeight) +
                              " (statements that reference each other repeatedly multiply it)");
    return value;
}

namespace {
Value evaluateNode(const AstPtr& nodePtr, const EvaluationContext& ctx, const SchemaContext* schema) {
    if (!nodePtr) return Value();
    const Ast& node = *nodePtr;
    switch (node.k) {
        case AstKind::Str:
            return node.str;
        case AstKind::Num:
            return node.num;
        case AstKind::Bool:
            return node.boolean;
        case AstKind::Null:
        case AstKind::Ph:
            return nullptr;
        case AstKind::StateRef: {
            if (ctx.extraScope) {
                const Value v = ctx.extraScope->get(node.name);
                if (!v.isNullish()) return v;
            }
            return ctx.getState ? ctx.getState(node.name) : Value();
        }
        case AstKind::Ref:
        case AstKind::RuntimeRef:
            return ctx.resolveRef ? ctx.resolveRef(node.name) : Value();
        case AstKind::Arr: {
            Array out;
            for (const auto& e : node.args) out.push_back(evaluate(e, ctx));
            return makeArray(std::move(out));
        }
        case AstKind::Obj: {
            Object out;  // Object.fromEntries: `__proto__` is an own key here
            for (const auto& [k, v] : node.entries) out.set(k, evaluate(v, ctx));
            return makeObject(std::move(out));
        }
        case AstKind::Comp: {
            if (isBuiltinFn(node.name)) {
                if (node.name == "Each") return evaluateLazyBuiltin(node.name, node.args, ctx, schema);
                return callBuiltin(node.name, evaluateArgs(node, ctx, builtinParams(node.name)));
            }
            if (isProtoName(node.name)) throw EvalError("builtin.fn is not a function");
            if (isStepName(node.name)) return evaluateActionCall(node, ctx);
            if (ctx.functions) {
                if (auto it = ctx.functions->find(node.name); it != ctx.functions->end())
                    return callFunction(node.name, it->second, node, ctx);
            }
            if (ctx.actions.isObject()) {
                if (const Value* def = ctx.actions.asObject().find(node.name)) {
                    const Value params = def->isObject() ? def->asObject().get("params") : Value();
                    const Object args = callArgs(node, ctx, params);
                    if (missesRequired(args, params)) return Value(singlePlan(nullptr));
                    auto checked = checkValue(makeObject(args), params, node.name, "", ctx, true);
                    if (!checked) return Value(singlePlan(nullptr));
                    auto step = std::make_shared<ActionStep>();
                    step->type = ActionStep::Type::Custom;
                    step->name = node.name;
                    step->params = checked->isObject() ? checked->asObject() : Object{};
                    step->fromCall = true;
                    return Value(singlePlan(step));
                }
            }
            if (node.hasMapped) {
                Element el;
                el.typeName = node.name;
                el.partial = false;
                el.hasDynamicProps = true;
                if (!node.componentId.empty()) el.componentId = node.componentId;
                for (const auto& [key, val] : node.mappedProps) {
                    const bool reactive = schema && reactiveProp(*schema, node.name, key);
                    if (val->k == AstKind::StateRef && reactive) {
                        el.props.set(key, bindingFor(val->name));
                    } else if (val->k == AstKind::StateRef) {
                        el.props.set(key, schema ? (ctx.getState ? ctx.getState(val->name) : Value()) : Value(val));
                    } else {
                        el.props.set(key, evaluate(val, ctx, schema));
                    }
                }
                if (schema) {
                    Object props;
                    for (const auto& [key, val] : el.props.entries()) {
                        if (val.isElement()) {
                            props.set(key, Value(evaluateElementInline(val.elementPtr(), ctx, *schema)));
                        } else if (val.isArray()) {
                            Array items;
                            for (const auto& item : val.asArray())
                                items.push_back(item.isElement()
                                                    ? Value(evaluateElementInline(item.elementPtr(), ctx, *schema))
                                                    : item);
                            props.set(key, makeArray(std::move(items)));
                        } else {
                            props.set(key, val);
                        }
                    }
                    el.props = std::move(props);
                }
                return Value(makeElement(std::move(el)));
            }
            return nullptr;
        }
        case AstKind::BinOp: {
            if (node.op == "&&") {
                Value left = evaluate(node.a, ctx);
                return js::truthy(left) ? evaluate(node.b, ctx) : left;
            }
            if (node.op == "||") {
                Value left = evaluate(node.a, ctx);
                return js::truthy(left) ? left : evaluate(node.b, ctx);
            }
            const Value left = evaluate(node.a, ctx);
            const Value right = evaluate(node.b, ctx);
            const std::string& op = node.op;
            if (op == "+") {
                if (left.isString() || right.isString()) {
                    std::string l = left.isNullish() ? std::string() : js::toString(left);
                    const std::string r = right.isNullish() ? std::string() : js::toString(right);
                    // Checked before the copy: doubling a string a few dozen times is terabytes.
                    if (ctx.maxWeight && (l.size() + r.size()) / 16 >= ctx.maxWeight)
                        stopTooLarge(ctx, "a string is longer than " + std::to_string(ctx.maxWeight * 16) + " bytes");
                    js::concat(l, r);
                    return l;
                }
                return js::toNumber(left) + js::toNumber(right);
            }
            if (op == "-") return js::toNumber(left) - js::toNumber(right);
            if (op == "*") return js::toNumber(left) * js::toNumber(right);
            if (op == "/") return js::toNumber(right) == 0 ? 0.0 : js::toNumber(left) / js::toNumber(right);
            if (op == "%") return js::toNumber(right) == 0 ? 0.0 : std::fmod(js::toNumber(left), js::toNumber(right));
            if (op == "==") return js::looseEquals(left, right);
            if (op == "!=") return !js::looseEquals(left, right);
            if (op == ">") return js::toNumber(left) > js::toNumber(right);
            if (op == "<") return js::toNumber(left) < js::toNumber(right);
            if (op == ">=") return js::toNumber(left) >= js::toNumber(right);
            if (op == "<=") return js::toNumber(left) <= js::toNumber(right);
            return nullptr;
        }
        case AstKind::UnaryOp:
            if (node.op == "!") return !js::truthy(evaluate(node.a, ctx));
            if (node.op == "-") return -js::toNumber(evaluate(node.a, ctx));
            return nullptr;
        case AstKind::Ternary:
            return js::truthy(evaluate(node.a, ctx)) ? evaluate(node.b, ctx) : evaluate(node.c, ctx);
        case AstKind::Member: {
            const Value obj = evaluate(node.a, ctx);
            if (obj.isNullish()) return nullptr;
            if (obj.isArray()) {
                if (node.str == "length") return static_cast<double>(obj.asArray().size());
                Array out;
                for (const auto& item : obj.asArray()) {
                    const Value v = item.isNullish() ? Value() : getProp(item, node.str);
                    out.push_back(v.isNullish() ? Value(nullptr) : v);
                }
                return makeArray(std::move(out));
            }
            return getProp(obj, node.str);
        }
        case AstKind::Index: {
            const Value obj = evaluate(node.a, ctx);
            const Value idx = evaluate(node.b, ctx);
            if (obj.isNullish() || idx.isNullish()) return nullptr;
            if (obj.isArray()) {
                const double n = js::toNumber(idx);
                const Array& a = obj.asArray();
                if (n >= 0 && n == std::floor(n) && n < static_cast<double>(a.size()))
                    return a[static_cast<std::size_t>(n)];
                return Value();
            }
            return getProp(obj, js::toString(idx));
        }
        case AstKind::Assign:
            return Value(std::make_shared<const Binding>(Binding{node.name, node.a}));
    }
    return nullptr;
}

}  // namespace

ElementPtr evaluateElementProps(const ElementPtr& el, const EvaluationContext& ctxIn, const SchemaContext& schema,
                                std::vector<OpenUIError>* errors) {
    if (!ctxIn.budget) return evaluateElementProps(el, withBudget(ctxIn), schema, errors);
    const EvaluationContext& ctx = ctxIn;
    if (el->hasDynamicProps && !*el->hasDynamicProps) return el;
    if (!spendElement(ctx)) return emptied(el);
    const DepthGuard depth(ctx);
    std::string key;
    auto report = [&](const std::string& msg) {
        if (!errors) return;
        OpenUIError e;
        e.source = "runtime";
        e.code = "runtime-error";
        e.component = el->typeName;
        e.statementId = el->statementId;
        e.message = "Evaluating prop \"" + key + "\" on " + el->typeName + " failed: " + msg;
        e.hint = "Check the expression used for prop \"" + key + "\"";
        errors->push_back(std::move(e));
    };
    EvaluationContext propCtx = ctx;
    if (ctx.functions || ctx.actions.isObject()) propCtx.reportError = report;
    Element copy = *el;
    Object props;
    for (const auto& [k, value] : el->props.entries()) {
        key = k;
        const bool reactive = reactiveProp(schema, el->typeName, k);
        try {
            props.set(k,
                      evaluatePropCore(
                          value, propCtx, schema, reactive,
                          [&](const ElementPtr& child) { return evaluateElementProps(child, ctx, schema, errors); },
                          [&](const Value& v, bool r) {
                              // evaluate-tree recursion: nested values use the tree callbacks too
                              std::function<Value(const Value&, bool)> self;
                              self = [&](const Value& vv, bool rr) {
                                  return evaluatePropCore(
                                      vv, propCtx, schema, rr,
                                      [&](const ElementPtr& c) { return evaluateElementProps(c, ctx, schema, errors); },
                                      self);
                              };
                              return self(v, r);
                          }));
        } catch (const EvaluationTooLarge&) {
            // Reported once, by evaluateRoot. The raw value may itself be the oversized expression.
            props.set(k, nullptr);
        } catch (const std::exception& e) {
            props.set(k, value);
            report(e.what());
        }
    }
    copy.props = std::move(props);
    return makeElement(std::move(copy));
}

namespace {
ElementPtr evaluateRootImpl(const ParseResult& result, const EvaluationContext& ctx, const SchemaContext& schema,
                            std::vector<OpenUIError>* errors);
}  // namespace

ElementPtr evaluateRoot(const ParseResult& result, const EvaluationContext& ctxIn, const SchemaContext& schema,
                        std::vector<OpenUIError>* errors) {
    const EvaluationContext ctx = withBudget(ctxIn);
    ElementPtr root;
    try {
        root = evaluateRootImpl(result, ctx, schema, errors);
    } catch (const EvaluationTooLarge&) {
        root = nullptr;  // outside any prop (a root expression): nothing to show
    }
    if (ctx.budget->tooLarge && errors) {
        OpenUIError e;
        e.source = "runtime";
        e.code = "evaluation-too-large";
        e.message = "Evaluation stopped: it exceeds " + std::to_string(ctx.maxSteps) + " steps or a value exceeds " +
                    std::to_string(ctx.maxWeight) + " in size; the affected props are not evaluated";
        e.hint = "Statements that reference each other repeatedly multiply the work; reference each part once";
        errors->push_back(std::move(e));
    }
    if (ctx.budget->elementsExhausted && errors) {
        OpenUIError e;
        e.source = "runtime";
        e.code = "tree-too-large";
        e.message =
            "The evaluated tree exceeds " + std::to_string(ctx.maxElements) + " elements; the rest is not rendered";
        e.hint = "Statements that reference each other repeatedly multiply the tree; reference each part once";
        errors->push_back(std::move(e));
    }
    return root;
}

namespace {
ElementPtr evaluateRootImpl(const ParseResult& result, const EvaluationContext& ctx, const SchemaContext& schema,
                            std::vector<OpenUIError>* errors) {
    if (result.root) return evaluateElementProps(result.root, ctx, schema, errors);
    if (!result.rootExpression) return nullptr;
    const Value value = evaluate(result.rootExpression, ctx, &schema);
    if (value.isElement()) return evaluateElementProps(value.elementPtr(), ctx, schema, errors);
    if (errors) {
        OpenUIError e;
        e.source = "runtime";
        e.code = "no-root";
        e.statementId = "root";
        e.message = "root does not evaluate to a component";
        errors->push_back(std::move(e));
    }
    return nullptr;
}
}  // namespace

}  // namespace openui

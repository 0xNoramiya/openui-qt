// SPDX-License-Identifier: MIT
#include "openui/json.hpp"

#include <ostream>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>
#include <unordered_map>

#include "openui/ast.hpp"
#include "openui/js.hpp"

namespace openui::json {

namespace {

class Reader {
public:
    explicit Reader(std::string_view s) : s_(s) {}

    std::optional<Value> document(std::string* error) {
        ws();
        auto v = value(0);
        if (!v) {
            if (error) *error = err_.empty() ? "unexpected token" : err_;
            return std::nullopt;
        }
        ws();
        if (i_ != s_.size()) {
            if (error) *error = "unexpected trailing characters";
            return std::nullopt;
        }
        return v;
    }

private:
    std::string_view s_;
    std::size_t i_ = 0;
    std::string err_;

    void ws() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\n' || s_[i_] == '\r')) ++i_;
    }
    bool lit(std::string_view w) {
        if (s_.substr(i_, w.size()) == w) {
            i_ += w.size();
            return true;
        }
        return false;
    }

    std::optional<Value> value(int depth) {
        if (depth > 512) {
            err_ = "nesting too deep";
            return std::nullopt;
        }
        if (i_ >= s_.size()) return std::nullopt;
        const char c = s_[i_];
        if (c == '{') return object(depth);
        if (c == '[') return array(depth);
        if (c == '"') {
            auto str = string();
            if (!str) return std::nullopt;
            return Value(std::move(*str));
        }
        if (lit("true")) return Value(true);
        if (lit("false")) return Value(false);
        if (lit("null")) return Value(nullptr);
        return number();
    }

    std::optional<Value> number() {
        const std::size_t start = i_;
        if (i_ < s_.size() && s_[i_] == '-') ++i_;
        if (i_ >= s_.size()) return std::nullopt;
        if (s_[i_] == '0') {
            ++i_;
        } else if (s_[i_] >= '1' && s_[i_] <= '9') {
            while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') ++i_;
        } else {
            return std::nullopt;
        }
        if (i_ < s_.size() && s_[i_] == '.') {
            ++i_;
            const std::size_t d = i_;
            while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') ++i_;
            if (i_ == d) return std::nullopt;
        }
        if (i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
            ++i_;
            if (i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) ++i_;
            const std::size_t d = i_;
            while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') ++i_;
            if (i_ == d) return std::nullopt;
        }
        return Value(js::stringToNumber(s_.substr(start, i_ - start)));
    }

    static int hex(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    bool hex4(std::uint32_t& out) {
        if (i_ + 4 > s_.size()) return false;
        out = 0;
        for (int k = 0; k < 4; ++k) {
            const int h = hex(s_[i_ + static_cast<std::size_t>(k)]);
            if (h < 0) return false;
            out = out * 16 + static_cast<std::uint32_t>(h);
        }
        i_ += 4;
        return true;
    }

    std::optional<std::string> string() {
        ++i_;  // opening quote
        std::string out;
        while (true) {
            if (i_ >= s_.size()) return std::nullopt;
            const char c = s_[i_];
            if (c == '"') {
                ++i_;
                return out;
            }
            if (static_cast<unsigned char>(c) < 0x20) return std::nullopt;
            if (c != '\\') {
                out.push_back(c);
                ++i_;
                continue;
            }
            ++i_;
            if (i_ >= s_.size()) return std::nullopt;
            const char e = s_[i_++];
            switch (e) {
                case '"':
                    out.push_back('"');
                    break;
                case '\\':
                    out.push_back('\\');
                    break;
                case '/':
                    out.push_back('/');
                    break;
                case 'b':
                    out.push_back('\b');
                    break;
                case 'f':
                    out.push_back('\f');
                    break;
                case 'n':
                    out.push_back('\n');
                    break;
                case 'r':
                    out.push_back('\r');
                    break;
                case 't':
                    out.push_back('\t');
                    break;
                case 'u': {
                    std::uint32_t cp = 0;
                    if (!hex4(cp)) return std::nullopt;
                    if (cp >= 0xD800 && cp <= 0xDBFF && s_.substr(i_, 2) == "\\u") {
                        const std::size_t save = i_;
                        i_ += 2;
                        std::uint32_t lo = 0;
                        if (hex4(lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        } else {
                            i_ = save;
                        }
                    }
                    // A lone surrogate stays (WTF-8), as in a JavaScript string.
                    js::appendUtf8(out, cp);
                    break;
                }
                default:
                    return std::nullopt;
            }
        }
    }

    std::optional<Value> array(int depth) {
        ++i_;
        Array out;
        ws();
        if (i_ < s_.size() && s_[i_] == ']') {
            ++i_;
            return makeArray(std::move(out));
        }
        while (true) {
            ws();
            auto v = value(depth + 1);
            if (!v) return std::nullopt;
            out.push_back(std::move(*v));
            ws();
            if (i_ < s_.size() && s_[i_] == ',') {
                ++i_;
                continue;
            }
            if (i_ < s_.size() && s_[i_] == ']') {
                ++i_;
                return makeArray(std::move(out));
            }
            return std::nullopt;
        }
    }

    std::optional<Value> object(int depth) {
        ++i_;
        Object out;
        ws();
        if (i_ < s_.size() && s_[i_] == '}') {
            ++i_;
            return makeObject(std::move(out));
        }
        while (true) {
            ws();
            if (i_ >= s_.size() || s_[i_] != '"') return std::nullopt;
            auto key = string();
            if (!key) return std::nullopt;
            ws();
            if (i_ >= s_.size() || s_[i_] != ':') return std::nullopt;
            ++i_;
            ws();
            auto v = value(depth + 1);
            if (!v) return std::nullopt;
            out.set(std::move(*key), std::move(*v));
            ws();
            if (i_ < s_.size() && s_[i_] == ',') {
                ++i_;
                continue;
            }
            if (i_ < s_.size() && s_[i_] == '}') {
                ++i_;
                return makeObject(std::move(out));
            }
            return std::nullopt;
        }
    }
};

const char* kindName(AstKind k) {
    switch (k) {
        case AstKind::Comp:
            return "Comp";
        case AstKind::Str:
            return "Str";
        case AstKind::Num:
            return "Num";
        case AstKind::Bool:
            return "Bool";
        case AstKind::Null:
            return "Null";
        case AstKind::Arr:
            return "Arr";
        case AstKind::Obj:
            return "Obj";
        case AstKind::Ref:
            return "Ref";
        case AstKind::Ph:
            return "Ph";
        case AstKind::StateRef:
            return "StateRef";
        case AstKind::RuntimeRef:
            return "RuntimeRef";
        case AstKind::BinOp:
            return "BinOp";
        case AstKind::UnaryOp:
            return "UnaryOp";
        case AstKind::Ternary:
            return "Ternary";
        case AstKind::Member:
            return "Member";
        case AstKind::Index:
            return "Index";
        case AstKind::Assign:
            return "Assign";
    }
    return "Null";
}

// The JSON shape of each AST node, built once per node. A materialized expression shares nodes
// (mappedProps alias args; an inlined reference appears at every use), so its printed form can be
// exponentially larger than the nodes: sharing the shapes keeps memory linear while the writer
// streams the expansion.
using ShapeMemo = std::unordered_map<const Ast*, Value>;

Value astShape(const Ast& a, ShapeMemo& memo);

Value astOrNull(const AstPtr& p, ShapeMemo& memo) {
    return p ? astShape(*p, memo) : Value(nullptr);
}

Value astShape(const Ast& a, ShapeMemo& memo) {
    if (auto it = memo.find(&a); it != memo.end()) return it->second;
    Object o;
    o.set("k", kindName(a.k));
    switch (a.k) {
        case AstKind::Comp: {
            o.set("name", a.name);
            Array args;
            for (const auto& x : a.args) args.push_back(astShape(*x, memo));
            o.set("args", makeArray(std::move(args)));
            // lang-core's order: the parser sets fn, the statement pass stamps componentId, and
            // materialization spreads mappedProps in last.
            if (a.fn) o.set("fn", true);
            if (!a.componentId.empty()) o.set("componentId", a.componentId);
            if (a.hasMapped) {
                Object m;
                for (const auto& [k, v] : a.mappedProps) m.set(k, astShape(*v, memo));
                o.set("mappedProps", makeObject(std::move(m)));
            }
            break;
        }
        case AstKind::Str:
            o.set("v", a.str);
            break;
        case AstKind::Num:
            o.set("v", a.num);
            break;
        case AstKind::Bool:
            o.set("v", a.boolean);
            break;
        case AstKind::Arr: {
            Array els;
            for (const auto& x : a.args) els.push_back(astShape(*x, memo));
            o.set("els", makeArray(std::move(els)));
            break;
        }
        case AstKind::Obj: {
            Array entries;
            for (const auto& [k, v] : a.entries) entries.push_back(makeArray({Value(k), astShape(*v, memo)}));
            o.set("entries", makeArray(std::move(entries)));
            break;
        }
        case AstKind::Ref:
        case AstKind::Ph:
        case AstKind::StateRef:
            o.set("n", a.name);
            break;
        case AstKind::RuntimeRef:
            o.set("n", a.name);
            o.set("refType", a.refType);
            break;
        case AstKind::BinOp:
            o.set("op", a.op);
            o.set("left", astOrNull(a.a, memo));
            o.set("right", astOrNull(a.b, memo));
            break;
        case AstKind::UnaryOp:
            o.set("op", a.op);
            o.set("operand", astOrNull(a.a, memo));
            break;
        case AstKind::Ternary:
            o.set("cond", astOrNull(a.a, memo));
            o.set("then", astOrNull(a.b, memo));
            o.set("else", astOrNull(a.c, memo));
            break;
        case AstKind::Member:
            o.set("obj", astOrNull(a.a, memo));
            o.set("field", a.str);
            break;
        case AstKind::Index:
            o.set("obj", astOrNull(a.a, memo));
            o.set("index", astOrNull(a.b, memo));
            break;
        case AstKind::Assign:
            o.set("target", a.name);
            o.set("value", astOrNull(a.a, memo));
            break;
        case AstKind::Null:
            break;
    }
    Value shape = makeObject(std::move(o));
    memo.emplace(&a, shape);
    return shape;
}

Value stepShape(const ActionStep& s, ShapeMemo& memo) {
    Object o;
    switch (s.type) {
        case ActionStep::Type::Run:
            o.set("type", "run");
            o.set("statementId", s.statementId);
            o.set("refType", s.refType);
            break;
        case ActionStep::Type::ContinueConversation:
            o.set("type", "continue_conversation");
            o.set("message", s.message);
            o.set("context", s.context);
            break;
        case ActionStep::Type::OpenUrl:
            o.set("type", "open_url");
            o.set("url", s.url);
            break;
        case ActionStep::Type::Set:
            o.set("type", "set");
            o.set("target", s.target);
            o.set("valueAST", astOrNull(s.valueAst, memo));
            break;
        case ActionStep::Type::Reset: {
            o.set("type", "reset");
            Array t;
            for (const auto& x : s.targets) t.emplace_back(x);
            o.set("targets", makeArray(std::move(t)));
            break;
        }
        case ActionStep::Type::Custom:
            o.set("type", "custom_action");
            o.set("name", s.name);
            o.set("params", makeObject(s.params));
            break;
    }
    return makeObject(std::move(o));
}

}  // namespace

std::optional<Value> parse(std::string_view text, std::string* error) {
    return Reader(text).document(error);
}

std::string quote(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    static const char* hexd = "0123456789abcdef";
    for (std::size_t i = 0; i < s.size(); ++i) {
        const auto c = static_cast<unsigned char>(s[i]);
        // A WTF-8 surrogate. A high one followed by a low one is a single character, which
        // JSON.stringify writes as itself; a lone one it writes as \udXXX. (Other bytes, even
        // invalid UTF-8, are kept as they are.)
        if (const char16_t unit = js::surrogateAt(s, i)) {
            const char16_t next = js::surrogateAt(s, i + 3);
            if (unit <= 0xDBFF && next >= 0xDC00) {
                js::appendUtf8(out, 0x10000 + ((char32_t{unit} - 0xD800) << 10) + (char32_t{next} - 0xDC00));
                i += 5;
                continue;
            }
            out += "\\u";
            for (int shift = 12; shift >= 0; shift -= 4) out.push_back(hexd[(unit >> shift) & 0xF]);
            i += 2;
            continue;
        }
        switch (c) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (c < 0x20) {
                    out += "\\u00";
                    out.push_back(hexd[c >> 4]);
                    out.push_back(hexd[c & 0xF]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
    return out;
}

namespace {

class Writer {
public:
    explicit Writer(const StringifyOptions& o, std::ostream* sink = nullptr) : opt_(o), sink_(sink) {}
    std::string out;

    void flush() {
        if (!sink_) return;
        sink_->write(out.data(), static_cast<std::streamsize>(out.size()));
        written_ += out.size();
        out.clear();
    }
    /// Also counts what is written after the last check (the last value, closing brackets).
    [[nodiscard]] bool overflowed() const {
        return overflow_ || (opt_.maxBytes && written_ + out.size() > opt_.maxBytes);
    }

    void write(const Value& v, int depth) {
        if (overflow_) return;
        if (opt_.maxBytes && written_ + out.size() > opt_.maxBytes) {
            overflow_ = true;
            return;
        }
        if (sink_ && out.size() >= (1u << 16)) flush();
        if (v.isUndefined()) {
            out += depth == 0 ? "undefined" : "null";
            return;
        }
        if (v.isNull()) {
            out += "null";
            return;
        }
        if (v.isBool()) {
            out += v.asBool() ? "true" : "false";
            return;
        }
        if (v.isNumber()) {
            const double d = v.asNumber();
            out += std::isfinite(d) ? js::numberToString(d) : "null";
            return;
        }
        if (v.isString()) {
            out += quote(v.asString());
            return;
        }
        if (v.isArray()) {
            const Array& a = v.asArray();
            if (a.empty()) {
                out += "[]";
                return;
            }
            out.push_back('[');
            for (std::size_t i = 0; i < a.size(); ++i) {
                if (i) out.push_back(',');
                newline(depth + 1);
                write(a[i].isUndefined() ? Value(nullptr) : a[i], depth + 1);
            }
            newline(depth);
            out.push_back(']');
            return;
        }
        if (v.isObject()) {
            writeObject(v.asObject(), depth);
            return;
        }
        if (v.isElement()) {
            const Element& e = v.asElement();
            Object o;
            o.set("type", "element");
            o.set("typeName", e.typeName);
            o.set("props", makeObject(e.props));
            o.set("partial", e.partial);
            if (e.hasDynamicProps) o.set("hasDynamicProps", *e.hasDynamicProps);
            if (e.componentId) o.set("componentId", *e.componentId);
            if (e.statementId) o.set("statementId", *e.statementId);
            writeObject(o, depth);
            return;
        }
        if (v.isAst()) {
            write(astShape(*v.asAst(), shapes_), depth);
            return;
        }
        if (v.isPlan()) {
            Array steps;
            for (const auto& s : v.asPlan().steps) steps.push_back(stepShape(*s, shapes_));
            Object o;
            o.set("steps", makeArray(std::move(steps)));
            writeObject(o, depth);
            return;
        }
        if (v.isBinding()) {
            Object o;
            o.set("__reactive", "assign");
            o.set("target", v.asBinding().target);
            o.set("expr", astOrNull(v.asBinding().expr, shapes_));
            writeObject(o, depth);
            return;
        }
    }

private:
    const StringifyOptions& opt_;
    std::ostream* sink_ = nullptr;
    ShapeMemo shapes_;
    std::size_t written_ = 0;
    bool overflow_ = false;

    void newline(int depth) {
        if (opt_.indent <= 0) return;
        out.push_back('\n');
        out.append(static_cast<std::size_t>(depth) * static_cast<std::size_t>(opt_.indent), ' ');
    }

    void writeObject(const Object& o, int depth) {
        std::vector<const Object::Entry*> entries;
        for (const auto& e : o.entries())
            if (!e.second.isUndefined()) entries.push_back(&e);
        if (opt_.sortKeys)
            std::sort(entries.begin(), entries.end(), [](auto* a, auto* b) { return a->first < b->first; });
        if (entries.empty()) {
            out += "{}";
            return;
        }
        out.push_back('{');
        bool first = true;
        for (const auto* e : entries) {
            if (!first) out.push_back(',');
            first = false;
            newline(depth + 1);
            out += quote(e->first);
            out += opt_.indent > 0 ? ": " : ":";
            write(e->second, depth + 1);
        }
        newline(depth);
        out.push_back('}');
    }
};

}  // namespace

std::string stringify(const Value& value, const StringifyOptions& options) {
    Writer w(options);
    w.write(value, 0);
    return std::move(w.out);
}

bool write(std::ostream& out, const Value& value, const StringifyOptions& options) {
    Writer w(options, &out);
    w.write(value, 0);
    if (w.overflowed()) return false;
    w.flush();
    return true;
}

bool printsWithin(const Value& value, std::size_t maxBytes, const StringifyOptions& options) {
    struct Discard : std::streambuf {
        int overflow(int c) override { return c == traits_type::eof() ? 0 : c; }
        std::streamsize xsputn(const char*, std::streamsize n) override { return n; }
    } discard;
    std::ostream sink(&discard);
    StringifyOptions o = options;
    o.maxBytes = maxBytes;
    return write(sink, value, o);
}

namespace {

// Decides whether two values print the same text without printing either: the text of a value
// with shared parts can be exponentially longer than the value. Each pair of shared arrays or
// objects is compared once.
class SameText {
public:
    bool eq(const Value& a, const Value& b, bool top) {
        if (a.isUndefined() || b.isUndefined()) {
            // "undefined" at top level, null inside an array (object members are skipped earlier).
            if (top) return a.isUndefined() && b.isUndefined();
        }
        const Value x = printable(a);
        const Value y = printable(b);
        if (x.index() != y.index()) return false;
        if (x.isNull()) return true;
        if (x.isBool()) return x.asBool() == y.asBool();
        if (x.isNumber()) return x.asNumber() == y.asNumber();  // -0 and 0 both print "0"
        if (x.isString()) return x.asString() == y.asString();
        if (x.isArray()) return arrays(x.asArray(), y.asArray());
        if (x.isObject()) return objects(x.asObject(), y.asObject());
        if (x.isElement()) {
            // The writer's element form, field by field.
            const Element& p = x.asElement();
            const Element& q = y.asElement();
            return p.typeName == q.typeName && objects(p.props, q.props) && p.partial == q.partial &&
                   p.hasDynamicProps == q.hasDynamicProps && p.componentId == q.componentId &&
                   p.statementId == q.statementId;
        }
        return false;  // printable() leaves no other kinds
    }

private:
    ShapeMemo shapes_;
    std::unordered_map<const ActionPlan*, Value> plans_;
    std::set<std::pair<const void*, const void*>> same_;

    // What the writer prints for v, as plain data: AST nodes, plans and bindings as their shapes,
    // undefined and non-finite numbers as null.
    Value printable(const Value& v) {
        if (v.isUndefined()) return nullptr;
        if (v.isNumber() && !std::isfinite(v.asNumber())) return nullptr;
        if (v.isAst()) return astShape(*v.asAst(), shapes_);
        if (v.isPlan()) {
            const ActionPlan* key = &v.asPlan();
            if (auto it = plans_.find(key); it != plans_.end()) return it->second;
            Array steps;
            for (const auto& st : v.asPlan().steps) steps.push_back(stepShape(*st, shapes_));
            Object o;
            o.set("steps", makeArray(std::move(steps)));
            Value shape = makeObject(std::move(o));
            plans_.emplace(key, shape);
            return shape;
        }
        if (v.isBinding()) {
            Object o;
            o.set("__reactive", "assign");
            o.set("target", v.asBinding().target);
            o.set("expr", astOrNull(v.asBinding().expr, shapes_));
            return makeObject(std::move(o));
        }
        return v;
    }

    bool arrays(const Array& p, const Array& q) {
        if (&p == &q) return true;
        if (same_.count({&p, &q})) return true;
        if (p.size() != q.size()) return false;
        for (std::size_t i = 0; i < p.size(); ++i)
            if (!eq(p[i], q[i], false)) return false;
        same_.insert({&p, &q});
        return true;
    }

    bool objects(const Object& p, const Object& q) {
        if (&p == &q) return true;
        if (same_.count({&p, &q})) return true;
        // Members print in order, undefined ones not at all.
        auto pi = p.entries().begin();
        auto qi = q.entries().begin();
        const auto pe = p.entries().end();
        const auto qe = q.entries().end();
        for (;;) {
            while (pi != pe && pi->second.isUndefined()) ++pi;
            while (qi != qe && qi->second.isUndefined()) ++qi;
            if (pi == pe || qi == qe) break;
            if (pi->first != qi->first || !eq(pi->second, qi->second, false)) return false;
            ++pi;
            ++qi;
        }
        if (pi != pe || qi != qe) return false;
        same_.insert({&p, &q});
        return true;
    }
};

}  // namespace

bool samePrintedForm(const Value& a, const Value& b) {
    return SameText().eq(a, b, true);
}

}  // namespace openui::json

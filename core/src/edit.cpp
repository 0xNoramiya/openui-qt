// SPDX-License-Identifier: MIT
#include "openui/edit.hpp"

#include <algorithm>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

#include "openui/js.hpp"
#include "openui/json.hpp"
#include "syntax.hpp"

namespace openui {

using namespace detail;

namespace {

struct ParsedStatement {
    std::string id;
    AstPtr ast;
    std::string raw;
};

std::vector<ParsedStatement> parseStatements(std::string_view input) {
    std::vector<ParsedStatement> out;
    for (const auto& s : split(tokenize(input))) {
        const std::size_t end = std::min(s.end, input.size());
        const std::size_t start = std::min(s.start, end);
        out.push_back({s.id, parseExpression(s.tokens), std::string(js::trimEnd(input.substr(start, end - start)))});
    }
    return out;
}

}  // namespace

std::string completeStatements(std::string_view text) {
    const auto stmts = split(tokenize(text));
    std::size_t cut = 0;
    for (const auto& st : stmts) {
        // Complete once a newline at depth 0 follows it inside the text.
        if (st.end == std::string::npos || st.end >= text.size()) break;
        cut = st.end;
    }
    return std::string(text.substr(0, cut));
}

std::string mergeStatements(std::string_view existing, std::string_view patch, std::string_view rootId) {
    const auto existingStmts = parseStatements(existing);
    const std::string patchText = stripFences(patch);
    const auto patchStmts = parseStatements(patchText);

    auto joinRaw = [](const std::vector<ParsedStatement>& stmts) {
        std::string out;
        for (std::size_t i = 0; i < stmts.size(); ++i) {
            if (i) out.push_back('\n');
            out += stmts[i].raw;
        }
        return out;
    };
    if (existingStmts.empty()) return joinRaw(patchStmts);
    if (patchStmts.empty()) return std::string(existing);

    std::unordered_map<std::string, std::string> merged;
    std::unordered_map<std::string, AstPtr> asts;
    std::vector<std::string> order;
    for (const auto& s : existingStmts) {
        if (!merged.count(s.id)) order.push_back(s.id);
        merged[s.id] = s.raw;
        asts[s.id] = s.ast;
    }
    for (const auto& s : patchStmts) {
        if (s.ast->k == AstKind::Null) {
            merged.erase(s.id);
            asts.erase(s.id);
            order.erase(std::remove(order.begin(), order.end(), s.id), order.end());
            continue;
        }
        if (!merged.count(s.id)) order.push_back(s.id);
        merged[s.id] = s.raw;
        asts[s.id] = s.ast;
    }

    // GC from the root.
    const std::string root(rootId);
    if (asts.count(root)) {
        std::unordered_set<std::string> reachable{root};
        std::vector<std::string> queue{root};
        while (!queue.empty()) {
            const std::string id = queue.back();
            queue.pop_back();
            auto it = asts.find(id);
            if (it == asts.end()) continue;
            std::vector<std::string> refs;
            walkAst(*it->second, [&](const Ast& n) {
                if (n.k == AstKind::Ref || n.k == AstKind::RuntimeRef) refs.push_back(n.name);
            });
            for (const auto& r : refs) {
                if (!reachable.count(r) && asts.count(r)) {
                    reachable.insert(r);
                    queue.push_back(r);
                }
            }
        }
        for (const auto& id : order)
            if (!id.empty() && id[0] == '$') reachable.insert(id);
        for (std::size_t i = order.size(); i-- > 0;) {
            if (!reachable.count(order[i])) {
                merged.erase(order[i]);
                order.erase(order.begin() + static_cast<long>(i));
            }
        }
    }

    std::string out;
    bool first = true;
    for (const auto& id : order) {
        auto it = merged.find(id);
        if (it == merged.end()) continue;
        if (!first) out.push_back('\n');
        first = false;
        out += it->second;
    }
    return out;
}

// ── serialize.ts ──

namespace {

int precedence(const std::string& op) {
    if (op == "||") return 2;
    if (op == "&&") return 3;
    if (op == "==" || op == "!=") return 4;
    if (op == ">" || op == "<" || op == ">=" || op == "<=") return 5;
    if (op == "+" || op == "-") return 6;
    if (op == "*" || op == "/" || op == "%") return 7;
    return 0;
}

bool isPlainIdent(const std::string& k) {
    if (k.empty()) return false;
    auto start = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '$'; };
    if (!start(k[0])) return false;
    return std::all_of(k.begin() + 1, k.end(), [&](char c) { return start(c) || (c >= '0' && c <= '9'); });
}

std::string operand(const Ast& node, int min, const CompiledSchema& schema);

std::string serializeAstImpl(const Ast& node, const CompiledSchema& schema) {
    switch (node.k) {
        case AstKind::Str:
            return json::quote(node.str);
        case AstKind::Num:
            return js::numberToString(node.num);
        case AstKind::Bool:
            return node.boolean ? "true" : "false";
        case AstKind::Null:
            return "null";
        case AstKind::Ph:
        case AstKind::StateRef:
        case AstKind::RuntimeRef:
        case AstKind::Ref:
            return node.name;
        case AstKind::Arr: {
            std::string out = "[";
            for (std::size_t i = 0; i < node.args.size(); ++i) {
                if (i) out += ", ";
                out += serializeAstImpl(*node.args[i], schema);
            }
            return out + "]";
        }
        case AstKind::Obj: {
            std::string out = "{";
            for (std::size_t i = 0; i < node.entries.size(); ++i) {
                if (i) out += ", ";
                const auto& [k, v] = node.entries[i];
                out += (isPlainIdent(k) ? k : json::quote(k)) + ": " + serializeAstImpl(*v, schema);
            }
            return out + "}";
        }
        case AstKind::BinOp: {
            const int prec = precedence(node.op);
            return operand(*node.a, prec, schema) + " " + node.op + " " + operand(*node.b, prec + 1, schema);
        }
        case AstKind::UnaryOp:
            return node.op + operand(*node.a, 8, schema);
        case AstKind::Ternary:
            return operand(*node.a, 2, schema) + " ? " + operand(*node.b, 2, schema) + " : " +
                   operand(*node.c, 2, schema);
        case AstKind::Member:
            return operand(*node.a, 9, schema) + "." + node.str;
        case AstKind::Index:
            return operand(*node.a, 9, schema) + "[" + serializeAstImpl(*node.b, schema) + "]";
        case AstKind::Assign:
            return node.name + " = " + serializeAstImpl(*node.a, schema);
        case AstKind::Comp: {
            std::string args;
            for (std::size_t i = 0; i < node.args.size(); ++i) {
                if (i) args += ", ";
                args += serializeAstImpl(*node.args[i], schema);
            }
            if (schema.call(node.name) && node.name != "Action") return "@" + node.name + "(" + args + ")";
            return node.name + "(" + args + ")";
        }
    }
    return "null";
}

std::string operand(const Ast& node, int min, const CompiledSchema& schema) {
    const std::string inner = serializeAstImpl(node, schema);
    const int prec = node.k == AstKind::Ternary   ? 1
                     : node.k == AstKind::BinOp   ? precedence(node.op)
                     : node.k == AstKind::UnaryOp ? 8
                                                  : 10;
    return prec < min ? "(" + inner + ")" : inner;
}

struct Collector {
    std::vector<std::pair<std::string, std::string>> statements;
    std::unordered_set<std::string> registered;
    void add(const std::string& id, std::string text) {
        if (!registered.insert(id).second) return;
        statements.emplace_back(id, std::move(text));
    }
};

std::string serializeElementExpr(const Element& node, const CompiledSchema& schema, Collector& c);

std::string serializeValue(const Value& value, const CompiledSchema& schema, Collector& c) {
    if (value.isNullish()) return "null";
    if (value.isString()) return json::quote(value.asString());
    if (value.isNumber()) return js::numberToString(value.asNumber());
    if (value.isBool()) return value.asBool() ? "true" : "false";
    if (value.isElement()) {
        const Element& el = value.asElement();
        if (el.statementId && !el.statementId->empty()) {
            if (!c.registered.count(*el.statementId)) {
                const std::string expr = serializeElementExpr(el, schema, c);
                c.add(*el.statementId, *el.statementId + " = " + expr);
            }
            return *el.statementId;
        }
        return serializeElementExpr(el, schema, c);
    }
    if (value.isAst()) return serializeAstImpl(*value.asAst(), schema);
    if (value.isArray()) {
        std::string out = "[";
        const Array& a = value.asArray();
        for (std::size_t i = 0; i < a.size(); ++i) {
            if (i) out += ", ";
            out += serializeValue(a[i], schema, c);
        }
        return out + "]";
    }
    if (value.isObject() || value.isPlan() || value.isBinding()) {
        // Plans and bindings print as the plain objects they are in lang-core. A plan prints its
        // expressions, which share parts: bounded like every such text (D16).
        if (!value.isObject() && !json::printsWithin(value, json::kMaxSharedText))
            throw std::length_error("an action plan in the tree is more than 16 MiB as JSON");
        const Value obj = value.isObject() ? value : *json::parse(json::stringify(value));
        std::string out = "{";
        bool first = true;
        for (const auto& [k, v] : obj.asObject().entries()) {
            if (v.isUndefined()) continue;
            if (!first) out += ", ";
            first = false;
            out += k + ": " + serializeValue(v, schema, c);
        }
        return out + "}";
    }
    return "null";
}

std::string serializeElementExpr(const Element& node, const CompiledSchema& schema, Collector& c) {
    std::vector<std::string> args;
    if (const auto* params = schema.component(node.typeName)) {
        for (const auto& p : *params) args.push_back(serializeValue(node.props.get(p.name), schema, c));
        while (!args.empty()) {
            if (args.back() != "null") break;
            const ParamDef& p = (*params)[args.size() - 1];
            if (p.required) break;
            args.pop_back();
        }
    } else {
        for (const auto& [k, v] : node.props.entries()) args.push_back(serializeValue(v, schema, c));
    }
    std::string out = node.typeName + "(";
    for (std::size_t i = 0; i < args.size(); ++i) out += (i ? ", " : "") + args[i];
    return out + ")";
}

}  // namespace

std::string serializeAst(const Ast& node, const CompiledSchema& schema) {
    return serializeAstImpl(node, schema);
}

std::string jsonToOpenUI(const Element& root, const CompiledSchema& schema, const Object* stateDeclarations) {
    Collector c;
    const std::string rootExpr = serializeElementExpr(root, schema, c);
    const std::string rootId = root.statementId && !root.statementId->empty() ? *root.statementId : "root";
    std::string out = rootId + " = " + rootExpr;
    for (const auto& [id, text] : c.statements) {
        if (id == rootId) continue;
        out += "\n" + text;
    }
    if (stateDeclarations) {
        for (const auto& [name, v] : stateDeclarations->entries()) {
            if (v.isNull()) continue;
            out += "\n" + name + " = " + serializeValue(v, schema, c);
        }
    }
    return out;
}

}  // namespace openui

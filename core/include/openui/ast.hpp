// SPDX-License-Identifier: MIT
// AST of OpenUI Lang expressions (lang-core parser/ast.ts).
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "openui/value.hpp"

namespace openui {

enum class AstKind {
    Comp,
    Str,
    Num,
    Bool,
    Null,
    Arr,
    Obj,
    Ref,
    Ph,
    StateRef,
    RuntimeRef,
    BinOp,
    UnaryOp,
    Ternary,
    Member,
    Index,
    Assign,
};

using AstEntries = std::vector<std::pair<std::string, AstPtr>>;

/// One node. Field use by kind:
///  Comp: name, args, mappedProps (if hasMapped), fn, componentId
///  Str: str   Num: num   Bool: boolean
///  Arr: args (elements)   Obj: entries
///  Ref/Ph/StateRef: name   RuntimeRef: name, refType
///  BinOp: op, a (left), b (right)   UnaryOp: op, a (operand)
///  Ternary: a (cond), b (then), c (else)
///  Member: a (obj), str (field)   Index: a (obj), b (index)
///  Assign: name (target), a (value)
struct Ast {
    AstKind k = AstKind::Null;
    std::string name;
    std::string str;
    double num = 0;
    bool boolean = false;
    std::string op;
    std::vector<AstPtr> args;
    AstEntries entries;
    bool hasMapped = false;
    AstEntries mappedProps;
    bool fn = false;
    std::string componentId;
    std::string refType;
    AstPtr a, b, c;

    static AstPtr null();
    static AstPtr string(std::string v);
    static AstPtr number(double v);
    static AstPtr boolean_(bool v);
};

/// Mutable node while building; frozen into an AstPtr.
using AstMut = std::shared_ptr<Ast>;

/// Pre-order walk over a node and its children (args, mappedProps, elements, operands). A node
/// reachable along several paths (shared subtrees of a materialized expression) is visited once.
void walkAst(const Ast& node, const std::function<void(const Ast&)>& visit);
/// Mutable walk (used to stamp component ids once per statement).
void walkAstMut(Ast& node, const std::function<void(Ast&)>& visit);

/// A plain value as a literal AST (`toLiteralAST`).
AstPtr toLiteralAst(const Value& value);
/// The value of a literal-only AST (`literalValue`); nullopt when it contains anything else.
std::optional<Value> literalValue(const Ast& node);

/// True for nodes that survive lowering and are resolved by the evaluator (`isRuntimeExpr`).
bool isRuntimeExpr(const Ast& node);

}  // namespace openui

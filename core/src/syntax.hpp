// SPDX-License-Identifier: MIT
// Internal: tokens, lexer, statement splitter, autoClose and the expression parser
// (lang-core parser/tokens.ts, lexer.ts, statements.ts, expressions.ts).
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "openui/ast.hpp"

namespace openui::detail {

enum class T {
    Newline,
    LParen,
    RParen,
    LBrack,
    RBrack,
    LBrace,
    RBrace,
    Comma,
    Colon,
    Equals,
    True,
    False,
    Null,
    Eof,
    Str,
    Num,
    Ident,
    Type,
    StateVar,
    Dot,
    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    EqEq,
    NotEq,
    Greater,
    Less,
    GreaterEq,
    LessEq,
    And,
    Or,
    Not,
    Question,
    BuiltinCall,
};

struct Token {
    T t = T::Eof;
    std::string s;                          // Str value, identifier names
    double n = 0;                           // Num value
    std::size_t start = std::string::npos;  // source offset for idents, newlines, EOF
};

std::vector<Token> tokenize(std::string_view src);

struct RawStmt {
    std::string id;
    T idTokenType = T::Ident;
    std::vector<Token> tokens;
    std::size_t start = 0;
    std::size_t end = std::string::npos;  // npos: end of input
};

std::vector<RawStmt> split(const std::vector<Token>& tokens);

struct AutoClosed {
    std::string text;
    bool wasIncomplete = false;
};
AutoClosed autoClose(std::string_view input);

AstPtr parseExpression(const std::vector<Token>& tokens);

/// True for a built-in function, step, or Action (not a component).
bool isBuiltinName(std::string_view name);
/// `name in { Query, Mutation }` in JavaScript, including Object.prototype names.
bool isReservedCall(std::string_view name);

}  // namespace openui::detail

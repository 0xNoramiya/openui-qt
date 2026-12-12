// SPDX-License-Identifier: MIT
#include "syntax.hpp"

#include <array>
#include <cmath>

#include "openui/js.hpp"
#include "openui/json.hpp"

namespace openui::detail {

namespace {

bool isAlpha(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
bool isAlnum(char c) {
    return isAlpha(c) || (c >= '0' && c <= '9');
}
bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

}  // namespace

bool isBuiltinName(std::string_view name) {
    static const std::array<std::string_view, 20> names = {
        "Count", "First", "Last", "Sum",  "Avg", "Min",         "Max",     "Sort", "Filter", "Round",
        "Abs",   "Floor", "Ceil", "Each", "Run", "ToAssistant", "OpenUrl", "Set",  "Reset",  "Action"};
    for (auto n : names)
        if (n == name) return true;
    return false;
}

bool isReservedCall(std::string_view name) {
    static const std::array<std::string_view, 14> names = {
        "Query",          "Mutation",         "constructor",      "__defineGetter__", "__defineSetter__",
        "hasOwnProperty", "__lookupGetter__", "__lookupSetter__", "isPrototypeOf",    "propertyIsEnumerable",
        "toString",       "valueOf",          "__proto__",        "toLocaleString"};
    for (auto n : names)
        if (n == name) return true;
    return false;
}

// ── lexer (lexer.ts) ──

std::vector<Token> tokenize(std::string_view src) {
    std::vector<Token> tokens;
    std::size_t i = 0;
    const std::size_t n = src.size();
    auto push = [&](T t) { tokens.push_back(Token{t, {}, 0, std::string::npos}); };

    while (i < n) {
        while (i < n && (src[i] == ' ' || src[i] == '\t' || src[i] == '\r')) ++i;
        if (i >= n) break;
        const char c = src[i];

        if (c == '\n') {
            tokens.push_back(Token{T::Newline, {}, 0, i});
            ++i;
            continue;
        }
        switch (c) {
            case '(':
                push(T::LParen);
                ++i;
                continue;
            case ')':
                push(T::RParen);
                ++i;
                continue;
            case '[':
                push(T::LBrack);
                ++i;
                continue;
            case ']':
                push(T::RBrack);
                ++i;
                continue;
            case '{':
                push(T::LBrace);
                ++i;
                continue;
            case '}':
                push(T::RBrace);
                ++i;
                continue;
            case ',':
                push(T::Comma);
                ++i;
                continue;
            case ':':
                push(T::Colon);
                ++i;
                continue;
            default:
                break;
        }
        if (c == '=') {
            if (i + 1 < n && src[i + 1] == '=') {
                push(T::EqEq);
                i += 2;
            } else {
                push(T::Equals);
                ++i;
            }
            continue;
        }
        if (c == '!') {
            if (i + 1 < n && src[i + 1] == '=') {
                push(T::NotEq);
                i += 2;
            } else {
                push(T::Not);
                ++i;
            }
            continue;
        }
        if (c == '>') {
            if (i + 1 < n && src[i + 1] == '=') {
                push(T::GreaterEq);
                i += 2;
            } else {
                push(T::Greater);
                ++i;
            }
            continue;
        }
        if (c == '<') {
            if (i + 1 < n && src[i + 1] == '=') {
                push(T::LessEq);
                i += 2;
            } else {
                push(T::Less);
                ++i;
            }
            continue;
        }
        if (c == '&') {
            push(T::And);
            i += (i + 1 < n && src[i + 1] == '&') ? 2 : 1;
            continue;
        }
        if (c == '|') {
            push(T::Or);
            i += (i + 1 < n && src[i + 1] == '|') ? 2 : 1;
            continue;
        }
        if (c == '.') {
            push(T::Dot);
            ++i;
            continue;
        }
        if (c == '?') {
            push(T::Question);
            ++i;
            continue;
        }
        if (c == '+') {
            push(T::Plus);
            ++i;
            continue;
        }
        if (c == '*') {
            push(T::Star);
            ++i;
            continue;
        }
        if (c == '#' || (c == '/' && i + 1 < n && src[i + 1] == '/')) {
            while (i < n && src[i] != '\n') ++i;
            continue;
        }
        if (c == '/') {
            push(T::Slash);
            ++i;
            continue;
        }
        if (c == '%') {
            push(T::Percent);
            ++i;
            continue;
        }

        if (c == '"') {
            const std::size_t start = i;
            ++i;
            bool closed = false;
            while (i < n) {
                if (src[i] == '\\') {
                    i += 2;
                } else if (src[i] == '"') {
                    ++i;
                    closed = true;
                    break;
                } else {
                    ++i;
                }
            }
            if (i > n) i = n;
            const std::string_view raw = src.substr(start, i - start);
            std::string candidate(raw);
            if (!closed) candidate.push_back('"');
            Token tok{T::Str, {}, 0, std::string::npos};
            if (auto v = json::parse(candidate); v && v->isString()) {
                tok.s = v->asString();
            } else {
                // raw.replace(/^"|"$/g, ""): strip one leading and one trailing quote
                std::string_view s = raw;
                if (!s.empty() && s.front() == '"') s.remove_prefix(1);
                if (!s.empty() && s.back() == '"') s.remove_suffix(1);
                tok.s = std::string(s);
            }
            tokens.push_back(std::move(tok));
            continue;
        }

        if (c == '\'') {
            ++i;
            std::string result;
            while (i < n) {
                if (src[i] == '\\') {
                    ++i;
                    if (i < n) {
                        const char esc = src[i];
                        if (esc == '\'')
                            result.push_back('\'');
                        else if (esc == '\\')
                            result.push_back('\\');
                        else if (esc == 'n')
                            result.push_back('\n');
                        else if (esc == 't')
                            result.push_back('\t');
                        else
                            result.push_back(esc);
                        ++i;
                    }
                } else if (src[i] == '\'') {
                    ++i;
                    break;
                } else {
                    result.push_back(src[i]);
                    ++i;
                }
            }
            tokens.push_back(Token{T::Str, std::move(result), 0, std::string::npos});
            continue;
        }

        if (c == '-') {
            bool afterValue = false;
            if (!tokens.empty()) {
                switch (tokens.back().t) {
                    case T::Num:
                    case T::Str:
                    case T::Ident:
                    case T::Type:
                    case T::RParen:
                    case T::RBrack:
                    case T::True:
                    case T::False:
                    case T::Null:
                    case T::StateVar:
                    case T::BuiltinCall:
                        afterValue = true;
                        break;
                    default:
                        break;
                }
            }
            if (!(!afterValue && i + 1 < n && isDigit(src[i + 1]))) {
                push(T::Minus);
                ++i;
                continue;
            }
        }

        const bool negDigit = c == '-' && i + 1 < n && isDigit(src[i + 1]);
        if (isDigit(c) || negDigit) {
            const std::size_t start = i;
            if (src[i] == '-') ++i;
            while (i < n && isDigit(src[i])) ++i;
            if (i < n && src[i] == '.' && i + 1 < n && isDigit(src[i + 1])) {
                ++i;
                while (i < n && isDigit(src[i])) ++i;
            }
            bool dangling = false;
            if (i < n && (src[i] == 'e' || src[i] == 'E')) {
                ++i;
                if (i < n && (src[i] == '+' || src[i] == '-')) ++i;
                const std::size_t d = i;
                while (i < n && isDigit(src[i])) ++i;
                dangling = i == d;
            }
            const double v = dangling ? NAN : js::stringToNumber(src.substr(start, i - start));
            tokens.push_back(Token{T::Num, {}, v, std::string::npos});
            continue;
        }

        if (c == '$' && i + 1 < n && isAlpha(src[i + 1])) {
            const std::size_t start = i;
            ++i;
            while (i < n && isAlnum(src[i])) ++i;
            tokens.push_back(Token{T::StateVar, std::string(src.substr(start, i - start)), 0, start});
            continue;
        }

        if (isAlpha(c)) {
            const std::size_t start = i;
            while (i < n && isAlnum(src[i])) ++i;
            const std::string_view word = src.substr(start, i - start);
            if (word == "true") {
                push(T::True);
                continue;
            }
            if (word == "false") {
                push(T::False);
                continue;
            }
            if (word == "null") {
                push(T::Null);
                continue;
            }
            const T kind = (c >= 'A' && c <= 'Z') ? T::Type : T::Ident;
            tokens.push_back(Token{kind, std::string(word), 0, start});
            continue;
        }

        if (c == '@' && i + 1 < n && isAlpha(src[i + 1])) {
            ++i;
            const std::size_t start = i;
            while (i < n && isAlnum(src[i])) ++i;
            tokens.push_back(Token{T::BuiltinCall, std::string(src.substr(start, i - start)), 0, std::string::npos});
            continue;
        }

        ++i;  // any other character
    }
    tokens.push_back(Token{T::Eof, {}, 0, n});
    return tokens;
}

// ── statements.ts ──

AutoClosed autoClose(std::string_view input) {
    std::vector<char> stack;
    char inStr = 0;
    bool esc = false;
    for (const char c : input) {
        if (esc) {
            esc = false;
            continue;
        }
        if (c == '\\' && inStr) {
            esc = true;
            continue;
        }
        if (inStr) {
            if (c == inStr) inStr = 0;
            continue;
        }
        if (c == '"' || c == '\'') {
            inStr = c;
            continue;
        }
        if (c == '(' || c == '[' || c == '{')
            stack.push_back(c);
        else if (c == ')' && !stack.empty() && stack.back() == '(')
            stack.pop_back();
        else if (c == ']' && !stack.empty() && stack.back() == '[')
            stack.pop_back();
        else if (c == '}' && !stack.empty() && stack.back() == '{')
            stack.pop_back();
    }
    const bool incomplete = inStr != 0 || !stack.empty();
    if (!incomplete) return {std::string(input), false};
    std::string out(input);
    if (inStr) {
        if (esc) out.push_back('\\');
        out.push_back(inStr);
    }
    for (auto it = stack.rbegin(); it != stack.rend(); ++it) out.push_back(*it == '(' ? ')' : *it == '[' ? ']' : '}');
    return {std::move(out), true};
}

std::vector<RawStmt> split(const std::vector<Token>& tokens) {
    std::vector<RawStmt> stmts;
    std::size_t pos = 0;
    const std::size_t len = tokens.size();
    auto skipLine = [&] {
        while (pos < len && tokens[pos].t != T::Newline && tokens[pos].t != T::Eof) ++pos;
    };
    while (pos < len) {
        while (pos < len && tokens[pos].t == T::Newline) ++pos;
        if (pos >= len || tokens[pos].t == T::Eof) break;
        const Token& tok = tokens[pos];
        if (tok.t != T::Ident && tok.t != T::Type && tok.t != T::StateVar) {
            skipLine();
            continue;
        }
        RawStmt stmt;
        stmt.id = tok.s;
        stmt.idTokenType = tok.t;
        stmt.start = tok.start;
        ++pos;
        if (pos >= len || tokens[pos].t != T::Equals) {
            skipLine();
            continue;
        }
        ++pos;
        int depth = 0;
        int ternaryDepth = 0;
        while (pos < len && tokens[pos].t != T::Eof) {
            const T tt = tokens[pos].t;
            if (tt == T::Newline && depth <= 0 && ternaryDepth <= 0) {
                std::size_t peek = pos + 1;
                while (peek < len && tokens[peek].t == T::Newline) ++peek;
                const T nextT = peek < len ? tokens[peek].t : T::Eof;
                if (nextT == T::Question || (nextT == T::Colon && ternaryDepth > 0)) {
                    ++pos;
                    continue;
                }
                break;
            }
            if (tt == T::Newline) {
                ++pos;
                continue;
            }
            if (tt == T::LParen || tt == T::LBrack || tt == T::LBrace)
                ++depth;
            else if ((tt == T::RParen || tt == T::RBrack || tt == T::RBrace) && depth > 0)
                --depth;
            else if (tt == T::Question && depth == 0)
                ++ternaryDepth;
            else if (tt == T::Colon && depth == 0 && ternaryDepth > 0)
                --ternaryDepth;
            stmt.tokens.push_back(tokens[pos++]);
        }
        if (!stmt.tokens.empty()) {
            stmt.end = pos < len ? tokens[pos].start : std::string::npos;
            stmts.push_back(std::move(stmt));
        }
    }
    return stmts;
}

// ── expressions.ts (Pratt parser) ──

namespace {

constexpr int kTernary = 1, kOr = 2, kAnd = 3, kEq = 4, kCmp = 5, kAdd = 6, kMul = 7, kUnary = 8, kMember = 9;

class ExprParser {
public:
    explicit ExprParser(const std::vector<Token>& t) : toks_(t) {}

    AstPtr run() { return parseExpr(0, 0); }

private:
    const std::vector<Token>& toks_;
    std::size_t pos_ = 0;
    static inline const Token kEof{T::Eof, {}, 0, std::string::npos};
    static constexpr int kMaxDepth = 2000;

    const Token& cur() const { return pos_ < toks_.size() ? toks_[pos_] : kEof; }
    const Token& at(std::size_t p) const { return p < toks_.size() ? toks_[p] : kEof; }
    const Token& adv() {
        const Token& t = cur();
        ++pos_;
        return t;
    }
    void eat(T k) {
        if (cur().t == k) ++pos_;
    }

    static int infixPrec(const Token& t) {
        switch (t.t) {
            case T::Question:
                return kTernary;
            case T::Or:
                return kOr;
            case T::And:
                return kAnd;
            case T::EqEq:
            case T::NotEq:
                return kEq;
            case T::Greater:
            case T::Less:
            case T::GreaterEq:
            case T::LessEq:
                return kCmp;
            case T::Plus:
            case T::Minus:
                return kAdd;
            case T::Star:
            case T::Slash:
            case T::Percent:
                return kMul;
            case T::Dot:
            case T::LBrack:
                return kMember;
            default:
                return 0;
        }
    }

    AstPtr parseExpr(int minPrec, int depth) {
        if (depth > kMaxDepth) {
            // Stack guard for adversarial input: consume the rest as null.
            pos_ = toks_.size();
            return Ast::null();
        }
        AstPtr left = parsePrefix(depth + 1);
        while (infixPrec(cur()) > minPrec) left = parseInfix(left, depth + 1);
        return left;
    }

    static AstPtr bin(const char* op, AstPtr l, AstPtr r) {
        auto a = std::make_shared<Ast>();
        a->k = AstKind::BinOp;
        a->op = op;
        a->a = std::move(l);
        a->b = std::move(r);
        return a;
    }

    AstPtr parsePrefix(int depth) {
        const Token& tok = cur();
        switch (tok.t) {
            case T::Str:
                adv();
                return Ast::string(tok.s);
            case T::Num:
                adv();
                return Ast::number(tok.n);
            case T::True:
                adv();
                return Ast::boolean_(true);
            case T::False:
                adv();
                return Ast::boolean_(false);
            case T::Null:
                adv();
                return Ast::null();
            case T::LBrack:
                return parseArr(depth);
            case T::LBrace:
                return parseObj(depth);
            case T::StateVar: {
                const std::string name = tok.s;
                adv();
                if (cur().t == T::Equals) {
                    adv();
                    auto a = std::make_shared<Ast>();
                    a->k = AstKind::Assign;
                    a->name = name;
                    a->a = parseExpr(0, depth);
                    return a;
                }
                auto a = std::make_shared<Ast>();
                a->k = AstKind::StateRef;
                a->name = name;
                return a;
            }
            case T::Type: {
                if (at(pos_ + 1).t == T::LParen && (!isBuiltinName(tok.s) || tok.s == "Action"))
                    return parseComp(depth);
                auto a = std::make_shared<Ast>();
                a->k = AstKind::Ref;
                a->name = tok.s;
                adv();
                return a;
            }
            case T::BuiltinCall: {
                if (at(pos_ + 1).t == T::LParen) {
                    auto call = parseCompMut(depth);
                    if (!isBuiltinName(call->name)) call->fn = true;
                    return call;
                }
                auto a = std::make_shared<Ast>();
                a->k = AstKind::Ref;
                a->name = tok.s;
                adv();
                return a;
            }
            case T::Ident: {
                auto a = std::make_shared<Ast>();
                a->k = AstKind::Ref;
                a->name = tok.s;
                adv();
                return a;
            }
            case T::Not:
            case T::Minus: {
                const char* op = tok.t == T::Not ? "!" : "-";
                adv();
                auto a = std::make_shared<Ast>();
                a->k = AstKind::UnaryOp;
                a->op = op;
                a->a = parseExpr(kUnary, depth);
                return a;
            }
            case T::LParen: {
                adv();
                AstPtr inner = parseExpr(0, depth);
                eat(T::RParen);
                return inner;
            }
            default:
                adv();
                return Ast::null();
        }
    }

    AstPtr parseInfix(AstPtr left, int depth) {
        const Token& tok = cur();
        switch (tok.t) {
            case T::Plus:
                adv();
                return bin("+", left, parseExpr(kAdd, depth));
            case T::Minus:
                adv();
                return bin("-", left, parseExpr(kAdd, depth));
            case T::Star:
                adv();
                return bin("*", left, parseExpr(kMul, depth));
            case T::Slash:
                adv();
                return bin("/", left, parseExpr(kMul, depth));
            case T::Percent:
                adv();
                return bin("%", left, parseExpr(kMul, depth));
            case T::EqEq:
                adv();
                return bin("==", left, parseExpr(kEq, depth));
            case T::NotEq:
                adv();
                return bin("!=", left, parseExpr(kEq, depth));
            case T::Greater:
                adv();
                return bin(">", left, parseExpr(kCmp, depth));
            case T::Less:
                adv();
                return bin("<", left, parseExpr(kCmp, depth));
            case T::GreaterEq:
                adv();
                return bin(">=", left, parseExpr(kCmp, depth));
            case T::LessEq:
                adv();
                return bin("<=", left, parseExpr(kCmp, depth));
            case T::And:
                adv();
                return bin("&&", left, parseExpr(kAnd, depth));
            case T::Or:
                adv();
                return bin("||", left, parseExpr(kOr, depth));
            case T::Question: {
                adv();
                auto a = std::make_shared<Ast>();
                a->k = AstKind::Ternary;
                a->a = std::move(left);
                a->b = parseExpr(0, depth);
                eat(T::Colon);
                a->c = parseExpr(0, depth);
                return a;
            }
            case T::Dot: {
                adv();
                const Token& f = cur();
                std::string field;
                if (f.t == T::Ident || f.t == T::Type || f.t == T::Str)
                    field = f.s;
                else if (f.t == T::Num)
                    field = js::numberToString(f.n);
                else if (f.t == T::StateVar)
                    field = f.s.substr(1);
                else
                    field = "?";
                adv();
                auto a = std::make_shared<Ast>();
                a->k = AstKind::Member;
                a->a = std::move(left);
                a->str = std::move(field);
                return a;
            }
            case T::LBrack: {
                adv();
                auto a = std::make_shared<Ast>();
                a->k = AstKind::Index;
                a->a = std::move(left);
                a->b = parseExpr(0, depth);
                eat(T::RBrack);
                return a;
            }
            default:
                return left;
        }
    }

    AstMut parseCompMut(int depth) {
        auto a = std::make_shared<Ast>();
        a->k = AstKind::Comp;
        a->name = cur().s;
        adv();
        eat(T::LParen);
        while (cur().t != T::RParen && cur().t != T::Eof) {
            a->args.push_back(parseExpr(0, depth));
            if (cur().t == T::Comma) adv();
        }
        eat(T::RParen);
        return a;
    }
    AstPtr parseComp(int depth) { return parseCompMut(depth); }

    AstPtr parseArr(int depth) {
        adv();
        auto a = std::make_shared<Ast>();
        a->k = AstKind::Arr;
        while (cur().t != T::RBrack && cur().t != T::Eof) {
            a->args.push_back(parseExpr(0, depth));
            if (cur().t == T::Comma) adv();
        }
        eat(T::RBrack);
        return a;
    }

    AstPtr parseObj(int depth) {
        adv();
        auto a = std::make_shared<Ast>();
        a->k = AstKind::Obj;
        while (cur().t != T::RBrace && cur().t != T::Eof) {
            const Token& kt = cur();
            std::string key;
            if (kt.t == T::Ident || kt.t == T::Str || kt.t == T::Type)
                key = kt.s;
            else if (kt.t == T::Num)
                key = js::numberToString(kt.n);
            else if (kt.t == T::StateVar)
                key = kt.s.substr(1);
            else
                key = "?";
            adv();
            eat(T::Colon);
            a->entries.emplace_back(std::move(key), parseExpr(0, depth));
            if (cur().t == T::Comma) adv();
        }
        eat(T::RBrace);
        return a;
    }
};

}  // namespace

AstPtr parseExpression(const std::vector<Token>& tokens) {
    return ExprParser(tokens).run();
}

}  // namespace openui::detail

// SPDX-License-Identifier: MIT
#include "openui/qt/util.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QSet>

void OpenUIClipboard::copy(const QString& text) const {
    if (auto* cb = QGuiApplication::clipboard()) cb->setText(text);
}

namespace {

const QSet<QString>& keywords() {
    static const QSet<QString> k = {
        // C-family, JS/TS, Java, C#, Go, Rust, Swift, Kotlin
        "abstract", "as", "async", "await", "break", "case", "catch", "class", "const", "continue", "default", "defer",
        "delete", "do", "else", "enum", "export", "extends", "final", "finally", "fn", "for", "from", "func",
        "function", "go", "if", "impl", "implements", "import", "in", "instanceof", "interface", "let", "match", "mod",
        "module", "mut", "namespace", "new", "of", "override", "package", "private", "protected", "pub", "public",
        "return", "static", "struct", "super", "switch", "this", "throw", "throws", "trait", "try", "type", "typeof",
        "use", "using", "var", "virtual", "void", "where", "while", "with", "yield", "val", "when", "fun", "object",
        "self", "Self", "template", "typename", "auto", "constexpr", "noexcept", "include", "define", "operator",
        "inline", "unsafe", "loop", "pass",
        // Python, Ruby, shell
        "and", "def", "del", "elif", "except", "global", "is", "lambda", "nonlocal", "not", "or", "raise", "end",
        "then", "fi", "esac", "done", "echo", "export", "local", "unless", "begin", "rescue", "ensure", "require",
        // SQL
        "select", "insert", "update", "into", "values", "where", "join", "left", "right", "inner", "outer", "on",
        "group", "by", "order", "having", "limit", "offset", "create", "table", "drop", "alter", "index", "union",
        "distinct", "count", "sum", "avg", "min", "max", "between", "like", "set", "SELECT", "INSERT", "UPDATE",
        "DELETE", "INTO", "VALUES", "FROM", "WHERE", "JOIN", "LEFT", "RIGHT", "INNER", "OUTER", "ON", "GROUP", "BY",
        "ORDER", "HAVING", "LIMIT", "OFFSET", "CREATE", "TABLE", "DROP", "ALTER", "INDEX", "UNION", "DISTINCT", "AND",
        "OR", "NOT", "AS", "IN", "IS", "NULL", "BETWEEN", "LIKE", "SET", "COUNT", "SUM", "AVG", "MIN", "MAX"};
    return k;
}
const QSet<QString>& literals() {
    static const QSet<QString> k = {"true",  "false", "null", "undefined", "None",   "True",
                                    "False", "nil",   "NaN",  "Infinity",  "nullptr"};
    return k;
}
const QSet<QString>& types() {
    static const QSet<QString> k = {
        "int",  "float", "double",   "char",   "bool",    "boolean", "string", "number", "any",  "unknown", "never",
        "long", "short", "unsigned", "signed", "byte",    "u8",      "u16",    "u32",    "u64",  "i8",      "i16",
        "i32",  "i64",   "f32",      "f64",    "usize",   "isize",   "str",    "String", "Vec",  "Option",  "Result",
        "List", "Map",   "Set",      "Array",  "Promise", "Object",  "Record", "dict",   "list", "tuple",   "size_t"};
    return k;
}

struct Palette {
    const char *fg, *comment, *string, *number, *keyword, *literal, *type, *function;
};
constexpr Palette kDark{"#D4D4D4", "#6A9955", "#CE9178", "#B5CEA8", "#569CD6", "#569CD6", "#4EC9B0", "#DCDCAA"};
constexpr Palette kLight{"#383A42", "#A0A1A7", "#50A14F", "#986801", "#A626A4", "#986801", "#C18401", "#4078F2"};

QString span(const QString& text, const char* color) {
    return QStringLiteral("<span style=\"color:%1\">%2</span>").arg(QLatin1String(color), text.toHtmlEscaped());
}

}  // namespace

QString OpenUISyntaxHighlight::html(const QString& code, const QString& language, bool light) const {
    const Palette& p = light ? kLight : kDark;
    const QString lang = language.toLower();
    const bool hashComments = lang == "python" || lang == "py" || lang == "ruby" || lang == "rb" || lang == "bash" ||
                              lang == "sh" || lang == "shell" || lang == "zsh" || lang == "yaml" || lang == "yml" ||
                              lang == "toml" || lang == "r" || lang == "perl" || lang == "dockerfile" || lang == "make";
    const bool sqlComments = lang == "sql" || lang == "lua" || lang == "haskell";
    QString out;
    const qsizetype n = code.size();
    qsizetype i = 0;
    while (i < n) {
        const QChar c = code[i];
        // comments
        if ((c == '/' && i + 1 < n && code[i + 1] == '/') || (hashComments && c == '#') ||
            (sqlComments && c == '-' && i + 1 < n && code[i + 1] == '-')) {
            qsizetype e = code.indexOf('\n', i);
            if (e < 0) e = n;
            out += span(code.mid(i, e - i), p.comment);
            i = e;
            continue;
        }
        if (c == '/' && i + 1 < n && code[i + 1] == '*') {
            qsizetype e = code.indexOf(QStringLiteral("*/"), i + 2);
            e = e < 0 ? n : e + 2;
            out += span(code.mid(i, e - i), p.comment);
            i = e;
            continue;
        }
        // strings
        if (c == '"' || c == '\'' || c == '`') {
            qsizetype e = i + 1;
            while (e < n && code[e] != c) {
                if (code[e] == '\\') ++e;
                ++e;
            }
            e = std::min(e + 1, n);
            out += span(code.mid(i, e - i), p.string);
            i = e;
            continue;
        }
        // numbers
        if (c.isDigit() && (i == 0 || !(code[i - 1].isLetterOrNumber() || code[i - 1] == '_'))) {
            qsizetype e = i;
            while (e < n && (code[e].isLetterOrNumber() || code[e] == '.' || code[e] == '_')) ++e;
            out += span(code.mid(i, e - i), p.number);
            i = e;
            continue;
        }
        // words
        if (c.isLetter() || c == '_' || c == '$' || c == '@') {
            qsizetype e = i + 1;
            while (e < n && (code[e].isLetterOrNumber() || code[e] == '_' || code[e] == '$')) ++e;
            const QString w = code.mid(i, e - i);
            qsizetype k = e;
            while (k < n && code[k] == ' ') ++k;
            if (keywords().contains(w))
                out += span(w, p.keyword);
            else if (literals().contains(w))
                out += span(w, p.literal);
            else if (types().contains(w) || (w[0].isUpper() && w.size() > 1))
                out += span(w, p.type);
            else if (k < n && code[k] == '(')
                out += span(w, p.function);
            else
                out += w.toHtmlEscaped();
            i = e;
            continue;
        }
        out += QString(c).toHtmlEscaped();
        ++i;
    }
    return QStringLiteral("<pre style=\"margin:0; white-space:pre; color:%1\">%2</pre>").arg(QLatin1String(p.fg), out);
}

// SPDX-License-Identifier: MIT
// A port of react-ui components/_shared/icons/{dynamicIconImports,iconNames,categoryFallbacks}.ts.
#include "openui/qt/icons.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <algorithm>

OpenUIIcons::OpenUIIcons(QObject* parent) : QObject(parent) {}

namespace {

/// getArrayPermutations: every ordering of the words.
void permutations(QStringList words, QStringList& out) {
    std::sort(words.begin(), words.end());
    do {
        out << words.join(QLatin1Char('-'));
    } while (std::next_permutation(words.begin(), words.end()));
}

}  // namespace

void OpenUIIcons::load() const {
    if (loaded_) return;
    loaded_ = true;
    QFile f(QStringLiteral(":/qt/qml/OpenUI/library/lucide.json"));
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning("openui: icon catalog missing");
        return;
    }
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonObject icons = root.value(QStringLiteral("icons")).toObject();
    const QJsonObject drawings = root.value(QStringLiteral("drawings")).toObject();
    for (auto it = drawings.begin(); it != drawings.end(); ++it) {
        QStringList parts;
        for (const auto& p : it.value().toArray()) parts << p.toString();
        drawings_.insert(it.key(), parts.join(QLatin1Char(' ')));
    }
    for (auto it = icons.begin(); it != icons.end(); ++it) {
        const QString drawing = it.value().toString();
        exact_.insert(it.key(), drawing);
        const QStringList words = it.key().split(QLatin1Char('-'), Qt::SkipEmptyParts);
        if (words.size() > 7) continue;  // 8! aliases would be wasted on names nobody permutes
        QStringList perms;
        permutations(words, perms);
        for (const auto& p : perms) fuzzy_.insert(p, drawing);
    }
}

QStringList OpenUIIcons::kebabCandidates(const QString& name) {
    QString base = name.trimmed();
    base.replace(QRegularExpression(QStringLiteral("[\\s_]+")), QStringLiteral("-"));
    base.replace(QRegularExpression(QStringLiteral("([A-Z]+)([A-Z][a-z])")), QStringLiteral("\\1-\\2"));
    base.replace(QRegularExpression(QStringLiteral("([a-z0-9])([A-Z])")), QStringLiteral("\\1-\\2"));
    base.replace(QRegularExpression(QStringLiteral("([A-Za-z])(\\d)")), QStringLiteral("\\1-\\2"));
    base = base.toLower();
    QString digitSplit = base;
    digitSplit.replace(QRegularExpression(QStringLiteral("(\\d)(?=\\d)")), QStringLiteral("\\1-"));
    QString compact = base;
    compact.replace(QRegularExpression(QStringLiteral("(\\d)x-(\\d)")), QStringLiteral("\\1x\\2"));
    QString split = base;
    split.replace(QRegularExpression(QStringLiteral("(\\d)x-(\\d)")), QStringLiteral("\\1-x-\\2"));
    QStringList out;
    for (const auto& c : {base, digitSplit, compact, split})
        if (!out.contains(c)) out << c;
    return out;
}

QString OpenUIIcons::resolve(const QString& name) const {
    load();
    // Exact keys win over permutation aliases (react-ui overlays the raw catalog last).
    auto lookup = [this](const QString& n) -> QString {
        auto e = exact_.constFind(n);
        if (e != exact_.constEnd()) return n;
        auto f = fuzzy_.constFind(n);
        return f != fuzzy_.constEnd() ? n : QString();
    };
    const QStringList kebab = kebabCandidates(name);
    for (const QString& c : QStringList{name} + kebab)
        if (!lookup(c).isEmpty()) return c;
    // Longest prefix of the words: "chart-bar-big-extra" → "chart-bar-big" → ...
    const QStringList parts = (kebab.isEmpty() ? name : kebab.first()).split(QLatin1Char('-'));
    for (qsizetype n = parts.size(); n >= 1; --n) {
        const QString v = parts.mid(0, n).join(QLatin1Char('-'));
        if (!lookup(v).isEmpty()) return v;
    }
    return {};
}

QString OpenUIIcons::fallbackName(const QString& category) {
    static const QHash<QString, QString> table = {{"accessibility", "accessibility"},
                                                  {"account", "user"},
                                                  {"animals", "cat"},
                                                  {"arrows", "arrow-right"},
                                                  {"brands", "box"},
                                                  {"buildings", "building"},
                                                  {"charts", "chart-line"},
                                                  {"communication", "message-square"},
                                                  {"connectivity", "wifi"},
                                                  {"cursors", "mouse-pointer"},
                                                  {"design", "palette"},
                                                  {"development", "code"},
                                                  {"devices", "smartphone"},
                                                  {"emoji", "smile"},
                                                  {"files", "file"},
                                                  {"finance", "dollar-sign"},
                                                  {"food-beverage", "cooking-pot"},
                                                  {"gaming", "gamepad"},
                                                  {"home", "house"},
                                                  {"layout", "layout"},
                                                  {"mail", "mail"},
                                                  {"math", "calculator"},
                                                  {"medical", "heart-pulse"},
                                                  {"multimedia", "music"},
                                                  {"nature", "tree-pine"},
                                                  {"navigation", "map-pin"},
                                                  {"notifications", "bell"},
                                                  {"people", "users"},
                                                  {"photography", "camera"},
                                                  {"science", "microscope"},
                                                  {"seasons", "sun"},
                                                  {"security", "shield"},
                                                  {"shapes", "circle"},
                                                  {"shopping", "shopping-cart"},
                                                  {"social", "share-2"},
                                                  {"sports", "trophy"},
                                                  {"sustainability", "leaf"},
                                                  {"text", "type"},
                                                  {"time", "clock"},
                                                  {"tools", "wrench"},
                                                  {"transportation", "car"},
                                                  {"travel", "plane"},
                                                  {"weather", "cloud"}};
    return table.value(category.trimmed().toLower(), QStringLiteral("circle-dot"));
}

QString OpenUIIcons::path(const QString& name, const QString& category) const {
    load();
    QString resolved = name.isEmpty() ? QString() : resolve(name);
    if (resolved.isEmpty()) resolved = fallbackName(category);
    QString drawing = exact_.value(resolved);
    if (drawing.isEmpty()) drawing = fuzzy_.value(resolved);
    if (drawing.isEmpty()) drawing = exact_.value(QStringLiteral("circle-dot"));
    return drawings_.value(drawing);
}

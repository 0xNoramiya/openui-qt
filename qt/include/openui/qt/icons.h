// SPDX-License-Identifier: MIT
// Lucide icons by name, resolved like react-ui's IconWrapper: exact key, PascalCase/camelCase
// kebab candidates, word-order permutations, the longest matching prefix, then the category
// fallback, then "circle-dot".
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QHash>
#include <QObject>
#include <QStringList>

class OpenUIIcons : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Icons)
    QML_SINGLETON

public:
    explicit OpenUIIcons(QObject* parent = nullptr);
    /// The icon name `name` resolves to, or "" when it does not resolve.
    Q_INVOKABLE QString resolve(const QString& name) const;
    /// SVG path data (24×24, stroke 2) for `name`, falling back to `category`'s icon, then circle-dot.
    Q_INVOKABLE QString path(const QString& name, const QString& category = QString()) const;
    Q_INVOKABLE bool has(const QString& name) const { return !resolve(name).isEmpty(); }
    /// The category → icon table.
    static QString fallbackName(const QString& category);
    static QStringList kebabCandidates(const QString& name);

private:
    void load() const;
    mutable bool loaded_ = false;
    mutable QHash<QString, QString> exact_;     // name → drawing
    mutable QHash<QString, QString> fuzzy_;     // permutation alias → drawing
    mutable QHash<QString, QString> drawings_;  // drawing → path data
};

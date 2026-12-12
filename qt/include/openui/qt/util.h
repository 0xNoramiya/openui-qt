// SPDX-License-Identifier: MIT
// Small QML helpers for the components: the clipboard and code highlighting.
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QObject>
#include <QString>

class OpenUIClipboard : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Clipboard)
    QML_SINGLETON

public:
    using QObject::QObject;
    Q_INVOKABLE void copy(const QString& text) const;
};

/// A small tokenizing highlighter (comments, strings, numbers, keywords, types, functions) with
/// VS Code Dark+ colours, for CodeBlock. Not a full grammar per language.
class OpenUISyntaxHighlight : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SyntaxHighlight)
    QML_SINGLETON

public:
    using QObject::QObject;
    /// Rich text (`<pre>` HTML) for `code` in `language`; `light` picks One Light colours.
    Q_INVOKABLE QString html(const QString& code, const QString& language, bool light = false) const;
};

// SPDX-License-Identifier: MIT
// For --check: counts the warnings QML logs. QQmlEngine::warnings misses some of them (ListModel's
// role type check, for one, which Qt logs with a plain qWarning), so this counts what reaches the
// message handler instead: messages in the "qml" and "js" categories (console.warn and friends)
// and messages in QQmlError's form, "<url>[:line[:column]]: text" or "<Unknown File>: text".
// Notices about the environment (a C locale, a software rasterizer, a font alias lookup) are not
// QML warnings and are not counted. Every message is still printed by the handler installed before.
#pragma once

#include <QRegularExpression>
#include <QString>
#include <QtGlobal>
#include <atomic>
#include <cstring>

inline std::atomic<int>& openuiWarningCount() {
    static std::atomic<int> count{0};
    return count;
}

inline bool openuiIsQmlWarning(const QMessageLogContext& context, const QString& message) {
    if (context.category && (std::strcmp(context.category, "qml") == 0 || std::strcmp(context.category, "js") == 0))
        return true;
    static const QRegularExpression qmlError(
        QStringLiteral(R"(^(<Unknown File>|[a-z][a-z0-9+.-]*:[^\s]*?(:\d+){0,2}): )"));
    return qmlError.match(message).hasMatch();
}

inline void openuiCountWarnings() {
    static QtMessageHandler previous = nullptr;
    previous = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext& context, const QString& message) {
        if ((type == QtWarningMsg || type == QtCriticalMsg) && openuiIsQmlWarning(context, message))
            ++openuiWarningCount();
        if (previous) previous(type, context, message);
    });
}

// SPDX-License-Identifier: MIT
// For --check: counts every warning and critical message the process logs. QQmlEngine::warnings
// misses some QML runtime warnings (ListModel's role type check, for one), which Qt logs with a
// plain qWarning. Messages are still printed by the handler installed before.
#pragma once

#include <QtGlobal>
#include <atomic>

inline std::atomic<int>& openuiWarningCount() {
    static std::atomic<int> count{0};
    return count;
}

inline void openuiCountWarnings() {
    static QtMessageHandler previous = nullptr;
    previous = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext& context, const QString& message) {
        if (type == QtWarningMsg || type == QtCriticalMsg) ++openuiWarningCount();
        if (previous) previous(type, context, message);
    });
}

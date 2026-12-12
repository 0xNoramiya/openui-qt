// SPDX-License-Identifier: MIT
// For docs and CI: OPENUI_SCREENSHOT=out.png [OPENUI_SCREENSHOT_DELAY=ms] saves the first window
// after the delay and quits.
#pragma once

#include <QGuiApplication>
#include <QQuickWindow>
#include <QTimer>
#include <QWindow>

inline void openuiScreenshotOnRequest() {
    const QString path = qEnvironmentVariable("OPENUI_SCREENSHOT");
    if (path.isEmpty()) return;
    const int delay = qEnvironmentVariableIntValue("OPENUI_SCREENSHOT_DELAY");
    QTimer::singleShot(delay > 0 ? delay : 2500, qApp, [path] {
        for (QWindow* w : QGuiApplication::topLevelWindows())
            if (auto* q = qobject_cast<QQuickWindow*>(w)) {
                q->grabWindow().save(path);
                break;
            }
        QCoreApplication::quit();
    });
}

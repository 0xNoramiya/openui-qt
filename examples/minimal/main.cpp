// SPDX-License-Identifier: MIT
#include <QtQml/qqmlextensionplugin.h>
#include <QGuiApplication>
#include <QQmlApplicationEngine>

#include "../common/screenshot.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
        Qt::QueuedConnection);
    engine.loadFromModule("Minimal", "Main");
    openuiScreenshotOnRequest();
    return app.exec();
}

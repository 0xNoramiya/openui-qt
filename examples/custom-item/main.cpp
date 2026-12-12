// SPDX-License-Identifier: MIT
// A C++ QQuickItem (ImageViewport, drawn with the scene graph) as an OpenUI component.
//
//   openui-custom-item [--print-prompt]
//
// The response streams in a few characters at a time; the viewport is created once and kept.
// Drag across it, or press the buttons: both change the same $zoom and $brightness.
#include <QtQml/qqmlextensionplugin.h>
#include <QGuiApplication>
#include <QQmlApplicationEngine>

#include <cstdio>
#include "../common/screenshot.h"
#include "demo_program.h"
#include "imageviewport.h"
#include "openui/qt/library.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)
Q_IMPORT_QML_PLUGIN(CustomItemPlugin)

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    auto* library = new OpenUILibrary(&app);
    library->setBase(engine.singletonInstance<OpenUILibrary*>("OpenUI", "DefaultLibrary"));
    ImageViewport::addTo(*library);

    if (app.arguments().contains("--print-prompt")) {
        std::printf("%s\n", qPrintable(library->systemPrompt()));
        return 0;
    }
    engine.setInitialProperties(
        {{"library", QVariant::fromValue<QObject*>(library)}, {"program", QString::fromUtf8(kImageViewportProgram)}});
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
        Qt::QueuedConnection);
    engine.loadFromModule("CustomItemApp", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    openuiScreenshotOnRequest();
    return app.exec();
}

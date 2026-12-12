// SPDX-License-Identifier: MIT
// openui-chat: a chat app whose assistant replies are native Qt Quick UI.
//
//   OPENUI_API_KEY=... [OPENUI_BASE_URL=...] [OPENUI_MODEL=...] openui-chat [--record DIR]
//
// --record DIR saves every reply as a .jsonl stream with its real timing, for openui-replay and
// demo/side-by-side. Corrections (edit-mode patches) are not saved: they only make sense on top
// of the reply they fix.
//
// Defaults to OpenUI Cloud (https://api.thesys.dev/v1, google/gemini-3.6-flash-free); any
// OpenAI-compatible endpoint works. THESYS_API_KEY is read when OPENUI_API_KEY is unset.
#include <QtQml/qqmlextensionplugin.h>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>

#include "../common/screenshot.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QCommandLineParser p;
    p.addHelpOption();
    p.addOption({"record", "Save each reply as a .jsonl stream in this directory.", "dir"});
    p.process(app);
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"recordDir", p.value("record")}});
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
        Qt::QueuedConnection);
    engine.loadFromModule("Chat", "Main");
    openuiScreenshotOnRequest();
    return app.exec();
}

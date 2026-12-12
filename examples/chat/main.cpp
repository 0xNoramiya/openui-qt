// SPDX-License-Identifier: MIT
// openui-chat: a chat app whose assistant replies are native Qt Quick UI.
//
//   OPENUI_API_KEY=... [OPENUI_BASE_URL=...] [OPENUI_MODEL=...] openui-chat [--record DIR] [--check]
//
// --record DIR saves every reply as a .jsonl stream with its real timing, for openui-replay and
// demo/side-by-side. Corrections (edit-mode patches) are not saved: they only make sense on top
// of the reply they fix.
//
// --check is a smoke test that sends nothing: it loads the UI, reports the TLS library Qt found,
// and exits. The status is 0 when the UI loaded without QML warnings and HTTPS is available; 5
// for QML warnings, 6 when there is no TLS (Qt loads OpenSSL at run time on Linux, so a missing
// libssl shows only here or on the first request).
//
// Defaults to OpenUI Cloud (https://api.thesys.dev/v1, google/gemini-3.6-flash-free); any
// OpenAI-compatible endpoint works. THESYS_API_KEY is read when OPENUI_API_KEY is unset.
#include <QtQml/qqmlextensionplugin.h>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlError>
#include <QTimer>
#if QT_CONFIG(ssl)
#include <QSslSocket>
#endif

#include "../common/screenshot.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QCommandLineParser p;
    p.addHelpOption();
    p.addOption({"record", "Save each reply as a .jsonl stream in this directory.", "dir"});
    p.addOption({"check", "Load the UI, report the TLS library and exit: non-zero on QML warnings or no HTTPS."});
    p.process(app);
    QQmlApplicationEngine engine;
    int qmlWarnings = 0;
    QObject::connect(&engine, &QQmlEngine::warnings, &app,
                     [&qmlWarnings](const QList<QQmlError>& w) { qmlWarnings += static_cast<int>(w.size()); });
    engine.setInitialProperties({{"recordDir", p.value("record")}});
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
        Qt::QueuedConnection);
    engine.loadFromModule("Chat", "Main");
    openuiScreenshotOnRequest();
    if (p.isSet("check")) {
        // After the first frames, so warnings from the window's first layout are counted.
        QTimer::singleShot(1000, &app, [&qmlWarnings] {
#if QT_CONFIG(ssl)
            const bool tls = QSslSocket::supportsSsl();
            qInfo("openui-chat: TLS %s: %s", qPrintable(QSslSocket::activeBackend()),
                  tls ? qPrintable(QSslSocket::sslLibraryVersionString()) : "unavailable");
#else
            const bool tls = false;
            qInfo("openui-chat: TLS: Qt was built without it");
#endif
            if (qmlWarnings > 0) qWarning("openui-chat: %d QML warning(s)", qmlWarnings);
            QCoreApplication::exit(qmlWarnings > 0 ? 5 : tls ? 0 : 6);
        });
    }
    return app.exec();
}

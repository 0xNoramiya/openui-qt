// SPDX-License-Identifier: MIT
// openui-chat: a chat app whose assistant replies are native Qt Quick UI.
//
//   OPENUI_API_KEY=... [OPENUI_BASE_URL=...] [OPENUI_MODEL=...] openui-chat [--record DIR]
//                                                       [--send TEXT [--quit-after-reply]] [--check]
//
// --record DIR saves every reply as a .jsonl stream with its real timing, for openui-replay and
// demo/side-by-side. Corrections (edit-mode patches) are not saved: they only make sense on top
// of the reply they fix.
//
// --send TEXT sends TEXT as the first message, as if typed. With --quit-after-reply the app exits
// once that reply has rendered: 0 when it has no errors (and, with --record, was saved), 3 when it
// has render errors, 5 for QML warnings, 1 when the request failed, 2 without a key. Together they
// record a reply without anyone at the keyboard.
//
// --check is a smoke test that sends nothing: it loads the UI, reports the TLS library Qt found,
// and exits. The status is 0 when QML logged no warnings and HTTPS is available; 5 for QML
// warnings (examples/common/warnings.h), 6 when there is no TLS (Qt loads OpenSSL at run time on
// Linux, so a missing libssl shows only here or on the first request).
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
#include "../common/warnings.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)

int main(int argc, char* argv[]) {
    openuiCountWarnings();
    QGuiApplication app(argc, argv);
    QCommandLineParser p;
    p.addHelpOption();
    p.addOption({"record", "Save each reply as a .jsonl stream in this directory.", "dir"});
    p.addOption({"check", "Load the UI, report the TLS library and exit: non-zero on QML warnings or no HTTPS."});
    p.addOption({"send", "Send this as the first message.", "text"});
    p.addOption({"quit-after-reply",
                 "With --send: exit once the reply has rendered (0 clean, 3 render errors, 5 QML warnings, 1 failed, "
                 "2 no key)."});
    p.process(app);
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"recordDir", p.value("record")},
                                 {"firstMessage", p.value("send")},
                                 {"quitAfterReply", p.isSet("send") && p.isSet("quit-after-reply")}});
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
        Qt::QueuedConnection);
    engine.loadFromModule("Chat", "Main");
    openuiScreenshotOnRequest();
    if (p.isSet("check")) {
        // After the first frames, so warnings from the window's first layout are counted.
        QTimer::singleShot(1000, &app, [] {
#if QT_CONFIG(ssl)
            const bool tls = QSslSocket::supportsSsl();
            qInfo("openui-chat: TLS %s: %s", qPrintable(QSslSocket::activeBackend()),
                  tls ? qPrintable(QSslSocket::sslLibraryVersionString()) : "unavailable");
#else
            const bool tls = false;
            qInfo("openui-chat: TLS: Qt was built without it");
#endif
            const int warnings = openuiWarningCount();
            if (warnings > 0) qInfo("openui-chat: %d QML warning(s)", warnings);
            QCoreApplication::exit(warnings > 0 ? 5 : tls ? 0 : 6);
        });
    }
    const int status = app.exec();
    if (const int warnings = openuiWarningCount();
        p.isSet("quit-after-reply") && (status == 0 || status == 3) && warnings > 0) {
        qInfo("openui-chat: %d QML warning(s)", warnings);
        return 5;
    }
    return status;
}

// SPDX-License-Identifier: MIT
// openui-replay: play an OpenUI Lang stream into a Renderer, with the raw source beside it.
//
//   openui-replay [FILE...] [--speed 1.0] [--theme light|dark] [--library default|chat]
//                 [--ui-only] [--frames DIR] [--quit-at-end [--check]]
//                 [--capture DIR [--fps 60] [--type TEXT --type-into FIELD [--type-at S] [--focus-at S]]]
//
// A stream is either a program (.oui: played at ~60 tokens/s) or a recording (.jsonl: one
// {"t": ms, "text": "chunk"} per line, played with its own timing; a line without "text" is
// metadata, and its "library" picks the component library, as openui-chat --record writes).
// Without files, the bundled streams are listed.
//
//   --library    the library for streams that don't name one
//   --ui-only    only the rendered UI, for screen recordings (R replays)
//   --frames     one PNG per frame, for GIFs
//   --capture    frame-exact capture of the first stream, for video: a virtual clock advances exactly
//                1/fps a frame, the stream and every QML animation move to that time, the frame
//                renders, and DIR/frame-NNNNN.png is saved; the run's speed doesn't matter. Then
//                DIR/capture.json: fps, frames, chunks and the frame each arrived on, components,
//                errors. QT_SCALE_FACTOR=2 captures at twice the size. Exits when done.
//   --type       with --capture: click into the Input or TextArea named by --type-into at
//                --focus-at seconds (default --type-at), once it exists, then type TEXT from
//                --type-at seconds, 12 characters a second, as key events. Fields are locked while
//                the stream plays, as in react-ui, so keys sent then are refused. capture.json
//                records each event, the field's final text, and whether focus, the cursor and
//                every item survived the rest of the stream.
//   --quit-at-end  exit after the first stream
//   --check      a smoke test, with --quit-at-end: the exit status is 0 when the stream rendered a
//                tree with no errors and QML logged no warnings; 3 for render errors, 4 for an
//                empty tree, 5 for QML warnings (examples/common/warnings.h). A crash ends the
//                process as usual.
#include <QtQml/qqmlextensionplugin.h>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlError>
#include <QQuickWindow>
#include <QStyleHints>

#include "../common/screenshot.h"
#include "../common/warnings.h"
#include "capture.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)

namespace {

/// A stream: {chunks: [{delay ms, text}], library: "" | "default" | "chat"}.
QVariantMap loadStream(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QString text = QString::fromUtf8(f.readAll());
    QVariantList chunks;
    QString library;
    if (path.endsWith(".jsonl")) {
        double last = 0;
        for (const QString& line : text.split('\n', Qt::SkipEmptyParts)) {
            const QJsonObject o = QJsonDocument::fromJson(line.toUtf8()).object();
            if (!o.contains("text")) {
                library = o.value("library").toString(library);
                continue;
            }
            const double t = o.value("t").toDouble(last);
            chunks << QVariantMap{{"delay", std::max(0.0, t - last)}, {"text", o.value("text").toString()}};
            last = t;
        }
        return {{"chunks", chunks}, {"library", library}};
    }
    // A plain program: ~4 characters per token, ~60 tokens per second, split at token-ish edges.
    int i = 0;
    while (i < text.size()) {
        int n = 2 + (i * 7919) % 6;  // deterministic jitter: 2–7 characters
        chunks << QVariantMap{{"delay", 16}, {"text", text.mid(i, n)}};
        i += n;
    }
    return {{"chunks", chunks}, {"library", library}};
}

}  // namespace

int main(int argc, char* argv[]) {
    openuiCountWarnings();
    // A capture renders on demand, on this thread: the threaded render loop paces itself.
    for (int i = 1; i < argc; ++i)
        if (qstrcmp(argv[i], "--capture") == 0) qputenv("QSG_RENDER_LOOP", "basic");
    QGuiApplication app(argc, argv);
    QCommandLineParser p;
    p.addHelpOption();
    p.addPositionalArgument("files", "Streams to play (.oui or .jsonl).");
    p.addOption({"speed", "Playback speed.", "x", "1"});
    p.addOption({"theme", "light, dark or system.", "theme", "system"});
    p.addOption({"library", "default or chat, for streams that don't name one.", "name", "default"});
    p.addOption({"frames", "Write PNG frames to this directory.", "dir"});
    p.addOption({"width", "Window width.", "px", "1200"});
    p.addOption({"height", "Window height.", "px", "800"});
    p.addOption({"quit-at-end", "Exit when the first stream ends."});
    p.addOption({"ui-only", "Show only the rendered UI, without the source and status pane."});
    p.addOption({"check", "With --quit-at-end: exit non-zero on render errors, an empty tree or QML warnings."});
    p.addOption({"capture", "Capture every frame of the first stream to this directory, from a virtual clock.", "dir"});
    p.addOption({"fps", "With --capture: frames per second.", "n", "60"});
    p.addOption({"type", "With --capture: text to type into the --type-into field.", "text"});
    p.addOption({"type-into", "With --capture: the name of the Input or TextArea to type into.", "name"});
    p.addOption({"type-at", "With --capture: when typing starts, in seconds.", "s", "0"});
    p.addOption({"focus-at", "With --capture: when to click into the field, in seconds (default --type-at).", "s"});
    p.process(app);

    const bool capture = p.isSet("capture");
    CaptureOptions captureOptions;
    if (capture) {
        bool ok = true;
        captureOptions.dir = p.value("capture");
        captureOptions.fps = p.value("fps").toInt(&ok);
        if (!ok || captureOptions.fps < 1 || captureOptions.fps > 240) {
            qWarning("openui-replay: --fps must be 1 to 240");
            return 2;
        }
        captureOptions.type = p.value("type");
        captureOptions.typeInto = p.value("type-into");
        if (captureOptions.type.isEmpty() != captureOptions.typeInto.isEmpty()) {
            qWarning("openui-replay: --type and --type-into go together");
            return 2;
        }
        captureOptions.typeAtMs = p.value("type-at").toDouble(&ok) * 1000;
        const double focusAt = p.isSet("focus-at") ? p.value("focus-at").toDouble(&ok) * 1000 : captureOptions.typeAtMs;
        if (!ok || captureOptions.typeAtMs < 0 || focusAt < 0) {
            qWarning("openui-replay: --type-at and --focus-at are seconds");
            return 2;
        }
        captureOptions.focusAtMs = focusAt;
        // The text cursor blinks on the wall clock; in a capture it stays on.
        QGuiApplication::styleHints()->setCursorFlashTime(0);
    } else if (p.isSet("type") || p.isSet("type-into")) {
        qWarning("openui-replay: --type needs --capture");
        return 2;
    }

    if (const QString lib = p.value("library"); lib != QLatin1String("default") && lib != QLatin1String("chat")) {
        qWarning("openui-replay: --library must be default or chat, not %s", qPrintable(lib));
        return 2;
    }
    QStringList files = p.positionalArguments();
    if (files.isEmpty())
        for (const QString& n : QDir(":/streams").entryList(QDir::Files, QDir::Name)) files << ":/streams/" + n;
    QVariantList streams;
    for (const QString& f : files) {
        QVariantMap stream = loadStream(f);
        if (stream.value("chunks").toList().isEmpty()) {
            qWarning("openui-replay: cannot read %s", qPrintable(f));
            continue;
        }
        if (stream.value("library").toString().isEmpty()) stream["library"] = p.value("library");
        stream["name"] = QFileInfo(f).fileName();
        streams << stream;
    }

    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"streams", streams},
                                 {"speed", p.value("speed").toDouble()},
                                 {"theme", p.value("theme")},
                                 {"framesDir", p.value("frames")},
                                 {"quitAtEnd", p.isSet("quit-at-end")},
                                 {"uiOnly", p.isSet("ui-only")},
                                 {"check", p.isSet("check")},
                                 {"captureMode", capture},
                                 {"width", p.value("width").toInt()},
                                 {"height", p.value("height").toInt()}});
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
        Qt::QueuedConnection);
    engine.loadFromModule("Replay", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    if (capture) {
        if (streams.isEmpty()) return 1;
        return runCapture(qobject_cast<QQuickWindow*>(engine.rootObjects().first()), captureOptions);
    }

    // Frame capture: grab after every rendered frame while playing.
    if (p.isSet("frames")) {
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QDir().mkpath(p.value("frames"));
        auto* counter = new int(0);
        QObject::connect(window, &QQuickWindow::frameSwapped, window, [window, counter, dir = p.value("frames")] {
            if (!window->property("playing").toBool() && !window->property("holdFrames").toBool()) return;
            window->grabWindow().save(
                QStringLiteral("%1/frame-%2.png").arg(dir).arg(++*counter, 5, 10, QLatin1Char('0')));
        });
    }
    openuiScreenshotOnRequest();
    const int status = app.exec();
    if (const int warnings = openuiWarningCount(); p.isSet("check") && status == 0 && warnings > 0) {
        qInfo("openui-replay: %d QML warning(s)", warnings);
        return 5;
    }
    return status;
}

// SPDX-License-Identifier: MIT
// openui-replay: play an OpenUI Lang stream into a Renderer, with the raw source beside it.
//
//   openui-replay [FILE...] [--speed 1.0] [--theme light|dark] [--frames DIR] [--quit-at-end]
//
// A stream is either a program (.oui: played at ~60 tokens/s) or a recording (.jsonl: one
// {"t": ms, "text": "chunk"} per line, played with its own timing). Without files, the bundled
// streams are listed. --frames writes one PNG per frame (for GIFs); --quit-at-end exits after the
// first stream.
#include <QtQml/qqmlextensionplugin.h>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

#include "../common/screenshot.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)

namespace {

/// A stream as chunks with delays: {delay ms, text}.
QVariantList loadStream(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QString text = QString::fromUtf8(f.readAll());
    QVariantList chunks;
    if (path.endsWith(".jsonl")) {
        double last = 0;
        for (const QString& line : text.split('\n', Qt::SkipEmptyParts)) {
            const QJsonObject o = QJsonDocument::fromJson(line.toUtf8()).object();
            const double t = o.value("t").toDouble(last);
            chunks << QVariantMap{{"delay", std::max(0.0, t - last)}, {"text", o.value("text").toString()}};
            last = t;
        }
        return chunks;
    }
    // A plain program: ~4 characters per token, ~60 tokens per second, split at token-ish edges.
    int i = 0;
    while (i < text.size()) {
        int n = 2 + (i * 7919) % 6;  // deterministic jitter: 2–7 characters
        chunks << QVariantMap{{"delay", 16}, {"text", text.mid(i, n)}};
        i += n;
    }
    return chunks;
}

}  // namespace

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QCommandLineParser p;
    p.addHelpOption();
    p.addPositionalArgument("files", "Streams to play (.oui or .jsonl).");
    p.addOption({"speed", "Playback speed.", "x", "1"});
    p.addOption({"theme", "light, dark or system.", "theme", "system"});
    p.addOption({"frames", "Write PNG frames to this directory.", "dir"});
    p.addOption({"width", "Window width.", "px", "1200"});
    p.addOption({"height", "Window height.", "px", "800"});
    p.addOption({"quit-at-end", "Exit when the first stream ends."});
    p.process(app);

    QStringList files = p.positionalArguments();
    if (files.isEmpty())
        for (const QString& n : QDir(":/streams").entryList(QDir::Files, QDir::Name)) files << ":/streams/" + n;
    QVariantList streams;
    for (const QString& f : files) {
        const QVariantList chunks = loadStream(f);
        if (chunks.isEmpty()) {
            qWarning("openui-replay: cannot read %s", qPrintable(f));
            continue;
        }
        streams << QVariantMap{{"name", QFileInfo(f).fileName()}, {"chunks", chunks}};
    }

    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"streams", streams},
                                 {"speed", p.value("speed").toDouble()},
                                 {"theme", p.value("theme")},
                                 {"framesDir", p.value("frames")},
                                 {"quitAtEnd", p.isSet("quit-at-end")},
                                 {"width", p.value("width").toInt()},
                                 {"height", p.value("height").toInt()}});
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
        Qt::QueuedConnection);
    engine.loadFromModule("Replay", "Main");
    if (engine.rootObjects().isEmpty()) return 1;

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
    return app.exec();
}

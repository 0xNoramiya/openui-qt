// SPDX-License-Identifier: MIT
// openui-snapshot: render an OpenUI Lang program with the default library and save a PNG.
//
//   openui-snapshot --in program.oui --out shot.png [--width 720] [--theme light|dark]
//                   [--library chat] [--stream N] [--errors]
//
// --stream N feeds the program N code points per frame (to see streaming states); --errors prints
// the renderer's errors as JSON. Runs with any QPA platform (use QT_QPA_PLATFORM=offscreen).
#include <QtQml/qqmlextensionplugin.h>
#include <QCommandLineParser>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QTimer>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QCommandLineParser p;
    p.addHelpOption();
    p.addOption({"in", "Program file ('-' for stdin).", "file"});
    p.addOption({"out", "PNG to write.", "file"});
    p.addOption({"width", "Width in px.", "px", "720"});
    p.addOption({"theme", "light or dark.", "theme", "light"});
    p.addOption({"library", "default or chat.", "name", "default"});
    p.addOption({"stream", "Code points per frame (0: all at once).", "n", "0"});
    p.addOption({"errors", "Print errors as JSON."});
    p.process(app);

    QFile f(p.value("in"));
    const bool ok = p.value("in") == "-" ? f.open(stdin, QIODevice::ReadOnly) : f.open(QIODevice::ReadOnly);
    if (!ok) {
        std::fprintf(stderr, "openui-snapshot: cannot read %s\n", qPrintable(p.value("in")));
        return 2;
    }
    const QString program = QString::fromUtf8(f.readAll());

    QQuickView view;
    view.setResizeMode(QQuickView::SizeViewToRootObject);
    view.setColor(Qt::transparent);
    view.setInitialProperties({{"theme", p.value("theme")}, {"chat", p.value("library") == "chat"}});
    view.loadFromModule("OpenUI.Snapshot", "Main");
    if (view.status() != QQuickView::Ready) {
        for (const auto& e : view.errors()) std::fprintf(stderr, "%s\n", qPrintable(e.toString()));
        return 1;
    }
    QQuickItem* root = view.rootObject();
    root->setWidth(p.value("width").toInt());
    QObject* renderer = root->findChild<QObject*>("renderer");
    view.show();

    const int step = p.value("stream").toInt();
    int pos = step > 0 ? 0 : program.size();
    renderer->setProperty("isStreaming", step > 0);
    renderer->setProperty("response", program.left(pos));

    QTimer tick;
    tick.setInterval(16);
    int settle = 0;
    QObject::connect(&tick, &QTimer::timeout, [&] {
        if (pos < program.size()) {
            pos = std::min<int>(program.size(), pos + step);
            renderer->setProperty("response", program.left(pos));
            if (pos >= program.size()) renderer->setProperty("isStreaming", false);
            return;
        }
        if (++settle < 20) return;  // let queries, images and layout settle
        tick.stop();
        root->setHeight(root->implicitHeight());
        view.resize(int(root->width()), int(root->implicitHeight()));
        QTimer::singleShot(50, [&] {
            if (p.isSet("errors"))
                std::printf("%s\n", QJsonDocument::fromVariant(renderer->property("errors")).toJson().constData());
            const QImage img = view.grabWindow();
            if (p.isSet("out") && !img.save(p.value("out"))) {
                std::fprintf(stderr, "openui-snapshot: cannot write %s\n", qPrintable(p.value("out")));
                app.exit(1);
                return;
            }
            app.quit();
        });
    });
    tick.start();
    return app.exec();
}

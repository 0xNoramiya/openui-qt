// SPDX-License-Identifier: MIT
// openui-replay --capture, end to end: the frames follow the virtual clock exactly, two runs give
// the same pixels, QT_SCALE_FACTOR scales them, and --type sends real key events (refused while the
// stream plays, as in react-ui).
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>

class tst_ReplayCapture : public QObject {
    Q_OBJECT

private slots:
    /// Each chunk lands on the first frame at or after its due time; then the hold, and no more.
    void framesFollowTheClock() {
        QTemporaryDir dir;
        QVERIFY(run({":/streams/dashboard.oui", "--speed", "4", "--capture", dir.path(), "--fps", "24"}));
        const QJsonObject c = captureJson(dir.path());
        const int fps = 24;
        QCOMPARE(c.value("fps").toInt(), fps);
        QCOMPARE(c.value("stream").toString(), QStringLiteral("dashboard.oui"));
        // A .oui plays a chunk every 16 ms; at --speed 4, every 4 ms. The first comes at once.
        const QJsonArray chunkFrames = c.value("chunkFrames").toArray();
        QCOMPARE(chunkFrames.size(), c.value("chunks").toInt());
        QVERIFY(chunkFrames.size() > 10);
        for (int i = 0; i < chunkFrames.size(); ++i) {
            const double due = i * 16 / 4.0;
            const int expected = int(std::ceil(due * fps / 1000.0 - 1e-9));
            QCOMPARE(chunkFrames.at(i).toInt(), expected);
        }
        const int end = c.value("streamEndFrame").toInt();
        QCOMPARE(end, chunkFrames.last().toInt());
        QCOMPARE(c.value("holdFrames").toInt(), int(std::ceil(1500 * fps / 1000.0)));
        QCOMPARE(c.value("frames").toInt(), end + c.value("holdFrames").toInt() + 1);
        QVERIFY(c.value("components").toInt() > 0);
        QCOMPARE(c.value("errors").toInt(), 0);
        QCOMPARE(frameFiles(dir.path()).size(), c.value("frames").toInt());
        const QImage first(QDir(dir.path()).filePath("frame-00000.png"));
        QCOMPARE(first.width(), c.value("width").toInt());
        QCOMPARE(first.height(), c.value("height").toInt());
    }

    /// The same capture twice gives the same pixels, frame for frame.
    void capturesAreDeterministic() {
        QTemporaryDir a, b;
        const QStringList args = {":/streams/forms.oui", "--speed", "4", "--theme", "light", "--fps", "30"};
        QVERIFY(run(args + QStringList{"--capture", a.path()}));
        QVERIFY(run(args + QStringList{"--capture", b.path()}));
        const QStringList frames = frameFiles(a.path());
        QCOMPARE(frameFiles(b.path()), frames);
        QVERIFY(frames.size() > 30);
        for (const QString& f : frames)
            QVERIFY2(QImage(QDir(a.path()).filePath(f)) == QImage(QDir(b.path()).filePath(f)), qPrintable(f));
    }

    /// QT_SCALE_FACTOR=2 captures at twice the window size.
    void scaleFactorScalesFrames() {
        QTemporaryDir dir;
        QVERIFY(run({":/streams/dashboard.oui", "--speed", "8", "--width", "320", "--height", "240", "--capture",
                     dir.path(), "--fps", "10"},
                    {{"QT_SCALE_FACTOR", "2"}}));
        const QJsonObject c = captureJson(dir.path());
        QCOMPARE(c.value("devicePixelRatio").toDouble(), 2.0);
        QCOMPARE(c.value("width").toInt(), 640);
        QCOMPARE(c.value("height").toInt(), 480);
    }

    /// The click focuses the field while the stream plays; the keys go in once it has ended. Focus,
    /// the cursor and every item survive the rest of the stream.
    void typingAfterTheStream() {
        QTemporaryDir dir;
        QVERIFY(run({":/streams/forms.oui", "--speed", "4", "--capture", dir.path(), "--fps", "30", "--type",
                     "Ada Lovelace", "--type-into", "name", "--focus-at", "0", "--type-at", "5"}));
        const QJsonObject c = captureJson(dir.path());
        const QJsonObject t = c.value("typing").toObject();
        const int click = t.value("clickFrame").toInt();
        QVERIFY(click >= 0);
        QVERIFY2(click < c.value("streamEndFrame").toInt(), "the click comes while the stream plays");
        QCOMPARE(t.value("fieldText").toString(), QStringLiteral("Ada Lovelace"));
        QVERIFY(t.value("fieldKept").toBool());
        QCOMPARE(t.value("focusLostFrames").toInt(), 0);
        QCOMPARE(t.value("cursorMovedFrames").toInt(), 0);
        QVERIFY(t.value("itemsAtClick").toInt() > 0);
        QCOMPARE(t.value("itemsDestroyedSinceClick").toInt(), 0);
        const QJsonArray events = t.value("events").toArray();
        QCOMPARE(events.size(), 1 + 12);
        QCOMPARE(events.first().toObject().value("type").toString(), QStringLiteral("click"));
        QVERIFY(events.first().toObject().value("focused").toBool());
        // 12 characters a second: a key every 2.5 frames at 30 fps, the first at 5 s.
        for (int i = 1; i < events.size(); ++i) {
            const QJsonObject key = events.at(i).toObject();
            QCOMPARE(key.value("frame").toInt(), int(std::ceil((5000 + (i - 1) * 1000.0 / 12) * 30 / 1000 - 1e-9)));
            QCOMPARE(key.value("fieldText").toString(), QStringLiteral("Ada Lovelace").left(i));
        }
    }

    /// Fields are locked while the stream plays: keys sent then are refused.
    void typingDuringTheStreamIsRefused() {
        QTemporaryDir dir;
        QVERIFY(run({":/streams/forms.oui", "--speed", "0.5", "--capture", dir.path(), "--fps", "10", "--type", "Ada",
                     "--type-into", "name", "--type-at", "0"}));
        const QJsonObject c = captureJson(dir.path());
        const QJsonObject t = c.value("typing").toObject();
        const QJsonArray events = t.value("events").toArray();
        QCOMPARE(events.size(), 4);
        QVERIFY(events.last().toObject().value("frame").toInt() < c.value("streamEndFrame").toInt());
        QCOMPARE(t.value("fieldText").toString(), QString());
        QCOMPARE(t.value("focusLostFrames").toInt(), 0);
    }

    void badArguments() {
        QTemporaryDir dir;
        QVERIFY(!run({":/streams/forms.oui", "--capture", dir.path(), "--fps", "0"}));
        QCOMPARE(exitCode_, 2);
        QVERIFY(!run({":/streams/forms.oui", "--capture", dir.path(), "--type", "x"}));
        QCOMPARE(exitCode_, 2);
        QVERIFY(!run({":/streams/forms.oui", "--type", "x", "--type-into", "name"}));
        QCOMPARE(exitCode_, 2);
        QVERIFY(!run({":/streams/forms.oui", "--speed", "8", "--capture", dir.path(), "--fps", "10", "--type", "x",
                      "--type-into", "no-such-field"}));
        QCOMPARE(exitCode_, 6);
    }

private:
    int exitCode_ = -1;

    /// Runs openui-replay offscreen; true when it exits with status 0.
    bool run(const QStringList& args, const QList<QPair<QString, QString>>& extraEnv = {}) {
        QProcess app;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("QT_QPA_PLATFORM", "offscreen");
        env.insert("QT_FORCE_STDERR_LOGGING", "1");
        env.remove("QT_SCALE_FACTOR");
#ifdef Q_OS_WIN
        if (!env.contains("QT_QPA_FONTDIR")) env.insert("QT_QPA_FONTDIR", "C:/Windows/Fonts");
#endif
        for (const auto& [k, v] : extraEnv) env.insert(k, v);
        app.setProcessEnvironment(env);
        app.start(QStringLiteral(OPENUI_REPLAY_BIN), args);
        if (!app.waitForFinished(180000)) {
            app.kill();
            qWarning("openui-replay did not finish");
            return false;
        }
        exitCode_ = app.exitStatus() == QProcess::NormalExit ? app.exitCode() : -1;
        if (exitCode_ != 0 && exitCode_ != 2 && exitCode_ != 6) qWarning("%s", app.readAllStandardError().constData());
        return exitCode_ == 0;
    }
    static QJsonObject captureJson(const QString& dir) {
        QFile f(QDir(dir).filePath("capture.json"));
        if (!f.open(QIODevice::ReadOnly)) return {};
        return QJsonDocument::fromJson(f.readAll()).object();
    }
    static QStringList frameFiles(const QString& dir) {
        return QDir(dir).entryList({"frame-*.png"}, QDir::Files, QDir::Name);
    }
};

QTEST_GUILESS_MAIN(tst_ReplayCapture)
#include "tst_replay_capture.moc"

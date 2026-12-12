// SPDX-License-Identifier: MIT
// openui-chat --record: each reply is saved with every chunk and its arrival time, so
// openui-replay and demo/side-by-side play it back as it streamed. The model is a local
// OpenAI-compatible SSE server that sends a reply in timed chunks.
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

#include "../chatclient.h"

namespace {

/// Serves one /chat/completions request per connection: `chunks` as SSE deltas, `gapMs` apart,
/// or an HTTP error when `status` is not 200.
class FakeModel : public QObject {
public:
    QStringList chunks;
    int gapMs = 60;
    int status = 200;
    QByteArray lastBody;

    FakeModel() {
        server_.listen(QHostAddress::LocalHost);
        connect(&server_, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = server_.nextPendingConnection()) serve(s);
        });
    }
    [[nodiscard]] QString baseUrl() const { return QStringLiteral("http://127.0.0.1:%1/v1").arg(server_.serverPort()); }

private:
    void serve(QTcpSocket* s) {
        auto* buf = new QByteArray;
        connect(s, &QTcpSocket::disconnected, s, [s, buf] {
            delete buf;
            s->deleteLater();
        });
        connect(s, &QTcpSocket::readyRead, s, [this, s, buf] {
            *buf += s->readAll();
            const qsizetype end = buf->indexOf("\r\n\r\n");
            if (end < 0) return;
            const QByteArray head = buf->left(end).toLower();
            const qsizetype cl = head.indexOf("content-length:");
            const int length = cl < 0 ? 0 : head.mid(cl + 15, head.indexOf('\r', cl) - cl - 15).trimmed().toInt();
            if (buf->size() < end + 4 + length) return;
            lastBody = buf->mid(end + 4, length);
            disconnect(s, &QTcpSocket::readyRead, nullptr, nullptr);
            if (status != 200) {
                const QByteArray body = R"({"error":"overloaded"})";
                s->write("HTTP/1.1 " + QByteArray::number(status) +
                         " Error\r\nContent-Type: application/json\r\n"
                         "Content-Length: " +
                         QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                s->disconnectFromHost();
                return;
            }
            s->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nConnection: close\r\n\r\n");
            send(s, 0);
        });
    }
    void send(QTcpSocket* s, int i) {
        if (i == chunks.size()) {
            s->write("data: [DONE]\n\n");
            s->disconnectFromHost();
            return;
        }
        const QJsonObject delta{{"choices", QJsonArray{QJsonObject{{"delta", QJsonObject{{"content", chunks[i]}}}}}}};
        s->write("data: " + QJsonDocument(delta).toJson(QJsonDocument::Compact) + "\n\n");
        s->flush();
        QTimer::singleShot(gapMs, s, [this, s, i] { send(s, i + 1); });
    }
    QTcpServer server_;
};

QList<QJsonObject> readLines(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QList<QJsonObject> out;
    for (const QByteArray& line : f.readAll().split('\n'))
        if (!line.isEmpty()) out << QJsonDocument::fromJson(line).object();
    return out;
}

const QVariantList kConversation{
    QVariantMap{{"role", "system"}, {"content", "You write OpenUI Lang."}},
    QVariantMap{{"role", "user"}, {"content", "Show me a café card"}},
};

}  // namespace

class TestChatRecord : public QObject {
    Q_OBJECT

private slots:
    void init() {
        qputenv("OPENUI_API_KEY", "test-key");
        qputenv("OPENUI_MODEL", "test/model");
    }

    void recordsEveryChunkWithItsTiming() {
        FakeModel model;
        model.chunks = {"root = Card([t", "itle])\n", "title = TextContent(\"Café ", "\\\"menu\\\"\")"};
        qputenv("OPENUI_BASE_URL", model.baseUrl().toUtf8());
        QTemporaryDir dir;
        ChatClient client;
        client.setProperty("recordDir", dir.path() + "/streams");
        QSignalSpy finished(&client, &ChatClient::finished);
        QSignalSpy recorded(&client, &ChatClient::recorded);
        client.send(kConversation, true);
        QVERIFY(finished.wait(5000));
        QCOMPARE(recorded.size(), 1);

        const QString path = recorded.at(0).at(0).toString();
        QVERIFY2(path.startsWith(dir.path() + "/streams/chat-") && path.endsWith(".jsonl"), qPrintable(path));
        const QList<QJsonObject> lines = readLines(path);
        QCOMPARE(lines.size(), 1 + model.chunks.size());

        // The first line describes the recording and has no "text", so players skip it.
        const QJsonObject meta = lines.first();
        QVERIFY(!meta.contains("text"));
        QCOMPARE(meta.value("library").toString(), QStringLiteral("chat"));
        QCOMPARE(meta.value("model").toString(), QStringLiteral("test/model"));
        QCOMPARE(meta.value("prompt").toString(), QStringLiteral("Show me a café card"));
        QVERIFY(!meta.value("recorded").toString().isEmpty());

        // Every chunk as it arrived, in order, with its time since the request.
        QString text;
        double last = -1;
        for (qsizetype i = 1; i < lines.size(); ++i) {
            QCOMPARE(lines[i].value("text").toString(), model.chunks[i - 1]);
            const double t = lines[i].value("t").toDouble(-1);
            QVERIFY2(t >= last, "times never go backwards");
            if (i > 1) QVERIFY2(t - last >= model.gapMs / 2, qPrintable(QStringLiteral("gap %1 ms").arg(t - last)));
            last = t;
            text += lines[i].value("text").toString();
        }
        QCOMPARE(text, finished.at(0).at(0).toString());
        QVERIFY2(!readLinesRaw(path).contains("test-key"), "the API key is never recorded");
    }

    void notRecordedUnlessAsked() {
        FakeModel model;
        model.chunks = {"root = Card([])"};
        qputenv("OPENUI_BASE_URL", model.baseUrl().toUtf8());
        QTemporaryDir dir;
        ChatClient client;
        client.setProperty("recordDir", dir.path());
        QSignalSpy finished(&client, &ChatClient::finished);
        QSignalSpy recorded(&client, &ChatClient::recorded);
        client.send(kConversation, false);  // a correction patch: not standalone
        QVERIFY(finished.wait(5000));
        QCOMPARE(recorded.size(), 0);
        QVERIFY(QDir(dir.path()).entryList(QDir::Files).isEmpty());

        ChatClient noDir;  // record asked, but no --record
        QSignalSpy finished2(&noDir, &ChatClient::finished);
        QSignalSpy recorded2(&noDir, &ChatClient::recorded);
        noDir.send(kConversation, true);
        QVERIFY(finished2.wait(5000));
        QCOMPARE(recorded2.size(), 0);
    }

    void failedRepliesAreNotRecorded() {
        FakeModel model;
        model.status = 503;
        qputenv("OPENUI_BASE_URL", model.baseUrl().toUtf8());
        QTemporaryDir dir;
        ChatClient client;
        client.setProperty("recordDir", dir.path());
        QSignalSpy failed(&client, &ChatClient::failed);
        QSignalSpy recorded(&client, &ChatClient::recorded);
        client.send(kConversation, true);
        QVERIFY(failed.wait(5000));
        QCOMPARE(recorded.size(), 0);
        QVERIFY(QDir(dir.path()).entryList(QDir::Files).isEmpty());
    }

private:
    static QByteArray readLinesRaw(const QString& path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
};

QTEST_GUILESS_MAIN(TestChatRecord)
#include "tst_chat_record.moc"

// SPDX-License-Identifier: MIT
// McpTools against a real (minimal) MCP server: session handshake, JSON and SSE replies,
// structuredContent, text results, isError and JSON-RPC errors.
#include <QElapsedTimer>
#include <QProcess>
#include <QStandardPaths>
#include <QTest>
#include <optional>

#include "openui/qt/tools.h"
#include "openui/runtime_support.hpp"

using openui::ToolResult;

class TestMcp : public QObject {
    Q_OBJECT
    QProcess server;
    QUrl url;

    std::optional<ToolResult> call(OpenUIMcpTools& tools, const char* name, const openui::Object& args) {
        std::optional<ToolResult> out;
        tools.provider()->callTool(name, args, [&](ToolResult r) { out = std::move(r); });
        if (!QTest::qWaitFor([&] { return out.has_value(); }, 5000)) return std::nullopt;
        return out;
    }

private slots:
    void initTestCase() {
        QString python = QStandardPaths::findExecutable("python3");
        if (python.isEmpty()) python = QStandardPaths::findExecutable("python");
        if (python.isEmpty()) QSKIP("python is needed for the test MCP server");
        server.start(python, {"-I", QStringLiteral(OPENUI_MCP_SERVER)});
        QVERIFY2(server.waitForStarted(10000), qPrintable(python + ": " + server.errorString()));
        // The server prints its port once it listens. A cold interpreter can take a while to
        // start on a CI machine, so wait up to a minute for the whole line, or for an exit.
        QElapsedTimer waited;
        waited.start();
        while (!server.canReadLine() && server.state() == QProcess::Running && waited.elapsed() < 60000)
            server.waitForReadyRead(1000);
        QVERIFY2(server.canReadLine(),
                 qPrintable(QStringLiteral("%1 printed no port in %2 ms (%3). stderr: %4")
                                .arg(python)
                                .arg(waited.elapsed())
                                .arg(server.state() == QProcess::Running ? QStringLiteral("still running")
                                                                         : QStringLiteral("exited"))
                                .arg(QString::fromUtf8(server.readAllStandardError()))));
        const int port = server.readLine().trimmed().toInt();
        QVERIFY(port > 0);
        url = QUrl(QStringLiteral("http://127.0.0.1:%1/mcp").arg(port));
    }
    void cleanupTestCase() {
        server.kill();
        server.waitForFinished();
    }

    void callsTools() {
        OpenUIMcpTools tools;
        tools.setUrl(url);
        // JSON reply with structuredContent (the session handshake happens first)
        auto r = call(tools, "add", openui::Object{{"a", 2}, {"b", 3}});
        QVERIFY(r);
        QVERIFY2(r->isOk(), r->message.c_str());
        QCOMPARE(r->data.asObject().get("sum").asNumber(), 5.0);
        QVERIFY(tools.connected());
        // SSE reply; text content parsed as JSON
        r = call(tools, "echo", openui::Object{{"x", "y"}});
        QVERIFY(r && r->isOk());
        QCOMPARE(QString::fromStdString(r->data.asObject().get("x").asString()), QStringLiteral("y"));
        // text that is not JSON stays text
        r = call(tools, "plain_text", {});
        QVERIFY(r && r->isOk());
        QCOMPARE(QString::fromStdString(r->data.asString()), QStringLiteral("hello"));
        // isError → an MCP error with the tool's text
        r = call(tools, "fail", {});
        QVERIFY(r);
        QCOMPARE(r->kind, ToolResult::Kind::McpError);
        QCOMPARE(QString::fromStdString(r->message), QStringLiteral("quota exceeded"));
        // a JSON-RPC error → a tool error
        r = call(tools, "nope", {});
        QVERIFY(r);
        QCOMPARE(r->kind, ToolResult::Kind::Error);
        QVERIFY(QString::fromStdString(r->message).contains("Unknown tool"));
    }

    void listsTools() {
        OpenUIMcpTools tools;
        tools.setUrl(url);
        tools.refreshTools();
        QTRY_COMPARE(tools.toolNames().size(), 4);
        QVERIFY(tools.toolNames().contains("echo"));
    }

    void reportsAnUnreachableServer() {
        OpenUIMcpTools tools;
        tools.setUrl(QUrl("http://127.0.0.1:9/mcp"));
        auto r = call(tools, "add", {});
        QVERIFY(r);
        QCOMPARE(r->kind, ToolResult::Kind::Error);
        QVERIFY(!tools.connected());
    }
};

QTEST_MAIN(TestMcp)
#include "tst_mcp.moc"

// SPDX-License-Identifier: MIT
// Extending the component library from C++ and from QML.
//
//   openui-custom-component [--print-prompt]
//
// C++ adds a StockTicker component, a @Percent function and a `get_quote` tool (a QFuture that
// resolves on a worker thread); Main.qml adds WeatherCard, @ToFahrenheit and `get_forecast`.
// --print-prompt prints the system prompt the combined library generates and exits.
#include <QtQml/qqmlextensionplugin.h>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QThread>
#include <QtConcurrent/QtConcurrentRun>

#include <cstdio>
#include "../common/screenshot.h"

#include "openui/qt/library.h"
#include "openui/qt/tools.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // A library defined in C++, extending react-ui's default library.
    auto* base = engine.singletonInstance<OpenUILibrary*>("OpenUI", "DefaultLibrary");
    auto* stocks = new OpenUILibrary(&app);
    stocks->setBase(base);
    // Schemas are JSON text: property order is the argument order (StockTicker(symbol, price, change)).
    stocks->addComponent("StockTicker", "A stock price with its daily change", R"({
        "type": "object",
        "properties": { "symbol": { "type": "string" }, "price": { "type": "number" },
                        "change": { "type": "number", "description": "percent" } },
        "required": ["symbol", "price"] })",
                         QUrl("qrc:/qt/qml/CustomComponent/StockTicker.qml"), {}, "Finance");
    stocks->addFunction(
        "Percent", "A ratio as a percentage string",
        R"({ "type": "object", "properties": { "part": { "type": "number" }, "whole": { "type": "number" } },
             "required": ["part", "whole"] })",
        R"({ "type": "string" })", [](const QJsonObject& args) -> QJsonValue {
            const double whole = args.value("whole").toDouble();
            return whole ? QString::number(100.0 * args.value("part").toDouble() / whole, 'f', 1) + "%" : QString("—");
        });

    // A C++ tool provider: results arrive from a worker thread as a QFuture.
    auto* tools = new OpenUIFutureTools(&app);
    tools->add("get_quote", [](const QJsonObject& args) {
        return QtConcurrent::run([args] {
            QThread::msleep(300);  // a slow upstream
            const QString symbol = args.value("symbol").toString("ACME");
            return QJsonValue(QJsonObject{{"symbol", symbol}, {"price", 182.4}, {"change", 1.8}});
        });
    });

    engine.setInitialProperties(
        {{"stocks", QVariant::fromValue<QObject*>(stocks)}, {"quotes", QVariant::fromValue<QObject*>(tools)}});
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
        Qt::QueuedConnection);
    engine.loadFromModule("CustomComponent", "Main");
    if (engine.rootObjects().isEmpty()) return 1;

    if (app.arguments().contains("--print-prompt")) {
        auto* lib = engine.rootObjects().first()->findChild<OpenUILibrary*>("library");
        std::printf("%s\n", qPrintable(lib->systemPrompt()));
        return 0;
    }
    openuiScreenshotOnRequest();
    return app.exec();
}

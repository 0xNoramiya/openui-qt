// SPDX-License-Identifier: MIT
// A QML library that extends the C++ one (which extends DefaultLibrary): one more component, a
// function and a tool. The program below uses all of them.
import QtQuick
import QtQuick.Controls.Basic
import OpenUI

ApplicationWindow {
    id: app
    property QtObject stocks   // the C++ library (main.cpp)
    property QtObject quotes   // the C++ tool provider (main.cpp)
    width: 760; height: 720
    visible: true
    title: "OpenUI custom components"
    color: Theme.background

    Library {
        id: library
        objectName: "library"
        base: app.stocks
        promptOptions: ({ toolCalls: true, bindings: true })

        ComponentDefinition {
            name: "WeatherCard"
            group: "Weather"
            description: "Current conditions for one city"
            props: ({
                type: "object",
                properties: {
                    city: { type: "string" },
                    tempC: { type: "number" },
                    condition: { type: "string", enum: ["sunny", "cloudy", "rain", "snow"] }
                },
                required: ["city", "tempC"]
            })
            source: Qt.resolvedUrl("WeatherCard.qml")
        }
        FunctionDefinition {
            name: "ToFahrenheit"
            description: "Celsius to Fahrenheit, rounded"
            params: ({ type: "object", properties: { celsius: { type: "number" } }, required: ["celsius"] })
            returns: ({ type: "number" })
            fn: args => Math.round(args.celsius * 9 / 5 + 32)
        }
    }

    // Tools: JavaScript (sync or Promise) here, a QFuture in C++ for get_quote.
    FunctionTools {
        id: weatherTools
        tools: ({
            get_forecast: args => new Promise(resolve => timer.later(() => resolve({
                city: args.city,
                days: ["Mon", "Tue", "Wed", "Thu", "Fri"],
                highs: [21, 23, 22, 19, 24]
            }), 400))
        })
    }
    // One provider for the Renderer: JavaScript tools first, then the C++ ones.
    ToolSet {
        id: allTools
        providers: [weatherTools, app.quotes]
    }
    Timer {
        id: timer
        property var pending: []
        function later(f, ms) { pending.push(f); interval = ms; start() }
        onTriggered: { const fs = pending; pending = []; fs.forEach(f => f()) }
    }

    readonly property string program: `root = Stack([title, row, chart, note])
forecast = Query("get_forecast", {city: "Lisbon"}, {days: [], highs: []})
quote = Query("get_quote", {symbol: "ACME"}, {symbol: "ACME", price: 0, change: 0})
title = TextContent("Desk: custom components from C++ and QML", "large-heavy")
row = Stack([weather, ticker], "row", "m")
weather = WeatherCard("Lisbon", 21, "sunny")
ticker = StockTicker(quote.symbol, quote.price, quote.change)
chart = Card([CardHeader("Next five days", "From the get_forecast tool"), LineChart(forecast.days, [Series("High °C", forecast.highs)])])
note = TextContent("21°C is " + @ToFahrenheit(21) + "°F · ACME is " + @Percent(1.8, 100) + " up today")
`
    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        Renderer {
            x: 24; y: 24
            width: parent.width - 48
            library: library
            response: app.program
            toolProvider: allTools
            onErrorsChanged: if (errors.length) console.log(JSON.stringify(errors, null, 2))
        }
    }
}

// SPDX-License-Identifier: MIT
// HorizontalBarChart(labels, series, variant?: grouped | stacked, xLabel?, yLabel?): a scrolling
// list of labelled rows of 16px bars over a value axis; hovering a row dims the others.
import QtQuick
import QtQuick.Shapes
import QtQuick.Layouts
import OpenUI
import "../private/chart.js" as C

ColumnLayout {
    id: chart
    property var node
    property var props
    property var ui
    spacing: 0
    readonly property var chartData: C.build(props.labels, props.series)
    property var hidden: ({})
    readonly property var keys: chartData.keys.filter(k => !hidden[k])
    readonly property var colors: Theme.chartColors(chartData.keys.length)
    function colorOf(k) { return colors[chartData.keys.indexOf(k)] }
    readonly property bool stacked: props.variant === "stacked"
    readonly property var range: {
        let lo = 0, hi = 0
        for (let i = 0; i < chartData.categories.length; ++i) {
            let pos = 0, neg = 0
            for (const k of keys) { const v = chartData.values[k][i]; if (!isFinite(v)) continue
                if (stacked) { if (v >= 0) pos += v; else neg += v } else { lo = Math.min(lo, v); hi = Math.max(hi, v) } }
            if (stacked) { lo = Math.min(lo, neg); hi = Math.max(hi, pos) }
        }
        return [lo, hi]
    }
    readonly property real plotW: Math.max(20, width - 4)
    readonly property var domain: C.yDomain(range[0], range[1], Math.max(2, Math.floor(plotW / 60)))
    readonly property var xTicks: C.ticks(domain[0], domain[1], Math.max(2, Math.floor(plotW / 60)))
    function xOf(v) { return 2 + plotW * (v - domain[0]) / (domain[1] - domain[0]) }
    readonly property int groupH: (stacked ? 16 : keys.length * 26 - 10) + 24 + 16
    property int hover: -1
    visible: chartData.categories.length > 0 && chartData.keys.length > 0

    Flickable {
        id: body
        Layout.fillWidth: true
        Layout.preferredHeight: 256
        contentHeight: Math.max(height, rows.implicitHeight + 20)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: rows
            y: implicitHeight + 20 < body.height ? (body.height - implicitHeight) / 2 : 10
            width: body.width
            Repeater {
                model: chart.chartData.categories.length
                delegate: Item {
                    id: group
                    required property int index
                    width: rows.width
                    height: Math.max(chart.groupH, chart.chartData.categories.length === 1 ? 80 : 0)
                    opacity: chart.hover < 0 || chart.hover === index ? 1 : 0.4
                    Rectangle { anchors.fill: parent; radius: 4; color: Theme.alpha(Theme.text, 0.04); visible: chart.hover === group.index }
                    OText { x: 12; width: parent.width - 24; height: 24; text: chart.chartData.categories[group.index]; color: Theme.textSecondary; font.pixelSize: Theme.fontXs; wrapMode: Text.NoWrap; elide: Text.ElideRight; cssLineHeight: 1.25 }
                    Repeater {
                        model: chart.keys
                        delegate: Rectangle {
                            required property string modelData
                            required property int index
                            readonly property real v: chart.chartData.values[modelData][group.index]
                            readonly property real val: isFinite(v) ? v : 0
                            readonly property real base: {
                                if (!chart.stacked) return 0
                                let s = 0
                                for (let k = 0; k < index; ++k) { const o = chart.chartData.values[chart.keys[k]][group.index]; if (isFinite(o) && (o >= 0) === (val >= 0)) s += o }
                                return s
                            }
                            readonly property real a: chart.xOf(Math.min(base, base + val))
                            readonly property real b: chart.xOf(Math.max(base, base + val))
                            x: a; width: Math.max(0, b - a)
                            y: 24 + (chart.stacked ? 0 : index * 26)
                            height: 16
                            color: chart.colorOf(modelData)
                            radius: Math.min(4, height / 2)
                            Rectangle {
                                width: Math.min(parent.radius, parent.width); height: parent.height
                                x: parent.val >= 0 ? 0 : parent.width - width
                                color: parent.color
                            }
                            Rectangle {
                                visible: parent.width >= 8
                                anchors.verticalCenter: parent.verticalCenter
                                x: 6; width: parent.width - 12; height: 1
                                color: Theme.dark ? Qt.rgba(0, 0, 0, 0.3) : Qt.rgba(1, 1, 1, 0.3)
                            }
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        onEntered: chart.hover = group.index
                        onExited: if (chart.hover === group.index) chart.hover = -1
                        onPositionChanged: m => { const p = mapToItem(chart, m.x, m.y); tip.anchorX = p.x; tip.anchorY = p.y }
                    }
                }
            }
        }
        // value grid
        Repeater {
            model: chart.xTicks
            delegate: Shape {
                required property real modelData
                x: chart.xOf(modelData); y: body.contentY
                ShapePath { strokeColor: Theme.border; strokeWidth: 1; strokeStyle: ShapePath.DashLine; dashPattern: [3, 3]; startX: 0; startY: 0; PathLine { x: 0; y: body.height } }
            }
        }
    }
    Item {
        Layout.fillWidth: true
        implicitHeight: 40
        Rectangle { width: parent.width; height: 1; color: Theme.border }
        Repeater {
            model: chart.xTicks
            delegate: Text {
                required property real modelData
                required property int index
                y: 5
                x: index === 0 ? chart.xOf(modelData) : index === chart.xTicks.length - 1 ? chart.xOf(modelData) - width : chart.xOf(modelData) - width / 2
                text: Theme.formatTick(modelData)
                font.family: Theme.fontFamily; font.pixelSize: 12; color: Theme.textSecondary
            }
        }
    }
    ChartLegend {
        Layout.fillWidth: true
        Layout.topMargin: 12
        keys: chart.chartData.keys; colors: chart.colors; hidden: chart.hidden
        xCaption: chart.props.xLabel ?? ""; yCaption: chart.props.yLabel ?? ""
        onToggled: k => { const h = Object.assign({}, chart.hidden); if (h[k]) delete h[k]; else h[k] = true; chart.hidden = h }
    }
    ChartTooltip {
        id: tip
        parent: chart
        visible: chart.hover >= 0
        header: chart.hover >= 0 ? chart.chartData.categories[chart.hover] : ""
        items: chart.hover < 0 ? [] : chart.keys.map(k => ({ name: k, color: chart.colorOf(k), value: Theme.formatValue(chart.chartData.values[k][chart.hover]) }))
    }
}

// SPDX-License-Identifier: MIT
// PieChart and RadialChart: slices sorted largest first, distributed colours, and a stacked
// legend with percentages beside the chart (≥ 400px) or below it.
import QtQuick
import QtQuick.Shapes
import QtQuick.Layouts
import OpenUI
import "chart.js" as C

GridLayout {
    id: chart
    property var props
    /// pie | radial
    property string kind: "pie"
    readonly property var slices: C.build1d(props.labels, props.values).sort((a, b) => b.value - a.value)
    property var hidden: ({})
    readonly property var shown: slices.filter(s => !hidden[s.label])
    readonly property var colors: Theme.chartColors(slices.length)
    readonly property real total: shown.reduce((t, s) => t + Math.max(0, s.value), 0)
    readonly property bool side: width >= 400
    readonly property bool semi: kind === "pie" && props.appearance === "semiCircular"
    readonly property real size: Math.max(150, Math.min(500, side ? (width - 20) / 2 : width, semi ? 600 : 300))
    property int hover: -1
    columns: side ? 2 : 1
    columnSpacing: 20; rowSpacing: 12
    visible: slices.length > 0

    Item {
        Layout.alignment: Qt.AlignCenter
        Layout.minimumHeight: chart.side ? 296 : 0
        implicitWidth: chart.size
        implicitHeight: chart.semi ? chart.size / 2 + 10 : chart.size
        Repeater {
            model: chart.shown
            delegate: Shape {
                id: slice
                required property var modelData
                required property int index
                readonly property int colorIndex: chart.slices.findIndex(s => s.label === modelData.label)
                readonly property real outerR: 0.45 * chart.size
                readonly property real cx: chart.size / 2
                readonly property real cy: chart.semi ? chart.size / 2 : chart.size / 2
                readonly property real sweepTotal: chart.semi ? Math.PI : 2 * Math.PI
                readonly property real a0: (chart.semi ? -Math.PI / 2 : 0) + sweepTotal * chart.shown.slice(0, index).reduce((t, s) => t + Math.max(0, s.value), 0) / (chart.total || 1)
                readonly property real a1: a0 + sweepTotal * Math.max(0, modelData.value) / (chart.total || 1)
                readonly property bool hot: chart.hover === colorIndex
                readonly property real pop: chart.kind === "pie" && hot ? 8 : 0
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                opacity: chart.hover < 0 || hot ? 1 : 0.4
                Behavior on opacity { NumberAnimation { duration: 200 } }
                transform: Translate {
                    x: slice.pop * Math.sin((slice.a0 + slice.a1) / 2)
                    y: -slice.pop * Math.cos((slice.a0 + slice.a1) / 2)
                }
                // donut track
                ShapePath {
                    strokeColor: "transparent"
                    fillColor: chart.kind === "pie" && chart.props.variant === "donut" ? Theme.sunk : "transparent"
                    PathSvg { path: chart.kind === "pie" && chart.props.variant === "donut" ? C.wedge(slice.cx, slice.cy, 0.28 * 0.9 * slice.outerR, 0.9 * slice.outerR, slice.a0, slice.a1) : "" }
                }
                ShapePath {
                    strokeColor: "transparent"
                    fillColor: chart.colors[slice.colorIndex]
                    PathSvg {
                        path: {
                            if (chart.kind === "radial") {
                                const N = chart.shown.length, minR = 0.25 * slice.outerR, t = (slice.outerR - minR) / Math.max(1, N)
                                const maxV = Math.max(...chart.shown.map(s => s.value), 1e-9)
                                const r0 = minR + slice.index * t + 2, r1 = minR + (slice.index + 1) * t
                                return C.wedge(slice.cx, slice.cy, r0, r1, 0, 2 * Math.PI * Math.max(0, slice.modelData.value) / maxV)
                            }
                            if (chart.props.variant === "donut")
                                return C.wedge(slice.cx, slice.cy, 0.9 * slice.outerR, slice.outerR, slice.a0 + 0.0044, slice.a1 - 0.0044)
                            return C.wedge(slice.cx, slice.cy, 0, slice.outerR, slice.a0, slice.a1)
                        }
                    }
                }
            }
        }
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            onPositionChanged: m => {
                const cx = chart.size / 2, cy = chart.size / 2
                const r = Math.hypot(m.x - cx, m.y - cy)
                if (r > 0.45 * chart.size + 8) { chart.hover = -1; return }
                let a = Math.atan2(m.x - cx, cy - m.y); if (!chart.semi && a < 0) a += 2 * Math.PI
                let acc = chart.semi ? -Math.PI / 2 : 0, found = -1
                const sweep = chart.semi ? Math.PI : 2 * Math.PI
                if (chart.kind === "radial") {
                    const N = chart.shown.length, minR = 0.25 * 0.45 * chart.size, t = (0.45 * chart.size - minR) / Math.max(1, N)
                    const k = Math.floor((r - minR) / t)
                    found = k >= 0 && k < N ? chart.slices.findIndex(s => s.label === chart.shown[k].label) : -1
                } else {
                    for (const s of chart.shown) {
                        const a1 = acc + sweep * Math.max(0, s.value) / (chart.total || 1)
                        if (a >= acc && a < a1) { found = chart.slices.findIndex(x => x.label === s.label); break }
                        acc = a1
                    }
                }
                chart.hover = found
                tip.anchorX = m.x; tip.anchorY = m.y
            }
            onExited: chart.hover = -1
        }
        ChartTooltip {
            id: tip
            visible: chart.hover >= 0
            header: chart.hover >= 0 ? chart.slices[chart.hover].label : ""
            items: chart.hover < 0 ? [] : [{ name: chart.slices[chart.hover].label, color: chart.colors[chart.hover], value: Theme.formatValue(chart.slices[chart.hover].value) }]
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignVCenter
        spacing: 0
        Repeater {
            model: chart.slices
            delegate: Rectangle {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                implicitHeight: 32
                radius: 8
                color: chart.hover === index || area.containsMouse ? Theme.sunk : "transparent"
                opacity: chart.hidden[modelData.label] ? 0.3 : 1
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8; anchors.rightMargin: 8
                    Item { implicitWidth: 32; implicitHeight: 32; Rectangle { anchors.centerIn: parent; width: 10; height: 10; radius: 2; color: chart.colors[index]; scale: area.containsMouse ? 1.2 : 1 } }
                    OText { Layout.fillWidth: true; text: modelData.label; font.pixelSize: Theme.fontS; wrapMode: Text.NoWrap; elide: Text.ElideRight; cssLineHeight: 1.25 }
                    OText {
                        text: modelData.missing ? "No data" : chart.hidden[modelData.label] || chart.total === 0 ? "" : (100 * Math.max(0, modelData.value) / chart.total).toFixed(1) + "%"
                        font.pixelSize: Theme.fontS; color: Theme.textSecondary; wrapMode: Text.NoWrap; cssLineHeight: 1.25
                    }
                }
                MouseArea {
                    id: area
                    anchors.fill: parent
                    hoverEnabled: true
                    onEntered: chart.hover = index
                    onExited: if (chart.hover === index) chart.hover = -1
                    onClicked: { const h = Object.assign({}, chart.hidden); if (h[modelData.label]) delete h[modelData.label]; else h[modelData.label] = true; chart.hidden = h }
                }
            }
        }
    }
}

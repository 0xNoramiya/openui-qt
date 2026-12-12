// SPDX-License-Identifier: MIT
// RadarChart(labels, series): outlines only, a 5-level polygon grid, first axis at 12 o'clock.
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
    readonly property int n: chartData.categories.length
    readonly property real size: Math.max(150, Math.min(500, width, 300))
    readonly property real maxR: 0.35 * size
    readonly property real maxV: { let m = 0; for (const k of keys) for (const v of chartData.values[k]) if (isFinite(v)) m = Math.max(m, v); return m || 1 }
    function angle(i) { return 2 * Math.PI * i / Math.max(1, n) }
    function pt(i, r) { return { x: size / 2 + r * Math.sin(angle(i)), y: size / 2 - r * Math.cos(angle(i)) } }
    property int hover: -1
    visible: n > 0 && chartData.keys.length > 0

    Item {
        Layout.alignment: Qt.AlignHCenter
        implicitWidth: chart.size; implicitHeight: chart.size
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: Theme.borderInteractive; strokeWidth: 1; fillColor: "transparent"
                PathSvg {
                    path: {
                        let d = ""
                        for (let l = 1; l <= 5; ++l) {
                            for (let i = 0; i < chart.n; ++i) { const p = chart.pt(i, chart.maxR * l / 5); d += (i ? "L" : "M") + p.x + " " + p.y }
                            d += "Z"
                        }
                        for (let i = 0; i < chart.n; ++i) { const p = chart.pt(i, chart.maxR); d += "M" + chart.size / 2 + " " + chart.size / 2 + "L" + p.x + " " + p.y }
                        return d
                    }
                }
            }
        }
        Repeater {
            model: chart.keys
            delegate: Shape {
                required property string modelData
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                readonly property var pts: chart.chartData.values[modelData].map((v, i) => isFinite(v) ? chart.pt(i, chart.maxR * v / chart.maxV) : { x: NaN, y: NaN })
                ShapePath {
                    strokeColor: chart.colorOf(modelData); strokeWidth: 2; fillColor: "transparent"; joinStyle: ShapePath.RoundJoin
                    PathSvg {
                        path: {
                            const pts = parent.parent.pts
                            if (pts.every(p => isFinite(p.y))) return pts.map((p, i) => (i ? "L" : "M") + p.x + " " + p.y).join("") + "Z"
                            return C.segments(pts).filter(s => s.length > 1).map(C.linearPath).join("")
                        }
                    }
                }
            }
        }
        Repeater {
            model: chart.n
            delegate: Text {
                required property int index
                readonly property real a: chart.angle(index)
                readonly property var p: chart.pt(index, chart.maxR + 10)
                width: Math.min(120, chart.width / 3)
                x: Math.sin(a) > 0.3 ? p.x : Math.sin(a) < -0.3 ? p.x - width : p.x - width / 2
                y: Math.cos(a) > 0.3 ? p.y - height : Math.cos(a) < -0.3 ? p.y : p.y - height / 2
                horizontalAlignment: Math.sin(a) > 0.3 ? Text.AlignLeft : Math.sin(a) < -0.3 ? Text.AlignRight : Text.AlignHCenter
                text: chart.chartData.categories[index]
                wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
                font.family: Theme.fontFamily; font.pixelSize: 12; color: Theme.textSecondary
            }
        }
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            onPositionChanged: m => {
                const a = Math.atan2(m.x - chart.size / 2, chart.size / 2 - m.y)
                const i = Math.round(((a + 2 * Math.PI) % (2 * Math.PI)) / (2 * Math.PI) * chart.n) % chart.n
                chart.hover = i
                tip.anchorX = m.x; tip.anchorY = m.y
            }
            onExited: chart.hover = -1
        }
        ChartTooltip {
            id: tip
            visible: chart.hover >= 0
            header: chart.hover >= 0 ? chart.chartData.categories[chart.hover] : ""
            items: chart.hover < 0 ? [] : chart.keys.map(k => ({ name: k, color: chart.colorOf(k), value: Theme.formatValue(chart.chartData.values[k][chart.hover]) }))
        }
    }
    ChartLegend {
        Layout.fillWidth: true
        Layout.topMargin: 12
        keys: chart.chartData.keys; colors: chart.colors; hidden: chart.hidden
        onToggled: k => { const h = Object.assign({}, chart.hidden); if (h[k]) delete h[k]; else h[k] = true; chart.hidden = h }
    }
}

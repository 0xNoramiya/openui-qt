// SPDX-License-Identifier: MIT
// ScatterChart(datasets: ScatterSeries[], xLabel?, yLabel?): dots on nice (not zero-anchored)
// scales with a dashed grid; hovering a dot dims the other datasets.
import QtQuick
import QtQuick.Shapes
import QtQuick.Layouts
import OpenUI
import "../private/chart.js" as C
import "../private/nodes.js" as Nodes

ColumnLayout {
    id: chart
    property var node
    property var props
    property var ui
    spacing: 0
    readonly property var sets: Nodes.list(props.datasets).map(d => ({
        name: String(d.props.name ?? ""),
        points: (C.list(d.props.points) ?? []).map(p => p && p.props ? p.props : p).filter(p => p && isFinite(C.num(p.x)) && isFinite(C.num(p.y)))
                    .map(p => ({ x: C.num(p.x), y: C.num(p.y) })) }))
    readonly property var names: sets.map(s => s.name).filter((n, i, a) => a.indexOf(n) === i)
    property var hidden: ({})
    readonly property var colors: Theme.chartColors(names.length)
    function colorOf(n) { return colors[names.indexOf(n)] }
    readonly property var all: sets.filter(s => !hidden[s.name]).reduce((a, s) => a.concat(s.points), [])
    readonly property int plotH: 296 - 10 - 28
    readonly property var yd: all.length ? C.nice(Math.min(...all.map(p => p.y)), Math.max(...all.map(p => p.y)), Math.max(2, Math.floor(plotH / 40))) : [0, 100]
    readonly property var yTicks: C.ticks(yd[0], yd[1], Math.max(2, Math.floor(plotH / 40)))
    readonly property real axisW: Math.max(20, Math.min(200, yTicks.reduce((m, t) => Math.max(m, fm.advanceWidth(Theme.formatTick(t))), 0) + 10))
    readonly property real plotW: Math.max(20, width - axisW - 8)
    readonly property var xd: all.length ? C.nice(Math.min(...all.map(p => p.x)), Math.max(...all.map(p => p.x)), Math.max(2, Math.floor(plotW / 60))) : [0, 100]
    readonly property var xTicks: C.ticks(xd[0], xd[1], Math.max(2, Math.floor(plotW / 60)))
    function xAt(v) { return axisW + plotW * (v - xd[0]) / ((xd[1] - xd[0]) || 1) }
    function yAt(v) { return 10 + plotH * (1 - (v - yd[0]) / ((yd[1] - yd[0]) || 1)) }
    property var hot: null
    visible: sets.length > 0
    FontMetrics { id: fm; font.family: Theme.fontFamily; font.pixelSize: 12 }

    Item {
        Layout.fillWidth: true
        implicitHeight: 296
        Shape {
            anchors.fill: parent
            ShapePath {
                strokeColor: Theme.border; strokeWidth: 1; strokeStyle: ShapePath.DashLine; dashPattern: [3, 3]; fillColor: "transparent"
                PathSvg {
                    path: chart.yTicks.map(t => "M" + chart.axisW + " " + chart.yAt(t) + "L" + (chart.axisW + chart.plotW) + " " + chart.yAt(t)).join("")
                          + chart.xTicks.map(t => "M" + chart.xAt(t) + " 10L" + chart.xAt(t) + " " + (10 + chart.plotH)).join("")
                }
            }
        }
        Repeater {
            model: chart.yTicks
            delegate: Text { required property real modelData; x: chart.axisW - 8 - width; y: chart.yAt(modelData) - height / 2; text: Theme.formatTick(modelData); font.family: Theme.fontFamily; font.pixelSize: 12; color: Theme.textSecondary }
        }
        Repeater {
            model: chart.xTicks
            delegate: Text { required property real modelData; x: chart.xAt(modelData) - width / 2; y: 10 + chart.plotH + 6; text: Theme.formatTick(modelData); font.family: Theme.fontFamily; font.pixelSize: 12; color: Theme.textSecondary }
        }
        Repeater {
            model: chart.sets.filter(s => !chart.hidden[s.name])
            delegate: Repeater {
                id: setRep
                required property var modelData
                model: modelData.points
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool isHot: chart.hot !== null && chart.hot.p === modelData
                    readonly property real r: isHot ? 6 : 4
                    x: chart.xAt(modelData.x) - r; y: chart.yAt(modelData.y) - r
                    width: 2 * r; height: 2 * r; radius: r
                    color: chart.colorOf(setRep.modelData.name)
                    border.width: 1.5; border.color: Theme.foreground
                    opacity: chart.hot === null || chart.hot.set === setRep.modelData.name ? 1 : 0.3
                }
            }
        }
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            onPositionChanged: m => {
                let best = null, bd = 30
                for (const s of chart.sets) if (!chart.hidden[s.name]) for (const p of s.points) {
                    const d = Math.hypot(chart.xAt(p.x) - m.x, chart.yAt(p.y) - m.y)
                    if (d < bd) { bd = d; best = { set: s.name, p: p } }
                }
                chart.hot = best
                tip.anchorX = m.x; tip.anchorY = m.y
            }
            onExited: chart.hot = null
        }
        ChartTooltip {
            id: tip
            visible: chart.hot !== null
            header: chart.hot ? chart.hot.set : ""
            items: chart.hot ? [{ name: chart.props.xLabel ?? "X", value: Theme.formatValue(chart.hot.p.x), color: chart.colorOf(chart.hot.set) },
                                { name: chart.props.yLabel ?? "Y", value: Theme.formatValue(chart.hot.p.y), color: chart.colorOf(chart.hot.set) }] : []
        }
    }
    ChartLegend {
        Layout.fillWidth: true
        Layout.topMargin: 12
        keys: chart.names; colors: chart.colors; hidden: chart.hidden
        xCaption: chart.props.xLabel ?? ""; yCaption: chart.props.yLabel ?? ""
        onToggled: k => { const h = Object.assign({}, chart.hidden); if (h[k]) delete h[k]; else h[k] = true; chart.hidden = h }
    }
}

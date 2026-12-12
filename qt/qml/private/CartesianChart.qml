// SPDX-License-Identifier: MIT
// Bar, line and area charts (react-ui "condensed" cartesian charts): y axis with nice ticks and a
// dashed grid, category labels below, a hover column with a tooltip, a toggling legend.
import QtQuick
import QtQuick.Shapes
import QtQuick.Layouts
import OpenUI
import "chart.js" as C

ColumnLayout {
    id: chart
    property var props
    property var overrides: ({})
    /// bar | line | area
    property string kind: "bar"
    spacing: 0

    readonly property var chartData: C.build(props.labels, props.series)
    property var hidden: ({})
    readonly property var visibleKeys: chartData.keys.filter(k => !hidden[k])
    readonly property var colors: Theme.chartColors(chartData.keys.length)
    function colorOf(k) { return colors[chartData.keys.indexOf(k)] }
    readonly property bool stacked: kind === "area" || (kind === "bar" && props.variant === "stacked")
    readonly property int totalHeight: overrides.height ?? props.height ?? 0
    readonly property int plotHeight: totalHeight > 0 ? Math.max(80, totalHeight - legend.implicitHeight - (yCaption.visible ? 20 : 0) - (xCaption.visible ? 20 : 0)) : 296
    readonly property int xBand: 30
    readonly property int innerHeight: plotHeight - 10 - xBand

    // value range
    readonly property var range: {
        let lo = 0, hi = 0
        for (let i = 0; i < chartData.categories.length; ++i) {
            let pos = 0, neg = 0
            for (const k of visibleKeys) {
                const v = chartData.values[k][i]
                if (!isFinite(v)) continue
                if (stacked) { if (v >= 0) pos += v; else neg += v } else { lo = Math.min(lo, v); hi = Math.max(hi, v) }
            }
            if (stacked) { lo = Math.min(lo, neg); hi = Math.max(hi, pos) }
        }
        return [lo, hi]
    }
    readonly property int tickCount: Math.max(2, Math.floor(innerHeight / 40))
    readonly property var domain: C.yDomain(range[0], range[1], tickCount)
    readonly property var yTicks: C.ticks(domain[0], domain[1], tickCount)
    readonly property real axisWidth: Math.max(20, Math.min(200, yTicks.reduce((m, t) => Math.max(m, tickMetrics.advanceWidth(Theme.formatTick(t))), 0) + 10))
    readonly property real plotWidth: Math.max(10, width - axisWidth)
    function yOf(v) { return 10 + innerHeight * (1 - (v - domain[0]) / (domain[1] - domain[0])) }
    // band scale (bars) / point scale (lines)
    readonly property int n: chartData.categories.length
    readonly property real step: n ? plotWidth / (n - 0.2 + 0.2) : 0
    function bandX(i) {
        if (kind !== "bar") return plotWidth / n * (i + 0.5)
        const stepB = plotWidth / (n + 0.1 * 2 - 0.2)
        return stepB * 0.1 + i * stepB + stepB * 0.8 / 2
    }
    readonly property real bandWidth: kind === "bar" ? plotWidth / (n + 0.2 - 0.2) * 0.8 : plotWidth / Math.max(1, n)
    property int hover: -1
    visible: chartData.categories.length > 0 && chartData.keys.length > 0

    FontMetrics { id: tickMetrics; font.family: Theme.fontFamily; font.pixelSize: 12 }

    OText { id: yCaption; visible: !!chart.props.yLabel; text: chart.props.yLabel ?? ""; color: Theme.textSecondary; font.pixelSize: Theme.fontXs; cssLineHeight: 1.25; Layout.bottomMargin: 8 }
    Item {
        id: plot
        Layout.fillWidth: true
        implicitHeight: chart.plotHeight
        // grid: one shape for every line (the zero line is solid when the domain goes below 0)
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.GeometryRenderer
            ShapePath {
                strokeColor: Theme.border; strokeWidth: 1; fillColor: "transparent"
                strokeStyle: ShapePath.DashLine; dashPattern: [3, 3]
                PathSvg {
                    path: chart.yTicks.filter(t => !(t === 0 && chart.domain[0] < 0))
                          .map(t => "M" + chart.axisWidth + " " + chart.yOf(t) + "h" + chart.plotWidth).join("")
                }
            }
            ShapePath {
                strokeColor: chart.domain[0] < 0 ? Theme.border : "transparent"; strokeWidth: 1; fillColor: "transparent"
                PathSvg { path: chart.domain[0] < 0 ? "M" + chart.axisWidth + " " + chart.yOf(0) + "h" + chart.plotWidth : "" }
            }
        }
        // Count models: delegates survive geometry changes (an array model would recreate them).
        Repeater {
            model: chart.yTicks.length
            delegate: Text {
                required property int index
                readonly property real tick: chart.yTicks[index] ?? 0
                x: chart.axisWidth - 8 - width; y: chart.yOf(tick) - height / 2
                text: Theme.formatTick(tick)
                font.family: Theme.fontFamily; font.pixelSize: 12
                color: Theme.textSecondary
            }
        }
        // hover column
        Rectangle {
            visible: chart.hover >= 0 && chart.kind === "bar"
            x: chart.axisWidth + (chart.hover >= 0 ? chart.bandX(chart.hover) - chart.bandWidth / 2 : 0)
            y: 10; width: chart.bandWidth; height: chart.innerHeight
            radius: 4
            color: Theme.alpha(Theme.text, 0.04)
            Behavior on x { SpringAnimation { spring: 4; damping: 0.4 } }
        }
        // bars: every rectangle computed in one pass
        readonly property var bars: {
            if (chart.kind !== "bar") return []
            const out = [], keys = chart.visibleKeys, groups = chart.stacked ? 1 : keys.length
            const slot = chart.stacked ? chart.bandWidth : chart.bandWidth / Math.max(1, groups)
            const w = Math.min(16, slot * 0.95)
            for (let i = 0; i < chart.n; ++i) {
                let pos = 0, neg = 0
                const segs = []
                keys.forEach((k, j) => {
                    const v = chart.chartData.values[k][i], val = isFinite(v) ? v : 0
                    const base = chart.stacked ? (val >= 0 ? pos : neg) : 0
                    if (chart.stacked) { if (val >= 0) pos += val; else neg += val }
                    const top = chart.yOf(Math.max(base + val, base)), bottom = chart.yOf(Math.min(base + val, base))
                    segs.push({ x: chart.axisWidth + chart.bandX(i) - chart.bandWidth / 2 + (chart.stacked ? 0 : slot * j) + (slot - w) / 2,
                                y: top, w: w, h: Math.max(0, bottom - top), up: val >= 0, color: chart.colorOf(k), val: val, outer: true })
                })
                if (chart.stacked)  // only the outermost non-zero segment each way is rounded
                    for (const up of [true, false]) {
                        let last = -1
                        segs.forEach((sg, j) => { if (sg.up === up && sg.val !== 0) last = j })
                        segs.forEach((sg, j) => { if (sg.up === up) sg.outer = j === last })
                    }
                for (const sg of segs) out.push(sg)
            }
            return out
        }
        Repeater {
            model: plot.bars.length
            delegate: Rectangle {
                required property int index
                readonly property var modelData: plot.bars[index] ?? ({ x: 0, y: 0, w: 0, h: 0, up: true, color: "transparent", outer: false })
                x: modelData.x; y: modelData.y; width: modelData.w; height: modelData.h
                color: modelData.color
                radius: modelData.outer ? Math.min(4, height / 2) : 0
                Rectangle {  // only the outer end is rounded
                    visible: parent.radius > 0
                    width: parent.width; height: Math.min(parent.radius, parent.height)
                    y: parent.modelData.up ? parent.height - height : 0
                    color: parent.color
                }
                Rectangle {
                    visible: parent.height >= 8 && parent.width >= 3
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 6; height: parent.height - 12; width: 1
                    color: Qt.rgba(1, 1, 1, 0.3)
                }
            }
        }
        // lines and areas
        Repeater {
            model: chart.kind === "bar" ? [] : chart.visibleKeys
            delegate: Shape {
                id: series
                required property string modelData
                required property int index
                readonly property color c: chart.colorOf(modelData)
                readonly property var pts: {
                    const out = []
                    for (let i = 0; i < chart.n; ++i) {
                        const v = chart.chartData.values[modelData][i]
                        if (chart.kind === "area") {
                            let s = 0
                            for (let k = 0; k <= index; ++k) { const o = chart.chartData.values[chart.visibleKeys[k]][i]; if (isFinite(o)) s += o }
                            out.push({ x: chart.axisWidth + chart.bandX(i), y: isFinite(v) ? chart.yOf(s) : NaN, base: chart.yOf(s - (isFinite(v) ? v : 0)) })
                        } else {
                            out.push({ x: chart.axisWidth + chart.bandX(i), y: isFinite(v) ? chart.yOf(v) : NaN })
                        }
                    }
                    return out
                }
                readonly property var segs: C.segments(pts)
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: "transparent"
                    fillGradient: LinearGradient {
                        x1: 0; y1: 10; x2: 0; y2: 10 + chart.innerHeight
                        GradientStop { position: 0.05; color: Theme.alpha(series.c, chart.kind === "area" ? 0.6 : 0) }
                        GradientStop { position: 0.95; color: Theme.alpha(series.c, 0) }
                    }
                    PathSvg {
                        path: chart.kind !== "area" ? "" : series.segs.map(seg => {
                            const top = C.curve(chart.props.variant, seg)
                            const back = seg.slice().reverse().map(p => ({ x: p.x, y: p.base }))
                            return top + C.curve(chart.props.variant, back).replace(/^M/, "L") + "Z"
                        }).join("")
                    }
                }
                ShapePath {
                    strokeColor: series.c
                    strokeWidth: 2
                    fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    PathSvg { path: series.segs.filter(s => s.length > 1).map(s => C.curve(chart.props.variant, s)).join("") }
                }
                // lone points
                Repeater {
                    model: series.segs.filter(s => s.length === 1)
                    delegate: Rectangle {
                        required property var modelData
                        x: modelData[0].x - 3; y: modelData[0].y - 3; width: 6; height: 6; radius: 3
                        color: series.c; border.width: 1; border.color: Theme.foreground
                    }
                }
                // active dot
                Rectangle {
                    readonly property var p: chart.hover >= 0 ? series.pts[chart.hover] : null
                    visible: p !== null && isFinite(p.y)
                    x: p ? p.x - 4 : 0; y: p ? p.y - 4 : 0
                    width: 8; height: 8; radius: 4
                    color: Theme.foreground; border.width: 1; border.color: Theme.border
                    Rectangle { anchors.centerIn: parent; width: 4; height: 4; radius: 2; color: series.c }
                }
            }
        }
        // Category labels (react-ui xAxisLabelLayout): one interval for the whole axis from the
        // widest label (capped at 40px): every n-th label is drawn in a box n slots wide and
        // ellipsized when it does not fit.
        readonly property real labelSlot: chart.plotWidth / Math.max(1, chart.n)
        readonly property real widestLabel: chart.chartData.categories.reduce((m, c) => Math.max(m, labelMetrics.advanceWidth(c)), 0)
        readonly property int labelInterval: Math.max(1, Math.ceil((Math.min(widestLabel, 40) + 8) / Math.max(1, labelSlot)))
        Repeater {
            model: chart.n
            delegate: Text {
                required property int index
                visible: index % plot.labelInterval === 0
                width: Math.max(8, plot.labelSlot * plot.labelInterval - 8)
                x: Math.max(chart.axisWidth, Math.min(chart.axisWidth + chart.bandX(index) - width / 2, chart.axisWidth + chart.plotWidth - width))
                y: 10 + chart.innerHeight + 4
                text: chart.chartData.categories[index] ?? ""
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                font.family: Theme.fontFamily; font.pixelSize: 12
                color: Theme.textSecondary
            }
        }
        FontMetrics { id: labelMetrics; font.family: Theme.fontFamily; font.pixelSize: 12 }
        MouseArea {
            x: chart.axisWidth; y: 10
            width: chart.plotWidth; height: chart.innerHeight
            hoverEnabled: true
            onPositionChanged: m => {
                if (chart.n === 0) return
                let best = 0, bd = Infinity
                for (let i = 0; i < chart.n; ++i) { const d = Math.abs(chart.bandX(i) - m.x); if (d < bd) { bd = d; best = i } }
                chart.hover = best
                tip.anchorX = m.x + chart.axisWidth; tip.anchorY = m.y
            }
            onExited: chart.hover = -1
        }
        QtObject { id: tip; property real anchorX; property real anchorY }
        Loader {
            anchors.fill: parent
            active: chart.hover >= 0
            sourceComponent: ChartTooltip {
                visible: true
                anchorX: tip.anchorX; anchorY: tip.anchorY
                header: chart.hover >= 0 ? chart.chartData.categories[chart.hover] : ""
                items: chart.hover < 0 ? [] : chart.visibleKeys.map(k => ({ name: k, color: chart.colorOf(k), value: Theme.formatValue(chart.chartData.values[k][chart.hover]) }))
            }
        }
    }
    OText { id: xCaption; Layout.alignment: Qt.AlignHCenter; visible: !!chart.props.xLabel; text: chart.props.xLabel ?? ""; color: Theme.textSecondary; font.pixelSize: Theme.fontXs; cssLineHeight: 1.25; Layout.topMargin: 4 }
    ChartLegend {
        id: legend
        Layout.fillWidth: true
        Layout.topMargin: 12
        keys: chart.chartData.keys
        colors: chart.colors
        hidden: chart.hidden
        onToggled: k => { const h = Object.assign({}, chart.hidden); if (h[k]) delete h[k]; else h[k] = true; chart.hidden = h }
    }
}

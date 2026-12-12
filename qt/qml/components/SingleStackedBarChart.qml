// SPDX-License-Identifier: MIT
// SingleStackedBarChart(labels, values): one 20px bar of segments in input order, with a legend
// of percentages.
import QtQuick
import QtQuick.Layouts
import OpenUI
import "../private/chart.js" as C

ColumnLayout {
    id: chart
    property var node
    property var props
    property var ui
    spacing: 12
    readonly property var slices: C.build1d(props.labels, props.values)
    readonly property real total: slices.reduce((t, s) => t + Math.max(0, s.value), 0)
    readonly property var colors: slices.map((_, i) => Theme.chartRamp[i % 11])
    property int hover: -1
    visible: slices.length > 0

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 20
        radius: 6
        color: Theme.background
        Row {
            id: track
            x: 4; y: 4
            width: parent.width - 8; height: 12
            spacing: 2
            Repeater {
                model: chart.slices
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    width: Math.max(2, (track.width - 2 * (chart.slices.length - 1)) * Math.max(0, modelData.value) / (chart.total || 1))
                    height: track.height
                    color: chart.colors[index]
                    radius: index === 0 || index === chart.slices.length - 1 ? 4 : 0
                    Rectangle {
                        visible: parent.radius > 0 && chart.slices.length > 1
                        width: Math.min(4, parent.width); height: parent.height
                        x: index === 0 ? parent.width - width : 0
                        color: parent.color
                    }
                    opacity: chart.hover < 0 || chart.hover === index ? 1 : 0.5
                    Behavior on opacity { NumberAnimation { duration: 200 } }
                    MouseArea { anchors.fill: parent; hoverEnabled: true; onEntered: chart.hover = index; onExited: if (chart.hover === index) chart.hover = -1 }
                }
            }
        }
    }
    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
    ChartLegend {
        Layout.fillWidth: true
        keys: chart.slices.map(s => s.label)
        colors: chart.colors
        toggles: false
        suffixes: chart.slices.map(s => s.missing ? "No data" : chart.total ? (100 * Math.max(0, s.value) / chart.total).toFixed(1) + "%" : "")
    }
}

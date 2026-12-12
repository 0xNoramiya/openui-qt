// SPDX-License-Identifier: MIT
// MetricIndicatorInline(value, subtext?, trend?: {direction, value})
import QtQuick
import OpenUI

Flow {
    id: root
    property var node
    property var props
    property var ui
    spacing: 4
    readonly property var trend: props.trend ?? null
    OText { text: root.props.value ?? ""; medium: true; wrapMode: Text.NoWrap }
    OText {
        visible: root.trend !== null
        text: root.trend ? (root.trend.direction === "down" ? "-" : "+") + Math.abs(root.trend.value ?? 0) + "%" : ""
        color: root.trend && root.trend.direction === "down" ? Theme.dangerText : Theme.successText
        font.pixelSize: Theme.fontS; wrapMode: Text.NoWrap
        height: parent.children[0].height
    }
    OText { visible: !!root.props.subtext; text: root.props.subtext ?? ""; color: Theme.textSecondary; font.pixelSize: Theme.fontS; height: parent.children[0].height }
}

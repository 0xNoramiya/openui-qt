// SPDX-License-Identifier: MIT
// MetricIndicatorWithStrikethrough(value, subtext?, previousValue?, trend?)
import QtQuick
import QtQuick.Layouts
import OpenUI

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    spacing: 2
    readonly property var trend: props.trend ?? null
    RowLayout {
        spacing: 6
        OText { text: root.props.value ?? ""; medium: true; wrapMode: Text.NoWrap; Layout.alignment: Qt.AlignBottom }
        OText { visible: !!root.props.previousValue; text: root.props.previousValue ?? ""; font.strikeout: true; color: Theme.textSecondary; font.pixelSize: Theme.fontS; Layout.alignment: Qt.AlignBottom }
        OText {
            visible: root.trend !== null
            text: root.trend ? (root.trend.direction === "down" ? "-" : "+") + Math.abs(root.trend.value ?? 0) + "%" : ""
            color: root.trend && root.trend.direction === "down" ? Theme.dangerText : Theme.successText
            font.pixelSize: Theme.fontS; Layout.alignment: Qt.AlignBottom
        }
    }
    OText { Layout.fillWidth: true; visible: !!root.props.subtext; text: root.props.subtext ?? ""; color: Theme.textSecondary; font.pixelSize: Theme.fontS }
}

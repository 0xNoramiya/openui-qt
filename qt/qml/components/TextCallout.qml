// SPDX-License-Identifier: MIT
// TextCallout(variant?: neutral | info | warning | success | danger, title?, description?)
import QtQuick
import QtQuick.Layouts
import OpenUI

Item {
    id: root
    property var node
    property var props
    property var ui
    readonly property string variant: props.variant ?? "neutral"
    implicitWidth: column.implicitWidth + 18
    implicitHeight: column.implicitHeight
    Rectangle { width: 2; height: parent.height; color: Theme.statusBorder(root.variant) }
    ColumnLayout {
        id: column
        x: 18
        width: root.width - 18
        spacing: 0
        OText {
            Layout.fillWidth: true
            text: root.props.title ?? ""
            visible: text !== ""
            medium: true
            color: Theme.statusText(root.variant)
        }
        OText {
            Layout.fillWidth: true
            text: root.props.description ?? ""
            visible: text !== ""
        }
    }
}

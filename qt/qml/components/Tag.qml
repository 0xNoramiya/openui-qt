// SPDX-License-Identifier: MIT
// Tag(text, icon?, size?: sm | md | lg, variant?: neutral | info | success | warning | danger)
import QtQuick
import QtQuick.Layouts
import OpenUI

Rectangle {
    id: root
    property var node
    property var props
    property var ui
    property var overrides: ({})
    readonly property string size: overrides.size ?? props.size ?? "md"
    readonly property string variant: overrides.variant ?? props.variant ?? "neutral"
    readonly property bool onImage: overrides.onImage === true
    readonly property var iconProps: props.icon && props.icon.props ? props.icon.props : null
    implicitHeight: size === "sm" ? 24 : size === "lg" ? 36 : 32
    implicitWidth: row.implicitWidth + 2 * (size === "sm" ? 6 : size === "lg" ? 12 : 8)
    radius: size === "lg" ? 8 : 6
    color: onImage ? "#66000000" : Theme.statusBg(variant)
    RowLayout {
        id: row
        anchors.centerIn: parent
        width: Math.min(implicitWidth, root.width - 2 * (root.size === "sm" ? 6 : root.size === "lg" ? 12 : 8))
        spacing: root.size === "sm" ? 4 : 6
        IconGlyph {
            visible: root.iconProps !== null
            path: root.iconProps ? Icons.path(root.iconProps.name ?? "", root.iconProps.category ?? "") : ""
            size: 14; strokeWidth: 2.5
            color: label.color
        }
        OText {
            id: label
            Layout.fillWidth: true
            text: root.props.text ?? ""
            wrapMode: Text.NoWrap
            elide: Text.ElideRight
            font.pixelSize: Theme.fontS
            cssLineHeight: 1.25
            color: root.onImage ? "white" : Theme.statusText(root.variant)
        }
    }
}

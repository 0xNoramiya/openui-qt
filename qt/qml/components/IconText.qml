// SPDX-License-Identifier: MIT
// IconText(icon, iconVariant?, iconSize?, title, subtitle?, bold?, layout?): a 36px icon badge
// beside (or above) a title and subtitle. iconSize is ignored, as in react-ui.
import QtQuick
import QtQuick.Layouts
import OpenUI

GridLayout {
    id: root
    property var node
    property var props
    property var ui
    property var overrides: ({})
    readonly property bool vertical: props.layout === "vertical"
    readonly property string variant: ["info", "success", "warning", "danger", "inverted"].indexOf(props.iconVariant) >= 0 ? props.iconVariant : "neutral"
    readonly property var iconProps: props.icon && props.icon.props ? props.icon.props : null
    flow: vertical ? GridLayout.TopToBottom : GridLayout.LeftToRight
    columns: vertical ? 1 : 2
    columnSpacing: 12; rowSpacing: 12
    Rectangle {
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: root.vertical ? 0 : 2
        implicitWidth: 36; implicitHeight: 36; radius: 8
        color: root.variant === "neutral" ? Theme.highlight : root.variant === "inverted" ? Theme.invertedBackground : Theme.statusBg(root.variant)
        IconGlyph {
            anchors.centerIn: parent
            size: 16
            path: root.iconProps ? Icons.path(root.iconProps.name ?? "", root.iconProps.category ?? "") : ""
            color: root.variant === "neutral" ? Theme.text : root.variant === "inverted" ? Theme.background : Theme.statusText(root.variant)
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        OMarkdown {
            Layout.fillWidth: true
            text: root.props.title ?? ""
            medium: root.props.bold === true
            font.pixelSize: root.vertical ? Theme.fontM : Theme.fontS
            color: root.overrides.color ?? Theme.text
            maximumLineCount: root.overrides.singleLine ? 1 : undefined
            elide: root.overrides.singleLine ? Text.ElideRight : Text.ElideNone
        }
        OMarkdown {
            Layout.fillWidth: true
            visible: !!root.props.subtitle
            text: root.props.subtitle ?? ""
            font.pixelSize: Theme.fontS
            color: root.overrides.subColor ?? Theme.textSecondary
            maximumLineCount: root.overrides.singleLine ? 1 : undefined
            elide: root.overrides.singleLine ? Text.ElideRight : Text.ElideNone
        }
    }
}

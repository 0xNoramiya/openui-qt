// SPDX-License-Identifier: MIT
// Text/BoldText: value + optional subtext; "metric" subtext is green for "+…", red for "-…".
import QtQuick
import QtQuick.Layouts
import OpenUI

ColumnLayout {
    id: root
    property var props
    property var overrides: ({})
    property bool boldValue: false
    readonly property string size: overrides.size ?? props.size ?? "sm"
    readonly property string subtext: props.subtext ?? ""
    spacing: 0
    OMarkdown {
        Layout.fillWidth: true
        text: root.props.value ?? ""
        medium: root.boldValue
        lineHeightMode: Text.FixedHeight
        lineHeight: Math.round(font.pixelSize * 1.5)
        font.pixelSize: root.size === "xs" ? Theme.fontS : root.size === "lg" ? Theme.fontL : Theme.fontM
        color: root.overrides.color ?? Theme.text
    }
    OMarkdown {
        Layout.fillWidth: true
        visible: root.subtext !== ""
        text: root.subtext
        lineHeightMode: Text.FixedHeight
        lineHeight: Math.round(font.pixelSize * 1.5)
        font.pixelSize: root.size === "md" || root.size === "lg" ? Theme.fontM : Theme.fontS
        color: root.props.subtextVariant === "metric" && root.subtext.startsWith("+") ? Theme.successText
             : root.props.subtextVariant === "metric" && root.subtext.startsWith("-") ? Theme.dangerText
             : (root.overrides.subColor ?? Theme.textSecondary)
    }
}

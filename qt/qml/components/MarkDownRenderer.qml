// SPDX-License-Identifier: MIT
// MarkDownRenderer(textMarkdown, variant?: clear | card | sunk)
import QtQuick
import OpenUI

Item {
    id: root
    property var node
    property var props
    property var ui
    readonly property string variant: props.variant ?? "clear"
    readonly property int pad: variant === "clear" ? 0 : 16
    implicitWidth: md.implicitWidth + 2 * pad
    implicitHeight: md.implicitHeight + 2 * pad
    Rectangle {
        anchors.fill: parent
        visible: root.variant !== "clear"
        radius: Theme.radiusM
        color: root.variant === "card" ? Theme.foreground : Theme.sunk
    }
    OMarkdown {
        id: md
        x: root.pad; y: root.pad
        width: root.width - 2 * root.pad
        text: root.props.textMarkdown ?? ""
    }
}

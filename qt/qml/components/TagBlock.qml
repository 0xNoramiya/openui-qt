// SPDX-License-Identifier: MIT
// TagBlock(tags: string[], size?): neutral tags in a wrapping row.
import QtQuick
import OpenUI

Flow {
    id: root
    property var node
    property var props
    property var ui
    property var overrides: ({})
    readonly property string size: overrides.size ?? props.size ?? "md"
    spacing: 8
    Repeater {
        model: root.props.tags ? Array.prototype.slice.call(root.props.tags) : []
        delegate: Rectangle {
            required property var modelData
            implicitHeight: root.size === "sm" ? 24 : root.size === "lg" ? 36 : 32
            implicitWidth: Math.min(t.implicitWidth + 2 * (root.size === "sm" ? 6 : root.size === "lg" ? 12 : 8), root.width)
            radius: root.size === "lg" ? 8 : 6
            color: Theme.sunk
            OText {
                id: t
                anchors.centerIn: parent
                width: Math.min(implicitWidth, parent.width - 12)
                text: String(parent.modelData)
                wrapMode: Text.NoWrap; elide: Text.ElideRight
                font.pixelSize: Theme.fontS; cssLineHeight: 1.25
            }
        }
    }
}

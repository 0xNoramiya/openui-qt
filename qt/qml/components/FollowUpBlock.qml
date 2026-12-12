// SPDX-License-Identifier: MIT
// FollowUpBlock(items: FollowUpItem[]): clickable suggestions; a click sends the text.
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import OpenUI
import "../private/nodes.js" as Nodes

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    spacing: 0
    readonly property var items: Nodes.list(props.items)
    Repeater {
        model: root.items
        delegate: T.AbstractButton {
            id: item
            required property var modelData
            required property int index
            Layout.fillWidth: true
            hoverEnabled: true
            topPadding: 10; bottomPadding: 10
            Accessible.role: Accessible.Button
            Accessible.name: modelData.props.text ?? ""
            background: Item {
                Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border; visible: item.index > 0 }
            }
            contentItem: RowLayout {
                spacing: 8
                IconGlyph { path: Icons.path("corner-down-right"); size: 16; color: item.hovered ? Theme.text : Theme.textSecondary }
                OText { Layout.fillWidth: true; text: item.modelData.props.text ?? ""; color: item.hovered ? Theme.text : Theme.textSecondary }
            }
            onClicked: root.ui.triggerAction(String(modelData.props.text ?? ""))
        }
    }
}

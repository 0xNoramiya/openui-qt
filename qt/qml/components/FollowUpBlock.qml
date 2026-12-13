// SPDX-License-Identifier: MIT
// FollowUpBlock(items: FollowUpItem[]): clickable suggestions; a click sends the text.
// As react-ui draws it (followUpBlock.css, followUpItem.css): a "Related Queries" header with a
// rule below it, then one full-width row per suggestion, ruled between rows.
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
    // Header: secondary text, padding space-s above and below, a border under it, then space-m.
    OText {
        Layout.fillWidth: true
        Layout.bottomMargin: 12
        topPadding: 8; bottomPadding: 8
        text: "Related Queries"
        color: Theme.textSecondary
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
    }
    Repeater {
        model: root.items
        delegate: T.AbstractButton {
            id: item
            required property var modelData
            required property int index
            Layout.fillWidth: true
            hoverEnabled: true
            topPadding: 8; bottomPadding: 8
            Accessible.role: Accessible.Button
            Accessible.name: modelData.props.text ?? ""
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            background: Item {
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border; visible: item.index < root.items.length - 1 }
            }
            contentItem: OText { text: item.modelData.props.text ?? ""; color: Theme.text }
            onClicked: root.ui.triggerAction(String(modelData.props.text ?? ""))
        }
    }
}

// SPDX-License-Identifier: MIT
// ListBlock(items: ListItem[], variant?: number | image, size?: default | small). An item with an
// action is clickable and sends its title.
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
    property var overrides: ({})
    readonly property bool small: (overrides.size ?? props.size) === "small"
    readonly property bool image: props.variant === "image"
    readonly property var items: Nodes.list(props.items)
    readonly property bool anySubtitle: items.some(n => !!n.props.subtitle)
    spacing: small ? 12 : 18
    Repeater {
        model: root.items
        delegate: T.AbstractButton {
            id: item
            required property var modelData
            required property int index
            readonly property var p: modelData.props
            readonly property bool clickable: !!p.action
            readonly property bool last: index === root.items.length - 1
            Layout.fillWidth: true
            enabled: clickable
            hoverEnabled: clickable
            bottomPadding: clickable && !last ? 12 : 0
            Accessible.role: clickable ? Accessible.Button : Accessible.ListItem
            Accessible.name: p.title ?? ""
            background: Rectangle {
                color: "transparent"
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border; visible: item.clickable && !item.last }
            }
            contentItem: RowLayout {
                spacing: root.small ? 10 : 12
                Rectangle {
                    readonly property int sz: root.anySubtitle ? (root.small ? 36 : 40) : (root.small ? 20 : 24)
                    Layout.preferredWidth: sz; Layout.preferredHeight: sz
                    Layout.alignment: item.p.subtitle ? Qt.AlignTop : Qt.AlignVCenter
                    Layout.topMargin: root.anySubtitle ? 4 : 0
                    radius: root.anySubtitle ? 8 : 6
                    color: item.hovered ? Theme.highlightStrong : Theme.sunk
                    scale: item.hovered ? 1.1 : 1
                    Behavior on scale { NumberAnimation { duration: 150 } }
                    clip: true
                    OText {
                        anchors.centerIn: parent
                        visible: !root.image
                        text: item.index + 1
                        color: Theme.textSecondary
                        font.pixelSize: root.small ? Theme.fontS : Theme.fontM
                        cssLineHeight: 1.25
                    }
                    Image {
                        anchors.fill: parent
                        visible: root.image
                        source: root.image && item.p.image ? item.p.image.src ?? "" : ""
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: item.p.subtitle ? Qt.AlignTop : Qt.AlignVCenter
                    spacing: 0
                    OText { Layout.fillWidth: true; text: item.p.title ?? ""; font.pixelSize: root.small ? Theme.fontS : Theme.fontM }
                    OText { Layout.fillWidth: true; visible: !!item.p.subtitle; text: item.p.subtitle ?? ""; color: Theme.textSecondary; font.pixelSize: root.small ? Theme.fontS : Theme.fontM }
                }
                RowLayout {
                    visible: item.clickable
                    spacing: 4
                    OText { visible: !!item.p.actionLabel; text: item.p.actionLabel ?? ""; color: item.hovered ? Theme.text : Theme.textSecondary; wrapMode: Text.NoWrap }
                    IconGlyph { path: Icons.path("chevron-right"); size: 16; color: item.hovered ? Theme.text : Theme.textSecondary }
                }
            }
            onClicked: root.ui.triggerAction(p.title ?? "", p.action)
        }
    }
}

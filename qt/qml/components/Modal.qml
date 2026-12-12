// SPDX-License-Identifier: MIT
// Modal(title, open?: $binding<boolean>, children, size?: sm | md | lg). Opened by state (e.g.
// @Set($open, true)); the close button, Escape and the scrim write false back.
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import OpenUI

Item {
    id: root
    property var node
    property var props
    property var ui
    readonly property var field: ui ? ui.stateField("open", props.open) : null
    readonly property bool isOpen: field ? field.value === true || field.value === "true" : false
    implicitWidth: 0
    implicitHeight: 0

    T.Popup {
        id: dialog
        parent: T.Overlay.overlay
        visible: root.isOpen
        modal: true
        focus: true
        closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutside
        readonly property real maxW: parent ? parent.width * 0.9 : 720
        width: Math.min(root.props.size === "sm" ? 400 : root.props.size === "lg" ? 720 : 560, maxW)
        height: Math.min(implicitHeight, parent ? parent.height * 0.85 : 600)
        x: parent ? (parent.width - width) / 2 : 0
        y: parent ? (parent.height - height) / 2 : 0
        padding: 0
        onClosed: if (root.isOpen && root.field) root.field.setValue(false)
        T.Overlay.modal: Rectangle { color: Theme.overlay }
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 150; easing.type: Easing.OutCubic } }
        background: Rectangle { radius: 12; color: Theme.foreground; border.width: 1; border.color: Theme.border }
        Accessible.role: Accessible.Dialog
        Accessible.name: root.props.title ?? ""
        contentItem: ColumnLayout {
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 12
                OText { Layout.fillWidth: true; text: root.props.title ?? ""; medium: true }
                T.AbstractButton {
                    implicitWidth: 28; implicitHeight: 28
                    hoverEnabled: true
                    Accessible.name: "Close"
                    background: Rectangle { radius: 6; color: "transparent" }
                    contentItem: IconGlyph { path: Icons.path("x"); size: 18; color: parent.hovered ? Theme.text : Theme.textSecondary }
                    onClicked: dialog.close()
                }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
            Flickable {
                Layout.fillWidth: true
                Layout.fillHeight: true
                implicitHeight: body.implicitHeight + 24
                contentHeight: body.implicitHeight + 24
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                NodeColumn {
                    id: body
                    x: 12; y: 12
                    width: parent.width - 24
                    spacing: 12
                    nodes: root.isOpen ? root.props.children : null
                }
            }
        }
    }
}

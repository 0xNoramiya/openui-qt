// SPDX-License-Identifier: MIT
// Callout(variant, title, description, visible?: $binding<boolean>). No fill: a 2px coloured
// left rule. "error" renders as warning (react-ui). A bound callout shows while its $variable is
// true and dismisses itself after 3 s; an unbound one always shows.
import QtQuick
import QtQuick.Layouts
import OpenUI

Item {
    id: root
    property var node
    property var props
    property var ui

    readonly property var field: ui ? ui.stateField("visible", props.visible) : null
    readonly property bool bound: field ? field.isReactive : false
    readonly property bool shown: !bound || field.value === true || field.value === "true"
    readonly property string variant: props.variant === "error" ? "warning"
                                      : ["info", "warning", "success", "neutral"].indexOf(props.variant) >= 0 ? props.variant : "info"
    visible: shown || fade.running
    implicitWidth: column.implicitWidth + 16
    implicitHeight: visible ? column.implicitHeight : 0

    Timer {
        running: root.bound && root.shown
        interval: 3000
        onTriggered: fade.start()
    }
    NumberAnimation {
        id: fade
        target: root; property: "opacity"; from: 1; to: 0; duration: 400; easing.type: Easing.InQuad
        onFinished: { root.field.setValue(false); root.opacity = 1 }
    }
    Rectangle { width: 2; height: parent.height; color: Theme.statusBorder(root.variant) }
    ColumnLayout {
        id: column
        x: 16
        width: root.width - 16
        spacing: 0
        OText {
            Layout.fillWidth: true
            text: root.props.title ?? ""
            visible: text !== ""
            medium: true
            color: Theme.statusText(root.variant)
        }
        OMarkdown {
            Layout.fillWidth: true
            text: root.props.description ?? ""
            visible: text !== ""
        }
    }
}

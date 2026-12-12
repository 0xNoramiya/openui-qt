// SPDX-License-Identifier: MIT
// Select(name, items, placeholder?, rules?, value?: $binding<string>, size?): a trigger with the
// chosen label (or the placeholder) and a popup list. Validates on selection.
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import OpenUI
import "../private/nodes.js" as Nodes

Item {
    id: root
    property var node
    property var props
    property var ui

    readonly property var field: ui ? ui.stateField(props.name ?? "", props.value) : null
    readonly property string current: field && field.value !== undefined && field.value !== null ? String(field.value) : ""
    readonly property var options: Nodes.list(props.items).map(n => n.props).filter(p => !!p.value)
                                   .map(p => ({ value: String(p.value), label: p.label || String(p.value) }))
    readonly property string currentLabel: { const o = options.find(o => o.value === current); return o ? o.label : "" }
    readonly property string size: props.size === "small" ? "sm" : props.size === "large" ? "lg" : "md"
    readonly property bool disabled: ui ? ui.isStreaming : true
    implicitWidth: trigger.implicitWidth
    implicitHeight: trigger.implicitHeight

    FieldRegistration {
        id: registration
        validation: root.ui ? root.ui.formValidation : null
        name: root.props.name ?? ""
        rules: root.props.rules
        active: !root.disabled
        getValue: function () { return root.field ? root.field.value : undefined }
    }

    T.AbstractButton {
        id: trigger
        width: root.width
        enabled: !root.disabled
        hoverEnabled: true
        implicitHeight: root.size === "sm" ? 32 : root.size === "lg" ? 40 : 36
        implicitWidth: row.implicitWidth + 24
        Accessible.role: Accessible.ComboBox
        Accessible.name: root.currentLabel || (root.props.placeholder || "Select...")
        background: Rectangle {
            radius: root.size === "sm" ? 7 : root.size === "lg" ? 10 : 8
            color: trigger.hovered || popup.opened ? Theme.highlight : Theme.highlightSubtle
            border.width: 1
            border.color: trigger.visualFocus ? Theme.accent : trigger.hovered || popup.opened ? Theme.borderInteractive : Theme.border
        }
        contentItem: RowLayout {
            id: row
            spacing: 8
            OText {
                Layout.fillWidth: true
                text: root.currentLabel || (root.props.placeholder || "Select...")
                color: !trigger.enabled ? Theme.textTertiary : root.currentLabel ? Theme.text : Theme.textSecondary
                elide: Text.ElideRight
                wrapMode: Text.NoWrap
                font.pixelSize: root.size === "sm" ? Theme.fontS : Theme.fontM
            }
            IconGlyph {
                path: Icons.path("chevron-down")
                size: 16
                color: Theme.text
                rotation: popup.opened ? 180 : 0
                Behavior on rotation { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
            }
        }
        leftPadding: 12; rightPadding: 12
        onClicked: popup.opened ? popup.close() : popup.open()
    }
    T.Popup {
        id: popup
        y: trigger.height + 2
        width: Math.max(trigger.width, 160)
        padding: 4
        implicitHeight: Math.min(list.contentHeight + 8, 372)
        background: Rectangle {
            radius: 14
            color: Theme.dark ? Qt.lighter(Theme.foreground, 1.12) : Theme.foreground
            border.width: 1
            border.color: Theme.border
        }
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 180; easing.type: Easing.OutCubic } }
        contentItem: ListView {
            id: list
            clip: true
            model: root.options
            boundsBehavior: Flickable.StopAtBounds
            delegate: T.ItemDelegate {
                required property var modelData
                required property int index
                width: list.width
                height: 32
                hoverEnabled: true
                background: Rectangle {
                    radius: 10
                    color: parent.hovered || modelData.value === root.current ? Theme.highlight : "transparent"
                }
                contentItem: RowLayout {
                    OText {
                        Layout.fillWidth: true
                        text: modelData.label
                        color: Theme.textSecondary
                        elide: Text.ElideRight
                        wrapMode: Text.NoWrap
                    }
                    IconGlyph { visible: modelData.value === root.current; path: Icons.path("check"); size: 14; color: Theme.text }
                }
                leftPadding: 16; rightPadding: 8
                onClicked: {
                    popup.close()
                    if (modelData.value === root.current) return
                    if (root.field) root.field.setValue(modelData.value)
                    registration.validate(modelData.value)
                }
            }
        }
    }
}

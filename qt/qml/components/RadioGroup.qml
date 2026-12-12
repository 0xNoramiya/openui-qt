// SPDX-License-Identifier: MIT
// RadioGroup(name, items, defaultValue?, rules?, value?: $binding<string>)
import QtQuick
import QtQuick.Layouts
import OpenUI
import "../private/nodes.js" as Nodes

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    spacing: 6
    visible: items.length > 0

    readonly property var field: ui ? ui.stateField(props.name ?? "", props.value) : null
    readonly property var items: Nodes.list(props.items).map(n => n.props)
    readonly property string current: String(field && field.value !== undefined && field.value !== null ? field.value : (props.defaultValue ?? ""))
    readonly property bool disabled: ui ? ui.isStreaming : true
    FieldRegistration {
        id: registration
        validation: root.ui ? root.ui.formValidation : null
        name: root.props.name ?? ""
        rules: root.props.rules
        active: !root.disabled
        getValue: function () { return root.field ? root.field.value : undefined }
    }
    Repeater {
        model: root.items
        delegate: ChoiceRow {
            required property var modelData
            Layout.fillWidth: true
            kind: "radio"
            label: modelData.label ?? ""
            description: modelData.description ?? ""
            selected: String(modelData.value) === root.current
            enabled: !root.disabled
            onPicked: {
                if (root.field) root.field.setValue(modelData.value)
                registration.validate(modelData.value)
            }
        }
    }
}

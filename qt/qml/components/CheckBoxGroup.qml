// SPDX-License-Identifier: MIT
// CheckBoxGroup(name, items, rules?, value?: $binding<Record<string, boolean>>). Each toggle writes
// the whole map (defaults included) and validates it.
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
    readonly property bool disabled: ui ? ui.isStreaming : true
    function aggregate() {
        const stored = field && field.value && typeof field.value === "object" ? field.value : {}
        const out = {}
        for (const it of items) out[it.name] = stored[it.name] ?? it.defaultChecked ?? false
        return out
    }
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
            kind: "checkbox"
            label: modelData.label ?? ""
            description: modelData.description ?? ""
            selected: root.aggregate()[modelData.name] === true
            enabled: !root.disabled
            onPicked: {
                const next = root.aggregate()
                next[modelData.name] = !selected
                if (root.field) root.field.setValue(next)
                registration.validate(next)
            }
        }
    }
}

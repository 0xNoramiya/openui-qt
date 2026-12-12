// SPDX-License-Identifier: MIT
// SwitchGroup(name, items, variant?: clear | card | sunk, value?: $binding<Record<string, boolean>>).
// No validation.
import QtQuick
import QtQuick.Layouts
import OpenUI
import "../private/nodes.js" as Nodes

Item {
    id: root
    property var node
    property var props
    property var ui
    readonly property string variant: props.variant ?? "clear"
    readonly property int pad: variant === "clear" ? 0 : 12
    readonly property var field: ui ? ui.stateField(props.name ?? "", props.value) : null
    readonly property var items: Nodes.list(props.items).map(n => n.props)
    readonly property bool disabled: ui ? ui.isStreaming : true
    visible: items.length > 0
    implicitWidth: column.implicitWidth + 2 * pad
    implicitHeight: column.implicitHeight + 2 * pad
    function aggregate() {
        const stored = field && field.value && typeof field.value === "object" ? field.value : {}
        const out = {}
        for (const it of items) out[it.name] = stored[it.name] ?? it.defaultChecked ?? false
        return out
    }
    Rectangle {
        anchors.fill: parent
        visible: root.variant !== "clear"
        radius: 12
        color: root.variant === "sunk" ? Theme.sunk : "transparent"
        border.width: 1
        border.color: Theme.border
    }
    ColumnLayout {
        id: column
        x: root.pad; y: root.pad
        width: root.width - 2 * root.pad
        spacing: 6
        Repeater {
            model: root.items
            delegate: ChoiceRow {
                required property var modelData
                Layout.fillWidth: true
                kind: "switch"
                label: modelData.label ?? ""
                description: modelData.description ?? ""
                selected: root.aggregate()[modelData.name] === true
                enabled: !root.disabled
                onPicked: {
                    const next = root.aggregate()
                    next[modelData.name] = !selected
                    if (root.field) root.field.setValue(next)
                }
            }
        }
    }
}

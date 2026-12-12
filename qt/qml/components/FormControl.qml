// SPDX-License-Identifier: MIT
// FormControl(label, input, hint?): label (a "*" when rules.required), the input, then the error
// (with an alert icon) or the hint.
import QtQuick
import QtQuick.Layouts
import OpenUI

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    spacing: 8

    readonly property var inputProps: props.input && props.input.props ? props.input.props : null
    readonly property string fieldName: {
        const n = inputProps ? inputProps.name : undefined
        return n && typeof n === "object" && n.name !== undefined ? String(n.name) : (n ?? "")
    }
    readonly property bool required: !!(inputProps && inputProps.rules && inputProps.rules.required === true)
    readonly property string error: ui && ui.formValidation ? (ui.formValidation.errors[fieldName] ?? "") : ""

    OText {
        Layout.fillWidth: true
        text: (root.props.label ?? "") + (root.required ? " *" : "")
        color: ui && ui.isStreaming ? Theme.textTertiary : Theme.text
    }
    RenderNode {
        Layout.fillWidth: true
        node: root.props.input ?? null
    }
    RowLayout {
        visible: root.error !== "" || !!root.props.hint
        spacing: 6
        IconGlyph { visible: root.error !== ""; path: Icons.path("circle-alert"); size: 14; color: Theme.dangerText; Layout.alignment: Qt.AlignTop; Layout.topMargin: 3 }
        OText {
            Layout.fillWidth: true
            text: root.error !== "" ? root.error : (root.props.hint ?? "")
            color: root.error !== "" ? Theme.dangerText : Theme.textSecondary
            font.pixelSize: Theme.fontS
        }
    }
}

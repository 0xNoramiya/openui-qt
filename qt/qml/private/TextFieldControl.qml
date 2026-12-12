// SPDX-License-Identifier: MIT
// The field behind Input and TextArea (react-ui genui-lib/Input): writes on every keystroke,
// clears its error on focus and change, validates on blur, disabled while streaming. The shown
// text follows the store only while unfocused, so a re-render never disturbs typing.
import QtQuick
import QtQuick.Controls.Basic as T
import OpenUI

Item {
    id: root
    property var props
    property var ui
    property bool multiline: false

    readonly property var field: ui ? ui.stateField(props.name ?? "", props.value) : null
    readonly property string storeText: field && field.value !== undefined && field.value !== null ? String(field.value) : ""
    implicitWidth: 200
    implicitHeight: loader.item ? loader.item.implicitHeight : Theme.controlHeight

    FieldRegistration {
        id: registration
        validation: root.ui ? root.ui.formValidation : null
        name: root.props.name ?? ""
        rules: root.props.rules
        active: root.ui ? !root.ui.isStreaming : false
        getValue: function () { return root.field ? root.field.value : undefined }
    }
    /// Keys that would change the text (refused while streaming).
    function isEdit(e) {
        if (e.text !== "" && !(e.modifiers & Qt.ControlModifier)) return true
        if (e.key === Qt.Key_Backspace || e.key === Qt.Key_Delete) return true
        return e.matches(StandardKey.Paste) || e.matches(StandardKey.Cut) || e.matches(StandardKey.Undo) || e.matches(StandardKey.Redo)
    }
    function edited(text) {
        if (field) field.setValue(text)
        if (registration.hasRules) registration.clearError()
    }
    function focused(on) {
        if (on) registration.clearError()
        else registration.validate(loader.item.text)
    }

    component Frame: Rectangle {
        property Item control
        radius: root.multiline ? 12 : 8
        readonly property bool locked: !control.enabled || control.locked
        color: !locked ? Theme.highlightSubtle : Theme.sunk
        border.width: 1
        border.color: locked && !control.activeFocus ? Theme.border : control.activeFocus ? Theme.borderEmphasis : Theme.borderInteractive
        Rectangle {  // the 2.5px focus ring
            anchors.fill: parent
            anchors.margins: -2.5
            radius: parent.radius + 2.5
            color: "transparent"
            border.width: 2.5
            border.color: Theme.border
            visible: parent.control.activeFocus
        }
    }

    Loader {
        id: loader
        width: root.width
        sourceComponent: root.multiline ? area : line
    }
    Component {
        id: line
        T.TextField {
            id: input
            readonly property bool locked: root.ui ? root.ui.isStreaming : true
            // Locked while streaming. Not disabled or readOnly: both would move focus or the
            // cursor; edits are refused at the keyboard instead.
            Keys.onPressed: event => { if (locked && root.isEdit(event)) event.accepted = true }
            placeholderText: root.props.placeholder ?? ""
            echoMode: root.props.type === "password" ? TextInput.Password : TextInput.Normal
            inputMethodHints: root.props.type === "email" ? Qt.ImhEmailCharactersOnly
                            : root.props.type === "number" ? Qt.ImhFormattedNumbersOnly
                            : root.props.type === "url" ? Qt.ImhUrlCharactersOnly : Qt.ImhNone
            color: !locked ? Theme.text : Theme.textTertiary
            placeholderTextColor: Theme.textSecondary
            selectionColor: Theme.alpha(Theme.accent, 0.3)
            selectedTextColor: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontM
            font.weight: Theme.weightRegular
            implicitHeight: 36
            leftPadding: 12; rightPadding: 12; topPadding: 6; bottomPadding: 6
            Accessible.name: root.props.placeholder ?? root.props.name ?? ""
            background: Frame { control: input }
            Component.onCompleted: text = root.storeText
            Connections {
                target: root
                function onStoreTextChanged() { if (!input.activeFocus && input.text !== root.storeText) input.text = root.storeText }
            }
            onTextEdited: root.edited(text)
            onActiveFocusChanged: root.focused(activeFocus)

        }
    }
    Component {
        id: area
        T.TextArea {
            id: input
            readonly property bool locked: root.ui ? root.ui.isStreaming : true
            // Locked while streaming. Not disabled or readOnly: both would move focus or the
            // cursor; edits are refused at the keyboard instead.
            Keys.onPressed: event => { if (locked && root.isEdit(event)) event.accepted = true }
            placeholderText: root.props.placeholder ?? ""
            wrapMode: TextEdit.Wrap
            color: !locked ? Theme.text : Theme.textTertiary
            placeholderTextColor: Theme.textSecondary
            selectionColor: Theme.alpha(Theme.accent, 0.3)
            selectedTextColor: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontM
            font.weight: Theme.weightRegular
            topPadding: 8; bottomPadding: 8; leftPadding: 12; rightPadding: 12
            readonly property int rows: root.props.rows || 3
            implicitHeight: Math.max(contentHeight + topPadding + bottomPadding, rows * 24 + 18)
            background: Frame { control: input }
            Component.onCompleted: text = root.storeText
            Connections {
                target: root
                function onStoreTextChanged() { if (!input.activeFocus && input.text !== root.storeText) input.text = root.storeText }
            }
            // TextArea has no textEdited: user edits are the changes made while focused.
            onTextChanged: if (activeFocus && text !== root.storeText) root.edited(text)
            onActiveFocusChanged: root.focused(activeFocus)

        }
    }
}

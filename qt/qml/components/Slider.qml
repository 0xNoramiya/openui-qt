// SPDX-License-Identifier: MIT
// Slider(name, variant, min, max, step?, defaultValue?, label?, rules?, value?: $binding<number[]>).
// The value is a number array (two entries: a range). Changes commit after 200 ms.
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import OpenUI
import "../private/selection.js" as S

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    spacing: 0

    readonly property var field: ui ? ui.stateField(props.name ?? "", props.value) : null
    readonly property real min: typeof props.min === "number" ? props.min : 0
    readonly property real max: typeof props.max === "number" ? props.max : 100
    readonly property bool streaming: ui ? ui.isStreaming : true
    readonly property bool discrete: props.variant === "discrete" && !streaming
    readonly property real step: discrete ? (props.step ?? 1) : Math.max(1, props.step ?? 1)
    readonly property var shown: {
        const v = S.list(field ? field.value : undefined)
        if (v && v.length) return v.map(Number)
        const d = S.list(props.defaultValue)
        if (d && d.length) return d.map(Number)
        return [min]
    }
    readonly property bool isRange: shown.length >= 2
    property var pending: null
    readonly property var values: pending ?? shown

    FieldRegistration {
        id: registration
        validation: root.ui ? root.ui.formValidation : null
        name: root.props.name ?? ""
        rules: root.props.rules
        active: !root.streaming
        getValue: function () { return root.field ? root.field.value : undefined }
    }
    function change(vals) {
        pending = vals.slice().sort((a, b) => a - b)
        commit.restart()
    }
    Timer {
        id: commit
        interval: 200
        onTriggered: {
            const vals = root.pending
            root.pending = null
            if (!vals) return
            if (root.field) root.field.setValue(vals)
            registration.validate(vals[0])
        }
    }
    Component.onDestruction: if (commit.running) { commit.stop(); commit.triggered() }

    function compact(n) { return Math.abs(n) >= 1000 ? (n / 1000).toFixed(1).replace(/\.0$/, "") + "k" : String(n) }

    RowLayout {
        Layout.fillWidth: true
        Layout.bottomMargin: 14
        OText { Layout.fillWidth: true; Layout.topMargin: 6; text: root.props.label ?? root.props.name ?? ""; cssLineHeight: 1.25 }
        Repeater {
            model: root.streaming ? 0 : root.values.length
            delegate: T.TextField {
                required property int index
                implicitWidth: root.isRange ? 64 : 80
                implicitHeight: 36
                horizontalAlignment: TextInput.AlignRight
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontM
                color: Theme.text
                leftPadding: 8; rightPadding: 8
                text: String(root.values[index])
                validator: DoubleValidator {}
                background: Rectangle { radius: 8; color: Theme.highlightSubtle; border.width: 1; border.color: parent.activeFocus ? Theme.borderEmphasis : Theme.borderInteractive }
                onEditingFinished: {
                    const n = Number(text)
                    if (isNaN(n) || n < root.min || n > root.max) return
                    const next = root.values.slice()
                    next[index] = n
                    root.change(next)
                }
            }
        }
    }
    Item {
        Layout.fillWidth: true
        implicitHeight: 20
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width; height: 10; radius: 6
            color: Theme.sunk
        }
        Loader {
            anchors.fill: parent
            sourceComponent: root.isRange ? rangeSlider : singleSlider
        }
        Component {
            id: singleSlider
            T.Slider {
                id: s
                from: root.min; to: root.max; stepSize: root.step; snapMode: T.Slider.SnapAlways
                value: root.values[0]
                enabled: !root.streaming
                opacity: enabled ? 1 : 0.5
                onMoved: root.change([value])
                background: Rectangle {
                    x: 0; y: (s.height - 10) / 2
                    width: s.handle.x + s.handle.width / 2; height: 10; radius: 6
                    color: s.value > root.min ? Theme.accent : "transparent"
                }
                handle: Thumb { x: s.visualPosition * (s.availableWidth - width); y: (s.height - height) / 2; value: s.value; active: s.hovered || s.pressed }
            }
        }
        Component {
            id: rangeSlider
            T.RangeSlider {
                id: s
                from: root.min; to: root.max; stepSize: root.step; snapMode: T.RangeSlider.SnapAlways
                first.value: root.values[0]
                second.value: root.values[1]
                enabled: !root.streaming
                opacity: enabled ? 1 : 0.5
                first.onMoved: root.change([first.value, second.value])
                second.onMoved: root.change([first.value, second.value])
                background: Rectangle {
                    x: s.first.handle.x + 10; y: (s.height - 10) / 2
                    width: s.second.handle.x - s.first.handle.x; height: 10; radius: 6
                    color: Theme.accent
                }
                first.handle: Thumb { x: s.first.visualPosition * (s.availableWidth - width); y: (s.height - height) / 2; value: s.first.value; active: s.first.hovered || s.first.pressed }
                second.handle: Thumb { x: s.second.visualPosition * (s.availableWidth - width); y: (s.height - height) / 2; value: s.second.value; active: s.second.hovered || s.second.pressed }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 8
        Layout.leftMargin: 4; Layout.rightMargin: 4
        OText { text: root.compact(root.min); color: Theme.textSecondary; font.pixelSize: Theme.fontS }
        Item { Layout.fillWidth: true }
        OText { text: root.compact(root.max); color: Theme.textSecondary; font.pixelSize: Theme.fontS }
    }

    component Thumb: Rectangle {
        property real value
        property bool active
        width: 20; height: 20; radius: 6
        color: Theme.foreground
        border.width: 1
        border.color: Theme.border
        Rectangle { anchors.centerIn: parent; width: 6; height: 6; radius: 1; color: Theme.accent }
        Rectangle {
            visible: parent.active
            anchors.horizontalCenter: parent.horizontalCenter
            y: -35
            width: bubble.implicitWidth + 8; height: bubble.implicitHeight + 8
            radius: 6
            color: Theme.foreground
            border.width: 1; border.color: Theme.borderInteractive
            OText { id: bubble; anchors.centerIn: parent; text: String(Math.round(parent.parent.value * 100) / 100); font.pixelSize: Theme.fontS; wrapMode: Text.NoWrap; cssLineHeight: 1.25 }
        }
    }
}

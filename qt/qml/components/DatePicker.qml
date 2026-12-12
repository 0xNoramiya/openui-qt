// SPDX-License-Identifier: MIT
// DatePicker(name, mode?: single | range, rules?, value?: $binding). Stores ISO dates
// ("2026-03-14") or { from, to } — JSON-safe, unlike react-ui's Date objects (SPEC_NOTES D13).
// Like react-ui it stays enabled while streaming and does not close on selection.
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import OpenUI

Item {
    id: root
    property var node
    property var props
    property var ui

    readonly property bool range: props.mode === "range"
    readonly property var field: ui ? ui.stateField(props.name ?? "", props.value) : null
    readonly property var value: field ? field.value : undefined
    readonly property var from: range ? parse(value && value.from) : parse(value)
    readonly property var to: range ? parse(value && value.to) : null
    implicitWidth: trigger.implicitWidth
    implicitHeight: trigger.implicitHeight

    FieldRegistration {
        id: registration
        validation: root.ui ? root.ui.formValidation : null
        name: root.props.name ?? ""
        rules: root.props.rules
        active: root.ui ? !root.ui.isStreaming : false
        getValue: function () { return root.value }
    }

    function parse(v) {
        if (!v) return null
        const d = v instanceof Date ? v : new Date(String(v).length === 10 ? String(v) + "T00:00:00" : String(v))
        return isNaN(d.getTime()) ? null : d
    }
    function iso(d) { return Qt.formatDate(d, "yyyy-MM-dd") }
    function label(d) { return Qt.formatDate(d, "MMM d, yyyy") }
    readonly property string text: {
        if (!from) return ""
        if (!range || !to || iso(from) === iso(to)) return label(from)
        return label(from) + " - " + label(to)
    }
    function pick(d) {
        let next
        if (!range) {
            next = from && iso(from) === iso(d) ? undefined : iso(d)  // clicking the selected day clears it
        } else if (!from || to) {
            next = { from: iso(d) }
        } else if (d < from) {
            next = { from: iso(d), to: iso(from) }
        } else {
            next = { from: iso(from), to: iso(d) }
        }
        if (field) field.setValue(next)
        registration.validate(next)
    }

    T.AbstractButton {
        id: trigger
        width: root.width
        hoverEnabled: true
        implicitHeight: 42
        implicitWidth: 220
        leftPadding: 12; rightPadding: 12
        Accessible.name: root.text || (root.range ? "Select a range" : "Select a date")
        background: Rectangle {
            radius: 8
            color: Theme.sunk
            border.width: 1
            border.color: trigger.hovered || popup.opened ? Theme.borderInteractive : Theme.border
        }
        contentItem: RowLayout {
            spacing: 8
            OText {
                Layout.fillWidth: true
                text: root.text || (root.range ? "Select a range" : "Select a date")
                color: root.text ? Theme.text : Theme.textSecondary
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
            }
            IconGlyph {
                path: Icons.path("chevron-down"); size: 16
                rotation: popup.opened ? 180 : 0
                Behavior on rotation { NumberAnimation { duration: 200 } }
            }
        }
        onClicked: popup.opened ? popup.close() : popup.open()
    }

    T.Popup {
        id: popup
        y: trigger.height + 5
        padding: 18
        closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent
        property date month: root.from ?? new Date()
        onOpened: month = root.from ?? new Date()
        background: Rectangle { radius: 14; color: Theme.foreground; border.width: 1; border.color: Theme.borderInteractive }
        contentItem: ColumnLayout {
            spacing: 8
            RowLayout {
                spacing: 8
                T.ComboBox {
                    id: monthBox
                    model: Array.from({ length: 12 }, (_, i) => Qt.locale().standaloneMonthName(i, Locale.ShortFormat))
                    currentIndex: popup.month.getMonth()
                    onActivated: i => popup.month = new Date(popup.month.getFullYear(), i, 1)
                    implicitWidth: 90
                    font.family: Theme.fontFamily
                }
                T.SpinBox {
                    from: 1900; to: 2100
                    value: popup.month.getFullYear()
                    editable: true
                    onValueModified: popup.month = new Date(value, popup.month.getMonth(), 1)
                    font.family: Theme.fontFamily
                    implicitWidth: 110
                }
            }
            T.DayOfWeekRow {
                Layout.fillWidth: true
                locale: Qt.locale()
                delegate: OText { text: shortName; color: Theme.textSecondary; font.pixelSize: Theme.fontS; horizontalAlignment: Text.AlignHCenter; required property string shortName }
            }
            T.MonthGrid {
                id: grid
                month: popup.month.getMonth()
                year: popup.month.getFullYear()
                locale: Qt.locale()
                spacing: 0
                delegate: T.AbstractButton {
                    required property var model
                    readonly property date day: model.date
                    readonly property bool inMonth: model.month === grid.month
                    readonly property bool isFrom: root.from !== null && root.iso(day) === root.iso(root.from)
                    readonly property bool isTo: root.to !== null && root.iso(day) === root.iso(root.to)
                    readonly property bool between: root.from !== null && root.to !== null && day > root.from && day < root.to
                    implicitWidth: 40; implicitHeight: 40
                    hoverEnabled: true
                    opacity: inMonth ? 1 : 0.35
                    background: Rectangle {
                        radius: 8
                        color: isFrom || isTo ? Theme.accent : between ? Theme.highlight
                               : model.today ? Theme.sunk : parent.hovered ? Theme.highlightSubtle : "transparent"
                    }
                    contentItem: OText {
                        text: model.day
                        horizontalAlignment: Text.AlignHCenter
                        color: isFrom || isTo ? Theme.textAccent : Theme.text
                        cssLineHeight: 1.25
                    }
                    onClicked: root.pick(day)
                }
            }
        }
    }
}

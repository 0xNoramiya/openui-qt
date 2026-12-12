// SPDX-License-Identifier: MIT
// One checkbox, radio or switch row: the control, then the label and a muted description.
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import OpenUI

T.AbstractButton {
    id: row
    /// checkbox | radio | switch
    property string kind: "checkbox"
    property string label
    property string description
    property bool selected: false
    signal picked()
    hoverEnabled: true
    implicitWidth: content.implicitWidth
    implicitHeight: content.implicitHeight + 4
    Accessible.role: kind === "radio" ? Accessible.RadioButton : kind === "switch" ? Accessible.CheckBox : Accessible.CheckBox
    Accessible.name: label
    Accessible.checked: selected
    onClicked: picked()

    contentItem: RowLayout {
        id: content
        spacing: 8
        Item {
            Layout.alignment: Qt.AlignTop
            Layout.topMargin: 4
            implicitWidth: row.kind === "switch" ? 24 : 16
            implicitHeight: 16
            opacity: row.kind !== "checkbox" && !row.enabled ? 0.5 : 1
            // checkbox
            Rectangle {
                visible: row.kind === "checkbox"
                anchors.fill: parent
                radius: 4
                color: row.selected ? Theme.accent : row.hovered && row.enabled ? Theme.sunk : "transparent"
                border.width: 1
                border.color: !row.enabled ? Theme.textTertiary : Theme.borderInteractive
                IconGlyph {
                    anchors.centerIn: parent
                    visible: row.selected
                    path: "M17 6 L9 17 L5 12.5"
                    size: 14
                    strokeWidth: 2.5
                    color: Theme.textAccent
                }
            }
            // radio: disc, ring, inner dot
            Rectangle {
                visible: row.kind === "radio"
                anchors.fill: parent
                radius: 8
                color: row.selected ? Theme.accent : Theme.foreground
                border.width: 1
                border.color: row.selected ? Theme.borderAccent : Theme.borderInteractive
                Rectangle {
                    anchors.centerIn: parent
                    width: 8; height: 8; radius: 4
                    color: row.selected ? Theme.foreground : row.hovered && row.enabled ? Theme.borderInteractive : "transparent"
                }
            }
            // switch: 24×16 track, 10px thumb travelling 8px
            Rectangle {
                visible: row.kind === "switch"
                anchors.fill: parent
                radius: 8
                color: row.selected ? Theme.accent : Theme.sunk
                border.width: 1
                border.color: row.selected ? Theme.borderAccent : row.hovered ? Theme.borderInteractive : Theme.border
                Behavior on color { ColorAnimation { duration: 150 } }
                Rectangle {
                    width: 10; height: 10; radius: 5
                    y: 3
                    x: row.selected ? 11 : 3
                    color: Theme.foreground
                    Behavior on x { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            OText {
                Layout.fillWidth: true
                visible: row.label !== ""
                text: row.label
                color: row.enabled ? Theme.text : Theme.textTertiary
                wrapMode: Text.WrapAnywhere
            }
            OText {
                Layout.fillWidth: true
                visible: row.description !== ""
                text: row.description
                color: Theme.textSecondary
                wrapMode: Text.WrapAnywhere
            }
        }
    }
}

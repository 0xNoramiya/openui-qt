// SPDX-License-Identifier: MIT
// Chips(name, type? = multiple, items?, rules?, defaultValue?): a wrapping row of pills.
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import OpenUI
import "../private/nodes.js" as Nodes

Flow {
    id: root
    property var node
    property var props
    property var ui
    spacing: 8
    SelectionField { id: sel; ui: root.ui; props: root.props; componentType: "Chips"; defaultType: "multiple" }
    Repeater {
        model: Nodes.list(root.props.items).filter(n => !!n.props.value)
        delegate: T.AbstractButton {
            id: chip
            required property var modelData
            readonly property var p: modelData.props
            readonly property bool selected: sel.isSelected(String(p.value))
            enabled: !sel.disabled && !p.disabled
            opacity: enabled ? 1 : 0.6
            hoverEnabled: true
            implicitHeight: 34
            implicitWidth: Math.min(row.implicitWidth + 18, root.width)
            Accessible.role: Accessible.CheckBox
            Accessible.name: p.label ?? p.value
            Accessible.checked: selected
            background: Rectangle {
                radius: 8
                color: chip.selected ? Theme.highlightStrong : chip.hovered ? Theme.sunkLight : "transparent"
                border.width: chip.visualFocus ? 2 : 1
                border.color: chip.visualFocus ? Theme.borderAccent : chip.selected ? Theme.borderSelected : chip.hovered ? Theme.border : Theme.borderInteractive
                Behavior on color { ColorAnimation { duration: 150 } }
            }
            contentItem: Item {
                RowLayout {
                    id: row
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, parent.width)
                    spacing: 6
                    IconGlyph {
                        readonly property var ip: chip.p.icon && chip.p.icon.props ? chip.p.icon.props : null
                        visible: ip !== null
                        path: ip ? Icons.path(ip.name ?? "", ip.category ?? "") : ""
                        size: 14
                    }
                    OText {
                        Layout.fillWidth: true
                        text: chip.p.label ?? chip.p.value
                        wrapMode: Text.NoWrap
                        elide: Text.ElideRight
                        cssLineHeight: 1.25
                    }
                }
            }
            onClicked: sel.click(String(p.value))
        }
    }
}

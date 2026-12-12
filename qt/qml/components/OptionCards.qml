// SPDX-License-Identifier: MIT
// OptionCards(name, type? = single, items?, rules?, defaultValue?): selectable cards in rows of up
// to 3 (2 columns at ≤768px, 1 at ≤480px).
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import OpenUI
import "../private/selection.js" as S
import "../private/nodes.js" as Nodes

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    spacing: 12
    SelectionField { id: sel; ui: root.ui; props: root.props; componentType: "OptionCards"; defaultType: "single" }
    readonly property var cards: Nodes.list(root.props.items).filter(n => !!n.props.value)
    readonly property var rows: {
        const sizes = S.rowsFor(cards.length, 3, width, true), out = []
        let i = 0
        for (const s of sizes) { out.push(cards.slice(i, i + s)); i += s }
        return out
    }
    Repeater {
        model: root.rows
        delegate: RowLayout {
            required property var modelData
            Layout.fillWidth: true
            spacing: 12
            Repeater {
                model: modelData
                delegate: T.AbstractButton {
                    id: card
                    required property var modelData
                    readonly property var p: modelData.props
                    readonly property bool selected: sel.isSelected(String(p.value))
                    readonly property var topNode: p.topContent
                    readonly property bool imageTop: !!(topNode && topNode.typeName === "Image" && typeof topNode.props.src === "string")
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    enabled: !sel.disabled && !p.disabled
                    opacity: !p.disabled ? 1 : 0.5
                    hoverEnabled: true
                    padding: 10
                    Accessible.role: sel.type === "single" ? Accessible.RadioButton : Accessible.CheckBox
                    Accessible.name: p.title ?? ""
                    Accessible.checked: selected
                    background: Rectangle {
                        radius: 14
                        color: card.selected ? Theme.sunk : "transparent"
                        border.width: card.visualFocus ? 2 : 1
                        border.color: card.visualFocus ? Theme.borderAccent : card.selected ? Theme.borderSelected
                                      : card.hovered ? Theme.borderEmphasis : Theme.borderInteractive
                    }
                    contentItem: ColumnLayout {
                        spacing: 12
                        Rectangle {
                            visible: !!card.topNode && !card.imageTop
                            Layout.preferredWidth: 32; Layout.preferredHeight: 32
                            radius: 6
                            color: Theme.sunk
                            IconGlyph {
                                anchors.centerIn: parent
                                size: 14
                                path: card.topNode && !card.imageTop ? Icons.path(card.topNode.props.name ?? "", card.topNode.props.category ?? "") : ""
                            }
                        }
                        Image {
                            visible: card.imageTop
                            Layout.preferredWidth: 72; Layout.preferredHeight: 72
                            source: card.imageTop ? card.topNode.props.src : ""
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                        ColumnLayout {
                            spacing: 2
                            Layout.fillWidth: true
                            OMarkdown { Layout.fillWidth: true; text: card.p.title ?? ""; medium: true; color: card.p.disabled ? Theme.textTertiary : Theme.text }
                            OMarkdown { Layout.fillWidth: true; visible: !!card.p.subtitle; text: card.p.subtitle ?? ""; font.pixelSize: Theme.fontS; color: card.p.disabled ? Theme.textTertiary : Theme.textSecondary }
                        }
                        Item { Layout.fillHeight: true }
                    }
                    onClicked: sel.click(String(p.value))
                }
            }
        }
    }
}

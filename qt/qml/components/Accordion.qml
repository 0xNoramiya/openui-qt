// SPDX-License-Identifier: MIT
// Accordion(items: AccordionItem[]): single-open, collapsible. Opens the first item, then each new
// item as it streams in, until the user toggles one.
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import OpenUI
import "../private/nodes.js" as Nodes

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    spacing: 0
    visible: items.length > 0

    readonly property var items: Nodes.list(props.items)
    property int open: -1
    property bool userToggled: false
    property int lastCount: 0
    onItemsChanged: {
        if (!userToggled && items.length > lastCount) open = lastCount === 0 ? 0 : items.length - 1
        lastCount = items.length
    }

    Repeater {
        model: root.items
        delegate: ColumnLayout {
            id: section
            required property var modelData
            required property int index
            readonly property bool expanded: root.open === index
            Layout.fillWidth: true
            spacing: 0
            T.AbstractButton {
                id: trigger
                Layout.fillWidth: true
                topPadding: section.index === 0 ? 0 : 18
                bottomPadding: 18
                hoverEnabled: true
                Accessible.role: Accessible.Button
                Accessible.name: section.modelData.props.trigger ?? ""
                contentItem: RowLayout {
                    OText { Layout.fillWidth: true; text: section.modelData.props.trigger ?? "" }
                    IconGlyph {
                        path: Icons.path("chevron-down"); size: 16
                        rotation: section.expanded ? 180 : 0
                        Behavior on rotation { NumberAnimation { duration: 300; easing.type: Easing.InOutQuint } }
                    }
                }
                background: Item {}
                onClicked: { root.userToggled = true; root.open = section.expanded ? -1 : section.index }
            }
            NodeColumn {
                Layout.fillWidth: true
                Layout.bottomMargin: section.expanded ? 18 : 0
                spacing: 12
                visible: section.expanded
                nodes: section.expanded ? section.modelData.props.content : null
            }
            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: Theme.border
                visible: section.index < root.items.length - 1
            }
        }
    }
}

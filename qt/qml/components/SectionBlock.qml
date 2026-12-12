// SPDX-License-Identifier: MIT
// SectionBlock(sections: SectionItem[], isFoldable?): foldable sections; while streaming each new
// section opens, and when streaming ends only the first stays open (until the user toggles).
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
    spacing: 12
    readonly property var items: Nodes.list(props.sections)
    readonly property bool foldable: props.isFoldable !== false
    readonly property bool streaming: ui ? ui.isStreaming : false
    property var open: []
    property bool userSelected: false
    property int prevLength: 0
    function valueOf(n, i) { return String(n.props.value ?? i) }
    onItemsChanged: {
        if (!items.length) return
        if (streaming && items.length > prevLength && !userSelected) {
            const v = items[items.length - 1].props.value
            if (v && open.indexOf(String(v)) < 0) open = open.concat([String(v)])
        } else if (open.length === 0 && items[0].props.value) {
            open = [String(items[0].props.value)]
        }
        prevLength = items.length
    }
    onStreamingChanged: if (!streaming && !userSelected && items.length) open = items[0].props.value ? [String(items[0].props.value)] : []

    Repeater {
        model: root.items
        delegate: ColumnLayout {
            id: section
            required property var modelData
            required property int index
            readonly property bool expanded: !root.foldable || root.open.indexOf(root.valueOf(modelData, index)) >= 0
            Layout.fillWidth: true
            spacing: 12
            T.AbstractButton {
                Layout.fillWidth: true
                enabled: root.foldable
                hoverEnabled: true
                Accessible.role: Accessible.Button
                Accessible.name: section.modelData.props.trigger ?? ""
                background: Item {}
                contentItem: RowLayout {
                    OText { Layout.fillWidth: true; text: section.modelData.props.trigger ?? ""; medium: true }
                    IconGlyph {
                        visible: root.foldable
                        path: Icons.path("chevron-down"); size: 16
                        rotation: section.expanded ? 180 : 0
                        Behavior on rotation { NumberAnimation { duration: 200 } }
                    }
                }
                onClicked: {
                    root.userSelected = true
                    const v = root.valueOf(section.modelData, section.index)
                    root.open = section.expanded ? root.open.filter(x => x !== v) : root.open.concat([v])
                }
            }
            NodeColumn {
                Layout.fillWidth: true
                spacing: 12
                visible: section.expanded
                nodes: section.expanded ? section.modelData.props.content : null
            }
        }
    }
}

// SPDX-License-Identifier: MIT
// CompositeCardItem(id?, header?, body, footer?: {price?, button?}). Children are made compact:
// texts xs, charts 180px, lists and entity lists small, tags sm, buttons small.
import QtQuick
import QtQuick.Layouts
import OpenUI

CardFrame {
    id: root
    property var node
    property var props
    property var ui
    property var overrides: ({})
    clickable: overrides.clickable === true
    radius: 16
    implicitWidth: Math.max(240, column.implicitWidth + 24)
    implicitHeight: column.implicitHeight + 24
    function compact(n) {
        if (!n) return ({})
        switch (n.typeName) {
        case "Text": case "BoldText": return { size: "xs" }
        case "AreaChart": case "BarChart": case "LineChart": return { height: 180 }
        case "ListBlock": return { size: "small" }
        case "EntityList": return { size: "small", stripHeader: true }
        case "TagBlock": return { size: "sm" }
        case "Button": return { size: "small" }
        default: return ({})
        }
    }
    ColumnLayout {
        id: column
        x: 12; y: 12
        width: root.width - 24
        height: root.height - 24
        spacing: 12
        RenderNode { Layout.fillWidth: true; node: root.props.header ?? null; visible: node !== null }
        Repeater {
            model: NodeModel.of(root.props.body)
            delegate: RenderNode {
                required property var model
                node: model.node !== undefined ? model.node : (model.modelData ?? null)
                overrides: root.compact(node)
                Layout.fillWidth: true
            }
        }
        Item { Layout.fillHeight: true }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: !!root.props.footer
            RenderNode { Layout.fillWidth: true; node: root.props.footer ? root.props.footer.price ?? null : null; visible: node !== null }
            RenderNode { Layout.fillWidth: true; node: root.props.footer ? root.props.footer.button ?? null : null; visible: node !== null; overrides: ({ size: "small" }) }
        }
    }
}

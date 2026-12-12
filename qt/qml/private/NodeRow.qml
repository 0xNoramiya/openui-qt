// SPDX-License-Identifier: MIT
// A horizontal row of RenderNodes for a Node, NodeList or array of Nodes.
import QtQuick
import QtQuick.Layouts
import OpenUI

RowLayout {
    id: row
    property var nodes
    property bool fillWidth: false
    readonly property int count: repeater.count
    spacing: 0

    Repeater {
        id: repeater
        model: NodeModel.of(row.nodes)
        delegate: RenderNode {
            required property var model
            node: model.node !== undefined ? model.node : (model.modelData ?? null)
            Layout.fillWidth: row.fillWidth
            Layout.alignment: Qt.AlignVCenter
        }
    }
}

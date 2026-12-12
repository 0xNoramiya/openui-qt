// SPDX-License-Identifier: MIT
// Renders a Node, a NodeList or an array of Nodes as a vertical column of RenderNodes. Items keep
// their identity across updates (a NodeList is a keyed model).
import QtQuick
import QtQuick.Layouts
import OpenUI

ColumnLayout {
    id: column
    /// A Node, a NodeList, or an array of Nodes.
    property var nodes
    property bool fillWidth: true
    readonly property int count: repeater.count
    spacing: 0

    Repeater {
        id: repeater
        model: NodeModel.of(column.nodes)
        delegate: RenderNode {
            required property var model
            node: model.node !== undefined ? model.node : (model.modelData ?? null)
            Layout.fillWidth: column.fillWidth
            Layout.alignment: Qt.AlignTop
        }
    }
}

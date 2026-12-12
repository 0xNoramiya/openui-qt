// SPDX-License-Identifier: MIT
// A wrapping row of RenderNodes for a Node, NodeList or array of Nodes.
import QtQuick
import OpenUI

Flow {
    id: flow
    property var nodes
    readonly property int count: repeater.count

    Repeater {
        id: repeater
        model: NodeModel.of(flow.nodes)
        delegate: RenderNode {
            required property var model
            node: model.node !== undefined ? model.node : (model.modelData ?? null)
            width: Math.min(implicitWidth, flow.width)
        }
    }
}

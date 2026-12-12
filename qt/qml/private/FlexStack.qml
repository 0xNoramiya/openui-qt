// SPDX-License-Identifier: MIT
// CSS flex for Stack and Card: direction row|column (column default), gap (m = 12), align
// (cross axis, stretch default), justify (main axis, start default), wrap.
import QtQuick
import QtQuick.Layouts
import OpenUI

Item {
    id: root
    property var props
    readonly property bool row: props && props.direction === "row"
    readonly property int gap: Theme.gap(props ? props.gap : undefined, 12)
    readonly property string align: props && props.align ? props.align : "stretch"
    readonly property string justify: props && props.justify ? (props.wrap && props.justify === "between" ? "start" : props.justify) : "start"
    implicitWidth: loader.item ? loader.item.implicitWidth : 0
    implicitHeight: loader.item ? loader.item.implicitHeight : 0

    Loader {
        id: loader
        width: root.width
        sourceComponent: !root.row ? column : root.props && root.props.wrap ? flow : rowLayout
    }
    Component {
        id: column
        ColumnLayout {
            width: root.width
            spacing: root.gap
            Item { Layout.fillHeight: true; visible: false }
            Repeater {
                model: NodeModel.of(root.props ? root.props.children : null)
                delegate: RenderNode {
                    required property var model
                    node: model.node !== undefined ? model.node : (model.modelData ?? null)
                    Layout.fillWidth: root.align === "stretch"
                    Layout.maximumWidth: root.width
                    Layout.alignment: root.align === "center" ? Qt.AlignHCenter : root.align === "end" ? Qt.AlignRight : Qt.AlignLeft
                }
            }
        }
    }
    Component {
        id: rowLayout
        RowLayout {
            id: r
            width: root.width
            spacing: root.justify === "between" || root.justify === "around" || root.justify === "evenly" ? 0 : root.gap
            readonly property bool spread: root.justify === "between" || root.justify === "around" || root.justify === "evenly"
            Item { Layout.fillWidth: root.justify === "end" || root.justify === "center" || (r.spread && root.justify !== "between"); Layout.preferredWidth: 0 }
            Repeater {
                model: NodeModel.of(root.props ? root.props.children : null)
                delegate: RowLayout {
                    required property var model
                    required property int index
                    spacing: 0
                    Item {
                        visible: r.spread && index > 0
                        Layout.fillWidth: true
                        Layout.minimumWidth: root.gap
                        Layout.preferredWidth: root.gap
                    }
                    RenderNode {
                        node: model.node !== undefined ? model.node : (model.modelData ?? null)
                        // Flex items shrink to fit; Cards (flex: 1) share the row.
                        Layout.fillWidth: node && node.typeName === "Card"
                        Layout.preferredWidth: Layout.fillWidth ? 1 : implicitWidth
                        Layout.maximumWidth: root.width
                        Layout.fillHeight: root.align === "stretch"
                        Layout.alignment: root.align === "center" ? Qt.AlignVCenter : root.align === "end" ? Qt.AlignBottom : Qt.AlignTop
                    }
                }
            }
            Item { Layout.fillWidth: root.justify === "start" || root.justify === "center" || (r.spread && root.justify !== "between"); Layout.preferredWidth: 0 }
        }
    }
    Component {
        id: flow
        Flow {
            width: root.width
            spacing: root.gap
            Repeater {
                model: NodeModel.of(root.props ? root.props.children : null)
                delegate: RenderNode {
                    required property var model
                    node: model.node !== undefined ? model.node : (model.modelData ?? null)
                    width: Math.min(implicitWidth, root.width)
                }
            }
        }
    }
}

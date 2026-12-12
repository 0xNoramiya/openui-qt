// SPDX-License-Identifier: MIT
// Icon(name, category?): a lucide icon; unknown names fall back to the category's icon.
import QtQuick
import QtQuick.Shapes
import OpenUI

Item {
    id: root
    property var node
    property var props
    property var ui
    property real size: 14
    property color color: Theme.text

    implicitWidth: props && props.name ? size : 0
    implicitHeight: props && props.name ? size : 0
    visible: props && !!props.name

    Shape {
        anchors.centerIn: parent
        width: 24; height: 24
        scale: root.size / 24
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: root.color
            strokeWidth: 2
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: root.props && root.props.name ? Icons.path(root.props.name, root.props.category ?? "") : "" }
        }
    }
}

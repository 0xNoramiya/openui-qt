// SPDX-License-Identifier: MIT
// Draws lucide path data (Icons.path) at any size.
import QtQuick
import QtQuick.Shapes
import OpenUI

Item {
    id: glyph
    property string path
    property real size: 16
    property color color: Theme.text
    property real strokeWidth: 2
    implicitWidth: size
    implicitHeight: size
    Shape {
        anchors.centerIn: parent
        width: 24; height: 24
        scale: glyph.size / 24
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: glyph.color
            strokeWidth: glyph.strokeWidth
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: glyph.path }
        }
    }
}

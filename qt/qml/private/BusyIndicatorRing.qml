// SPDX-License-Identifier: MIT
// react-ui's 24px loading ring.
import QtQuick
import QtQuick.Shapes
import OpenUI

Item {
    width: 24; height: 24
    Rectangle { anchors.fill: parent; radius: 12; color: "transparent"; border.width: 3; border.color: "#D1D5DB" }
    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        RotationAnimation on rotation { from: 0; to: 360; duration: 1000; loops: Animation.Infinite; running: parent.visible }
        ShapePath {
            strokeColor: Theme.accent; strokeWidth: 3; fillColor: "transparent"; capStyle: ShapePath.FlatCap
            PathAngleArc { centerX: 12; centerY: 12; radiusX: 10.5; radiusY: 10.5; startAngle: -90; sweepAngle: 90 }
        }
    }
}

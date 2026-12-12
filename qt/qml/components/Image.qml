// SPDX-License-Identifier: MIT
// Image(alt, src?): 3:2 box, cropped to fill, radius 8.
import QtQuick
import OpenUI

Rectangle {
    id: root
    property var node
    property var props
    property var ui
    property var overrides: ({})
    implicitWidth: 300
    implicitHeight: overrides.height ?? width * 2 / 3
    radius: 8
    color: Theme.foreground
    border.width: 1; border.color: Theme.border
    Accessible.role: Accessible.Graphic
    Accessible.name: props.alt ?? ""
    Image {
        anchors.fill: parent
        anchors.margins: 1
        source: root.props.src ?? ""
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        visible: status === Image.Ready
        clip: true
    }
}

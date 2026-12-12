// SPDX-License-Identifier: MIT
// ImageBlock(src, alt?): a 240px panel; the image over a faint blurred copy of itself.
import QtQuick
import QtQuick.Effects
import OpenUI

Item {
    id: root
    property var node
    property var props
    property var ui
    readonly property bool mobile: width < 480
    implicitWidth: 400
    implicitHeight: mobile && img.status === Image.Ready ? width * img.implicitHeight / Math.max(1, img.implicitWidth) : 240
    clip: true
    Rectangle { anchors.fill: parent; radius: 14; color: Theme.sunk }
    Image {
        id: backdrop
        visible: !root.mobile && status === Image.Ready
        anchors.centerIn: parent
        width: parent.width * 1.5; height: parent.height * 1.5
        source: root.props.src ?? ""
        fillMode: Image.PreserveAspectCrop
        opacity: 0.2
        layer.enabled: true
        layer.effect: MultiEffect { blurEnabled: true; blur: 0.6; blurMax: 24 }
    }
    Image {
        id: img
        anchors.centerIn: parent
        height: root.mobile ? parent.height : parent.height - 32
        width: Math.min(root.mobile ? parent.width : parent.width - 40, implicitWidth * height / Math.max(1, implicitHeight))
        source: root.props.src ?? ""
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        Accessible.role: Accessible.Graphic
        Accessible.name: root.props.alt ?? ""
    }
    BusyIndicatorRing { anchors.centerIn: parent; visible: img.status === Image.Loading }
}

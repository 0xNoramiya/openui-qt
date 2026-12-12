// SPDX-License-Identifier: MIT
// VisualCardItem(body: BoldText, id?, bgImageSrc?, tag?, bgImageAlt?): a tall image card with a
// tag at the top and the body on a panel at the bottom.
import QtQuick
import QtQuick.Layouts
import OpenUI

Rectangle {
    id: root
    property var node
    property var props
    property var ui
    property var overrides: ({})
    readonly property bool clickable: overrides.clickable === true
    implicitWidth: 240
    implicitHeight: 280
    radius: 16
    clip: true
    color: Theme.highlightSubtle
    border.width: 1; border.color: clickable ? Theme.borderInteractive : Theme.border
    Image {
        anchors.fill: parent
        source: root.props.bgImageSrc ?? ""
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        scale: hover.hovered && root.clickable ? 1.04 : 1
        Behavior on scale { NumberAnimation { duration: 250 } }
        Accessible.name: root.props.bgImageAlt ?? ""
    }
    Rectangle {
        anchors.fill: parent
        visible: !!root.props.bgImageSrc
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 0.12) }
            GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 0.56) }
        }
    }
    HoverHandler { id: hover }
    RowLayout {
        x: 12; y: 12
        width: root.width - 24
        RenderNode { node: root.props.tag ?? null; visible: node !== null; overrides: ({ size: "sm", onImage: true }) }
        Item { Layout.fillWidth: true }
        Rectangle {
            visible: root.clickable
            implicitWidth: 24; implicitHeight: 24; radius: 6
            color: "#66000000"
            IconGlyph { anchors.centerIn: parent; path: Icons.path("chevron-right"); size: 16; color: "white" }
        }
    }
    Rectangle {
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        anchors.margins: 12
        implicitHeight: bodyNode.implicitHeight + 16
        radius: 10
        color: Theme.foreground
        border.width: 1; border.color: Theme.border
        visible: bodyNode.node !== null
        RenderNode { id: bodyNode; x: 10; y: 8; width: parent.width - 20; node: root.props.body ?? null }
    }
}

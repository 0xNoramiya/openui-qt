// SPDX-License-Identifier: MIT
// ContextCardItem(id?, title: string | Tag, body?, bgColor?: "gray", bgImageSrc?, bgImageAlt?)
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
    readonly property bool hasImage: !!props.bgImageSrc
    readonly property bool tagTitle: props.title !== null && typeof props.title === "object" && props.title.typeName !== undefined
    implicitWidth: Math.max(196, column.implicitWidth + 24)
    implicitHeight: column.implicitHeight + 24
    radius: 12
    clip: true
    color: clickable || props.bgColor === "gray" ? Theme.highlight : Theme.highlightSubtle
    Image {
        anchors.fill: parent
        visible: root.hasImage
        source: root.props.bgImageSrc ?? ""
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        Accessible.name: root.props.bgImageAlt ?? ""
    }
    Rectangle { anchors.fill: parent; visible: root.hasImage; color: Theme.overlay }
    ColumnLayout {
        id: column
        x: 12; y: 12
        width: root.width - 24
        height: root.height - 24
        spacing: 18
        RowLayout {
            Layout.fillWidth: true
            Layout.minimumHeight: 24
            OText {
                Layout.fillWidth: true
                visible: !root.tagTitle
                text: root.tagTitle ? "" : (root.props.title ?? "")
                font.pixelSize: Theme.fontS
                color: root.hasImage ? Qt.rgba(1, 1, 1, 0.6) : Theme.textSecondary
            }
            RenderNode { visible: root.tagTitle; node: root.tagTitle ? root.props.title : null; overrides: ({ size: "sm", onImage: root.hasImage }) }
            Item { Layout.fillWidth: root.tagTitle }
            IconGlyph { visible: root.clickable; path: Icons.path("chevron-right"); size: 16; opacity: 0.7; color: root.hasImage ? "white" : Theme.text }
        }
        Item { Layout.fillHeight: true }
        OMarkdown { Layout.fillWidth: true; visible: !!root.props.body; text: root.props.body ?? ""; medium: true; color: root.hasImage ? "white" : Theme.text }
    }
}

// SPDX-License-Identifier: MIT
// Carousel(children: Content[][], variant?: card | sunk): 280px slides that snap, with arrows.
import QtQuick
import QtQuick.Layouts
import OpenUI

Item {
    id: root
    property var node
    property var props
    property var ui
    readonly property var slides: {
        const c = props.children
        if (!c) return []
        const arr = c.count !== undefined ? c.nodes : Array.prototype.slice.call(c)
        return arr.map(s => s && s.typeName !== undefined ? [s] : (s ?? []))
    }
    readonly property int slideWidth: width <= 400 ? 248 : 280
    implicitWidth: 600
    implicitHeight: view.contentItem.childrenRect.height > 0 ? Math.max(row.implicitHeight, 40) : 0

    ListView {
        id: view
        width: root.width
        height: root.implicitHeight
        orientation: ListView.Horizontal
        spacing: 12
        clip: true
        snapMode: ListView.SnapToItem
        boundsBehavior: Flickable.StopAtBounds
        model: root.slides
        delegate: Rectangle {
            id: slide
            required property var modelData
            width: root.slideWidth
            height: view.height
            radius: 14
            color: root.props.variant === "sunk" ? Theme.highlightSubtle : Theme.foreground
            border.width: 1; border.color: Theme.border
            NodeColumn {
                x: 12; y: 12
                width: parent.width - 24
                spacing: 12
                nodes: slide.modelData
                onImplicitHeightChanged: row.track(implicitHeight + 24)
            }
        }
    }
    QtObject {
        id: row
        property real implicitHeight: 0
        function track(h) { if (h > implicitHeight) implicitHeight = h }
    }
    OButton {
        anchors.verticalCenter: parent.verticalCenter
        x: -12
        visible: view.contentX > 1
        variant: "secondary"; size: "small"; iconOnly: true; iconPath: Icons.path("chevron-left")
        text: "Previous"
        onClicked: view.positionViewAtIndex(Math.max(0, view.indexAt(view.contentX + 1, 1) - 1), ListView.Beginning)
    }
    OButton {
        anchors.verticalCenter: parent.verticalCenter
        x: root.width - width + 12
        visible: view.contentX + view.width < view.contentWidth - 1
        variant: "secondary"; size: "small"; iconOnly: true; iconPath: Icons.path("chevron-right")
        text: "Next"
        onClicked: view.positionViewAtIndex(Math.min(root.slides.length - 1, view.indexAt(view.contentX + 1, 1) + 1), ListView.Beginning)
    }
}

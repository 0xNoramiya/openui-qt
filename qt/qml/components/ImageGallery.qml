// SPDX-License-Identifier: MIT
// ImageGallery(images: {src, alt?, details?}[]): a mosaic of up to 5 images; a click opens the
// full gallery.
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import OpenUI

Item {
    id: root
    property var node
    property var props
    property var ui
    readonly property var images: props.images ? Array.prototype.slice.call(props.images).filter(i => i && i.src) : []
    readonly property int n: Math.min(images.length, 5)
    visible: n > 0
    implicitWidth: 400
    implicitHeight: n === 0 ? 0 : n <= 2 ? 240 : 376

    component Tile: Item {
        property int idx
        clip: true
        Rectangle { anchors.fill: parent; color: Theme.sunk }
        Image {
            id: im
            anchors.fill: parent
            source: root.images[parent.idx] ? root.images[parent.idx].src : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            scale: area.containsMouse ? 1.05 : 1
            Behavior on scale { NumberAnimation { duration: 300 } }
        }
        MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { viewer.index = parent.idx; viewer.open() } }
    }
    GridLayout {
        anchors.fill: parent
        columnSpacing: 8; rowSpacing: 8
        columns: root.n === 1 ? 1 : root.n === 2 ? 2 : root.n === 3 ? 2 : root.n === 4 ? 4 : 4
        Repeater {
            model: root.n
            delegate: Tile {
                required property int index
                idx: index
                Layout.fillWidth: true; Layout.fillHeight: true
                Layout.preferredWidth: 1; Layout.preferredHeight: 1
                Layout.rowSpan: (index === 0 && root.n >= 3) ? 2 : 1
                Layout.columnSpan: root.n === 4 ? (index <= 1 ? 2 : 1) : root.n === 5 ? (index === 0 ? 2 : 1) : 1
            }
        }
    }
    OButton {
        visible: root.images.length >= 5
        anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 5
        text: "Show All"; size: "small"
        onClicked: { viewer.index = 0; viewer.open() }
    }
    T.Popup {
        id: viewer
        property int index: 0
        parent: T.Overlay.overlay
        modal: true
        width: parent ? Math.min(parent.width - 80, 720) : 720
        height: parent ? Math.min(parent.height - 80, 640) : 640
        x: parent ? (parent.width - width) / 2 : 0
        y: parent ? (parent.height - height) / 2 : 0
        padding: 24
        T.Overlay.modal: Rectangle { color: Theme.overlay }
        background: Rectangle { radius: 12; color: Theme.foreground; border.width: 1; border.color: Theme.border }
        contentItem: ColumnLayout {
            spacing: 24
            RowLayout {
                OText { Layout.fillWidth: true; text: "All Photos"; bold: true; cssLineHeight: 1.25 }
                OButton { variant: "secondary"; size: "small"; iconOnly: true; iconPath: Icons.path("x"); text: "Close"; onClicked: viewer.close() }
            }
            Image {
                Layout.fillWidth: true; Layout.fillHeight: true
                source: root.images[viewer.index] ? root.images[viewer.index].src : ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
            }
            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: 116
                orientation: ListView.Horizontal
                spacing: 8
                clip: true
                model: root.images
                delegate: Image {
                    required property var modelData
                    required property int index
                    width: 174; height: 116
                    source: modelData.src
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    opacity: index === viewer.index ? 1 : thumbArea.containsMouse ? 0.8 : 0.6
                    MouseArea { id: thumbArea; anchors.fill: parent; hoverEnabled: true; onClicked: viewer.index = index }
                }
            }
        }
    }
}

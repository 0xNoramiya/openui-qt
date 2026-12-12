// SPDX-License-Identifier: MIT
// ImageText(src, alt?, title, subtitle?, bold?, layout?, imageSize?)
import QtQuick
import QtQuick.Layouts
import OpenUI

GridLayout {
    id: root
    property var node
    property var props
    property var ui
    property var overrides: ({})
    readonly property bool vertical: props.layout === "vertical"
    readonly property int imageSize: typeof props.imageSize === "number" ? props.imageSize : 40
    flow: vertical ? GridLayout.TopToBottom : GridLayout.LeftToRight
    columns: vertical ? 1 : 2
    columnSpacing: 12; rowSpacing: 12
    Rectangle {
        Layout.alignment: root.vertical ? Qt.AlignLeft : Qt.AlignVCenter
        implicitWidth: root.imageSize; implicitHeight: root.imageSize
        radius: 8; color: Theme.sunk; clip: true
        Image {
            anchors.fill: parent
            source: root.props.src ?? ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            Accessible.role: Accessible.Graphic
            Accessible.name: root.props.alt ?? root.props.title ?? ""
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.topMargin: root.vertical ? 0 : 2
        spacing: 0
        OMarkdown {
            Layout.fillWidth: true; text: root.props.title ?? ""; medium: root.props.bold === true
            font.pixelSize: root.vertical ? Theme.fontM : Theme.fontS
            maximumLineCount: root.overrides.singleLine ? 1 : undefined
            elide: root.overrides.singleLine ? Text.ElideRight : Text.ElideNone
        }
        OMarkdown {
            Layout.fillWidth: true; visible: !!root.props.subtitle; text: root.props.subtitle ?? ""
            font.pixelSize: Theme.fontS; color: Theme.textSecondary
            maximumLineCount: root.overrides.singleLine ? 1 : undefined
            elide: root.overrides.singleLine ? Text.ElideRight : Text.ElideNone
        }
    }
}

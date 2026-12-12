// SPDX-License-Identifier: MIT
// ImageTextLarge(src, alt?, title, subtitle?, bold?): a 180px image over a title and subtitle.
import QtQuick
import QtQuick.Layouts
import OpenUI

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    spacing: 12
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 180
        radius: 8; color: Theme.sunk; clip: true
        Image { anchors.fill: parent; source: root.props.src ?? ""; fillMode: Image.PreserveAspectCrop; asynchronous: true }
    }
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        OText { Layout.fillWidth: true; text: root.props.title ?? ""; medium: true }
        OText { Layout.fillWidth: true; visible: !!root.props.subtitle; text: root.props.subtitle ?? ""; color: Theme.textSecondary; font.pixelSize: Theme.fontS }
    }
}

// SPDX-License-Identifier: MIT
// CardHeader(title?, subtitle?)
import QtQuick
import QtQuick.Layouts
import OpenUI

ColumnLayout {
    property var node
    property var props
    property var ui
    spacing: 6
    OText {
        Layout.fillWidth: true
        visible: !!props.title
        text: props.title ?? ""
        font.pixelSize: Theme.fontL
        bold: true
        cssLineHeight: 1.25
    }
    OText {
        Layout.fillWidth: true
        visible: !!props.subtitle
        text: props.subtitle ?? ""
        color: Theme.textSecondary
    }
    Item { Layout.preferredHeight: 4 - parent.spacing; visible: false }
}

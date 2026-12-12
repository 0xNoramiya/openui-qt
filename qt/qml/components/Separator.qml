// SPDX-License-Identifier: MIT
// Separator(orientation?, decorative?)
import QtQuick
import OpenUI

Rectangle {
    property var node
    property var props
    property var ui
    readonly property bool vertical: props.orientation === "vertical"
    implicitWidth: vertical ? 1 : 0
    implicitHeight: vertical ? 24 : 1
    color: Theme.border
}

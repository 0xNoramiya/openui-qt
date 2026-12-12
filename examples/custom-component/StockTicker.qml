// SPDX-License-Identifier: MIT
// StockTicker, registered from C++ (main.cpp) with OpenUILibrary::addComponent.
import QtQuick
import QtQuick.Layouts
import OpenUI

Rectangle {
    id: t
    property var node
    property var props
    property var ui
    readonly property real change: props.change ?? 0
    implicitWidth: 240
    implicitHeight: 64
    radius: 12
    color: Theme.foreground
    border.width: 1; border.color: Theme.border
    RowLayout {
        anchors.fill: parent
        anchors.margins: 14
        Text { text: t.props.symbol ?? ""; font.pixelSize: 16; font.weight: Font.DemiBold; color: Theme.text; font.family: Theme.fontFamily }
        Item { Layout.fillWidth: true }
        Text { text: (t.props.price ?? 0).toFixed(2); font.pixelSize: 16; color: Theme.text; font.family: Theme.fontFamily }
        Text { text: (t.change >= 0 ? "+" : "") + t.change.toFixed(1) + "%"; color: t.change >= 0 ? Theme.successText : Theme.dangerText; font.family: Theme.fontFamily }
    }
}

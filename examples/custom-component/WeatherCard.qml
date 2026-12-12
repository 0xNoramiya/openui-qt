// SPDX-License-Identifier: MIT
// A custom component: delegates receive `node`, `props` and `ui` (the hooks API).
import QtQuick
import QtQuick.Layouts
import OpenUI

Rectangle {
    id: card
    property var node
    property var props
    property var ui
    readonly property var icons: ({ sunny: "sun", cloudy: "cloud", rain: "cloud-rain", snow: "snowflake" })
    implicitWidth: 320
    implicitHeight: row.implicitHeight + 32
    radius: 16
    color: Theme.dark ? "#172554" : "#EFF6FF"
    RowLayout {
        id: row
        x: 16; y: 16
        width: parent.width - 32
        spacing: 16
        Item {
            implicitWidth: 48; implicitHeight: 48
            IconGlyph { anchors.centerIn: parent; size: 40; color: Theme.brand; path: Icons.path(card.icons[card.props.condition] ?? "thermometer") }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text { text: card.props.city ?? ""; font.pixelSize: 18; font.weight: Font.DemiBold; color: Theme.text; font.family: Theme.fontFamily }
            Text { text: (card.props.condition ?? "") + (card.ui && card.ui.isStreaming ? " …" : ""); color: Theme.textSecondary; font.family: Theme.fontFamily }
        }
        Text { text: Math.round(card.props.tempC ?? 0) + "°"; font.pixelSize: 40; font.weight: Font.Light; color: Theme.text; font.family: Theme.fontFamily }
    }
}

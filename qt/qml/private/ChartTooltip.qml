// SPDX-License-Identifier: MIT
// The chart tooltip panel: a header, a rule, then swatch/name/value rows (stacked when ≤ 2).
import QtQuick
import QtQuick.Layouts
import OpenUI

Rectangle {
    id: tip
    property string header
    /// [{ name, value, color }]
    property var items: []
    property real anchorX
    property real anchorY
    property Item bounds: parent
    visible: false
    z: 10
    width: Math.max(128, Math.min(240, column.implicitWidth + 12))
    height: column.implicitHeight + 12
    x: Math.max(0, Math.min(anchorX + 20, bounds ? bounds.width - width : anchorX + 20))
    y: Math.max(0, Math.min(anchorY, bounds ? bounds.height - height : anchorY))
    radius: 10
    color: Theme.foreground
    border.width: 1; border.color: Theme.border
    ColumnLayout {
        id: column
        x: 6; y: 6
        width: tip.width - 12
        spacing: 6
        OText { Layout.fillWidth: true; text: tip.header; font.pixelSize: Theme.fontXs; cssLineHeight: 1.25; elide: Text.ElideRight; wrapMode: Text.NoWrap }
        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        Repeater {
            model: tip.items.length > 10 ? tip.items.slice(0, 5) : tip.items
            delegate: GridLayout {
                required property var modelData
                Layout.fillWidth: true
                columns: tip.items.length <= 2 ? 2 : 3
                columnSpacing: 6; rowSpacing: 4
                Rectangle { Layout.alignment: Qt.AlignTop; Layout.topMargin: 2; width: 10; height: 10; radius: 2; color: modelData.color }
                OText { Layout.fillWidth: tip.items.length > 2; text: modelData.name; color: Theme.textSecondary; font.pixelSize: Theme.fontXs; cssLineHeight: 1.25; wrapMode: Text.NoWrap; elide: Text.ElideRight }
                Item { visible: tip.items.length <= 2; width: 10 }
                OText { text: modelData.value; font.pixelSize: Theme.fontXs; cssLineHeight: 1.25; wrapMode: Text.NoWrap; Layout.alignment: Qt.AlignRight }
            }
        }
        OText { visible: tip.items.length > 10; text: "Click to view all " + (tip.items.length - 5); color: Theme.textSecondary; font.pixelSize: Theme.fontXs }
    }
}

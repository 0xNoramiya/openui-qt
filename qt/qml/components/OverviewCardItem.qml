// SPDX-License-Identifier: MIT
// OverviewCardItem(id?, top: IconText | ImageText | Text, bottom?: MetricIndicatorInline)
import QtQuick
import QtQuick.Layouts
import OpenUI

CardFrame {
    id: root
    property var node
    property var props
    property var ui
    property var overrides: ({})
    clickable: overrides.clickable === true
    implicitWidth: Math.max(158, column.implicitWidth + 20)
    implicitHeight: column.implicitHeight + 20
    ColumnLayout {
        id: column
        x: 10; y: 10
        width: root.width - 20
        height: root.height - 20
        spacing: 18
        RowLayout {
            Layout.fillWidth: true
            Layout.minimumHeight: 24
            RenderNode { Layout.fillWidth: true; node: root.props.top ?? null }
            IconGlyph { Layout.alignment: Qt.AlignTop; visible: root.clickable; path: Icons.path("chevron-right"); size: 14; color: Theme.textSecondary }
        }
        Item { Layout.fillHeight: true }
        RenderNode { Layout.fillWidth: true; node: root.props.bottom ?? null; visible: node !== null }
    }
}

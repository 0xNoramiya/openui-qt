// SPDX-License-Identifier: MIT
// SnippetCardItem(id?, lhs: IconText | ImageText, rhs?: Text | BoldText)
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
    implicitWidth: row.implicitWidth + 20
    implicitHeight: row.implicitHeight + 20
    RowLayout {
        id: row
        x: 10; y: 10
        width: root.width - 20
        height: root.height - 20
        spacing: 12
        RenderNode { Layout.fillWidth: true; node: root.props.lhs ?? null; overrides: ({ singleLine: true }) }
        RenderNode { Layout.leftMargin: 0; node: root.props.rhs ?? null; overrides: ({ size: "xs" }); visible: node !== null }
        IconGlyph { visible: !root.props.rhs && root.clickable; path: Icons.path("chevron-right"); size: 14; color: Theme.textSecondary }
    }
}

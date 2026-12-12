// SPDX-License-Identifier: MIT
// EntityList(rows?, size?: small | default, header?, footer?): label/value rows.
import QtQuick
import QtQuick.Layouts
import OpenUI

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    property var overrides: ({})
    readonly property bool small: (overrides.size ?? props.size) === "small"
    readonly property var all: {
        const rows = props.rows ? Array.prototype.slice.call(props.rows) : []
        const out = []
        if (!small && props.header && !overrides.stripHeader) out.push({ row: props.header, kind: "header" })
        for (const r of rows) out.push({ row: r, kind: "row" })
        if (!small && props.footer && !overrides.stripHeader) out.push({ row: props.footer, kind: "footer" })
        return out
    }
    spacing: 0
    Repeater {
        model: root.all
        delegate: ColumnLayout {
            required property var modelData
            required property int index
            Layout.fillWidth: true
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 12; Layout.bottomMargin: 12
                spacing: 12
                OMarkdown {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    text: modelData.row.left ?? ""
                    font.pixelSize: root.small ? Theme.fontS : Theme.fontM
                    color: modelData.kind === "header" ? Theme.textSecondary : Theme.text
                }
                OMarkdown {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    horizontalAlignment: Text.AlignRight
                    text: modelData.row.right ?? ""
                    medium: modelData.kind !== "header"
                    font.pixelSize: root.small ? Theme.fontS : modelData.kind === "footer" ? Theme.fontL : Theme.fontM
                    color: modelData.kind === "header" ? Theme.textSecondary : Theme.text
                }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border; visible: index < root.all.length - 1 }
        }
    }
}

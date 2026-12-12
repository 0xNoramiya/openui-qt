// SPDX-License-Identifier: MIT
// Steps(items: StepsItem[]): numbered rail with a connector, title and markdown details.
import QtQuick
import QtQuick.Layouts
import OpenUI
import "../private/nodes.js" as Nodes

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    spacing: 0
    readonly property var items: Nodes.list(props.items)

    Repeater {
        model: root.items
        delegate: RowLayout {
            id: step
            required property var modelData
            required property int index
            readonly property bool last: index === root.items.length - 1
            Layout.fillWidth: true
            spacing: 12
            ColumnLayout {
                Layout.fillHeight: true
                Layout.alignment: Qt.AlignTop
                spacing: 0
                Rectangle {
                    Layout.preferredWidth: 24; Layout.preferredHeight: 24
                    radius: 12
                    color: Theme.elevated
                    border.width: 1; border.color: Theme.border
                    OText { anchors.centerIn: parent; text: step.index + 1; color: Theme.textSecondary; font.pixelSize: Theme.fontS; cssLineHeight: 1.25 }
                }
                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    color: Theme.sunkDeep
                    visible: !step.last
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.topMargin: 2
                Layout.bottomMargin: step.last ? 0 : 18
                spacing: 2
                OText { Layout.fillWidth: true; text: step.modelData.props.title ?? ""; color: Theme.textSecondary }
                OMarkdown { Layout.fillWidth: true; text: step.modelData.props.details ?? "" }
            }
        }
    }
}

// SPDX-License-Identifier: MIT
// Card(children, variant?: card | sunk | clear, + Stack's direction/gap/align/justify/wrap).
// react-ui draws nothing for "card"; "sunk" is a padded tinted panel; "clear" pads sideways.
// The chat library's Card adds `sources` ([{ title, sourceName, url }]), shown as a strip below.
import QtQuick
import QtQuick.Layouts
import OpenUI

Item {
    id: root
    property var node
    property var props
    property var ui
    readonly property string variant: props.variant ?? "card"
    readonly property int padV: variant === "sunk" ? 18 : 0
    readonly property int padH: variant === "sunk" || variant === "clear" ? 18 : 0
    readonly property var sources: props.sources ? Array.prototype.slice.call(props.sources) : []
    implicitWidth: stack.implicitWidth + 2 * padH
    implicitHeight: stack.implicitHeight + 2 * padV + (sources.length ? sourceStrip.implicitHeight + 12 : 0)

    Rectangle {
        anchors.fill: parent
        visible: root.variant === "sunk"
        radius: Theme.radius3xl
        color: Theme.sunk
        border.width: 1
        border.color: Theme.border
    }
    FlexStack {
        id: stack
        x: root.padH; y: root.padV
        width: root.width - 2 * root.padH
        props: root.props
    }
    ColumnLayout {
        id: sourceStrip
        visible: root.sources.length > 0
        x: root.padH
        y: stack.y + stack.height + 12
        width: root.width - 2 * root.padH
        spacing: 6
        OText { text: "Sources"; color: Theme.textSecondary; font.pixelSize: Theme.fontS }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            Repeater {
                model: root.sources
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    implicitHeight: 28
                    implicitWidth: Math.min(srcText.implicitWidth + 16, 260)
                    radius: 6
                    color: Theme.sunk
                    OText {
                        id: srcText
                        anchors.centerIn: parent
                        width: Math.min(implicitWidth, parent.width - 16)
                        text: "[" + (index + 1) + "] " + (modelData.title ?? "") + (modelData.sourceName ? " · " + modelData.sourceName : "")
                        font.pixelSize: Theme.fontXs; cssLineHeight: 1.25
                        wrapMode: Text.NoWrap; elide: Text.ElideRight
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: !!modelData.url
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: Qt.openUrlExternally(modelData.url)
                    }
                }
            }
        }
    }
}

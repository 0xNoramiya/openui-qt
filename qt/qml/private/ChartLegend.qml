// SPDX-License-Identifier: MIT
// The cartesian legend: 10px swatches with labels, centred and wrapping; a click hides a series.
import QtQuick
import QtQuick.Layouts
import OpenUI

ColumnLayout {
    id: legend
    property var keys: []
    property var colors: []
    property var hidden: ({})
    property string xCaption: ""
    property string yCaption: ""
    property bool toggles: true
    property var suffixes: null
    signal toggled(string key)
    spacing: 8

    RowLayout {
        Layout.alignment: Qt.AlignHCenter
        visible: legend.xCaption !== "" || legend.yCaption !== ""
        spacing: 12
        OText { visible: legend.xCaption !== ""; text: "X-Axis: <font color='" + Theme.text + "'>" + legend.xCaption + "</font>"; textFormat: Text.StyledText; color: Theme.textSecondary; font.pixelSize: Theme.fontXs; cssLineHeight: 1.25 }
        OText { visible: legend.yCaption !== ""; text: "Y-Axis: <font color='" + Theme.text + "'>" + legend.yCaption + "</font>"; textFormat: Text.StyledText; color: Theme.textSecondary; font.pixelSize: Theme.fontXs; cssLineHeight: 1.25 }
    }
    FontMetrics { id: fm; font.family: Theme.fontFamily; font.pixelSize: Theme.fontXs }
    Item {
        Layout.fillWidth: true
        implicitHeight: flow.implicitHeight
        Flow {
            id: flow
            // Centred: as wide as the items need, wrapping at the legend's width.
            readonly property real natural: legend.keys.reduce((w, k, i) => w + 16 + fm.advanceWidth(k)
                                              + (legend.suffixes ? 6 + fm.advanceWidth(legend.suffixes[i] ?? "") : 0) + (i ? 12 : 0), 0)
            width: Math.min(parent.width, natural + 4)
            x: (parent.width - width) / 2
            spacing: 12
        Repeater {
            model: legend.keys
            delegate: MouseArea {
                required property string modelData
                required property int index
                implicitWidth: item.implicitWidth
                implicitHeight: item.implicitHeight
                opacity: legend.hidden[modelData] ? 0.3 : 1
                cursorShape: legend.toggles ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: if (legend.toggles) legend.toggled(modelData)
                Row {
                    id: item
                    spacing: 6
                    Rectangle { width: 10; height: 10; radius: 2; color: legend.colors[index] ?? "gray"; anchors.verticalCenter: parent.verticalCenter }
                    OText { text: modelData; font.pixelSize: Theme.fontXs; cssLineHeight: 1.25; wrapMode: Text.NoWrap }
                    OText { visible: legend.suffixes !== null; text: legend.suffixes ? legend.suffixes[index] ?? "" : ""; color: Theme.textSecondary; font.pixelSize: Theme.fontXs; cssLineHeight: 1.25; wrapMode: Text.NoWrap }
                }
            }
        }
    }
}
}

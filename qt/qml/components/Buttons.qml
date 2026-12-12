// SPDX-License-Identifier: MIT
// Buttons(buttons, direction?: row | column): a wrapping row (12 apart) or a full-width column.
import QtQuick
import OpenUI

Item {
    id: root
    property var node
    property var props
    property var ui
    readonly property bool column: props.direction === "column"
    implicitWidth: column ? col.implicitWidth : flow.implicitWidth
    implicitHeight: column ? col.implicitHeight : flow.implicitHeight
    NodeFlow { id: flow; visible: !root.column; width: root.width; spacing: 12; nodes: root.column ? null : root.props.buttons }
    NodeColumn { id: col; visible: root.column; width: root.width; spacing: 12; nodes: root.column ? root.props.buttons : null }
}

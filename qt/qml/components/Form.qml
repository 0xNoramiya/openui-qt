// SPDX-License-Identifier: MIT
// Form(name, buttons, fields?): fields first, then buttons, 16 apart; every field below belongs to `name`.
import QtQuick
import QtQuick.Layouts
import OpenUI

FormScope {
    id: root
    property var node
    property var props
    property var ui
    name: props.name ?? ""
    implicitWidth: column.implicitWidth
    implicitHeight: column.implicitHeight
    Accessible.role: Accessible.Form

    ColumnLayout {
        id: column
        width: root.width
        spacing: 16
        NodeColumn { Layout.fillWidth: true; spacing: 16; nodes: root.props.fields; visible: count > 0 }
        NodeColumn { Layout.fillWidth: true; nodes: root.props.buttons; visible: count > 0 }
    }
}

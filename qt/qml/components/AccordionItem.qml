// SPDX-License-Identifier: MIT
// AccordionItem: data for its parent component; renders nothing on its own (as in react-ui).
import QtQuick

Item {
    property var node
    property var props
    property var ui
    visible: false
    implicitWidth: 0
    implicitHeight: 0
}

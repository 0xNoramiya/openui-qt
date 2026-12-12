// SPDX-License-Identifier: MIT
// CodeBlock(language, codeString): dark (vscDarkPlus) in both themes, as react-ui, with a copy
// button that appears on hover.
import QtQuick
import QtQuick.Controls.Basic as T
import OpenUI

Rectangle {
    id: root
    property var node
    property var props
    property var ui
    implicitWidth: 400
    implicitHeight: code.implicitHeight + 2 * 13
    radius: 8
    color: "#1E1E1E"
    clip: true
    Accessible.role: Accessible.StaticText
    Accessible.name: (props.language ?? "code") + " code"

    Flickable {
        anchors.fill: parent
        anchors.margins: 13
        contentWidth: code.implicitWidth
        contentHeight: code.implicitHeight
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        TextEdit {
            id: code
            readOnly: true
            selectByMouse: true
            text: SyntaxHighlight.html(root.props.codeString ?? "", root.props.language ?? "")
            textFormat: TextEdit.RichText
            font.family: Theme.monoFamily
            font.pixelSize: 13
            color: "#D4D4D4"
            selectionColor: "#264F78"
        }
    }
    HoverHandler { id: hover }
    OButton {
        id: copy
        property bool done: false
        anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 8
        variant: "secondary"; size: "small"; iconOnly: true
        iconPath: Icons.path(done ? "check-check" : "copy")
        text: "Copy code"
        opacity: hover.hovered || done ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        onClicked: { Clipboard.copy(root.props.codeString ?? ""); done = true; resetCopy.restart() }
        Timer { id: resetCopy; interval: 1000; onTriggered: copy.done = false }
    }
}

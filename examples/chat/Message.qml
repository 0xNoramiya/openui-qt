// SPDX-License-Identifier: MIT
// One chat turn: a user bubble, or an assistant reply rendered by OpenUI (with its source).
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import OpenUI

ColumnLayout {
    id: msg
    required property int index
    required property string role
    required property string content
    required property string previous
    required property bool streaming
    required property bool hidden
    /// The reply's persisted state as JSON (a ListModel role keeps one type; an object role cannot).
    required property string savedState
    property bool showSource: false
    signal action(var event)
    signal settled(string program, string correction)
    signal stateSaved(var state)
    visible: !hidden
    spacing: 6

    Rectangle {
        visible: msg.role === "user"
        Layout.alignment: Qt.AlignRight
        Layout.maximumWidth: parent.width * 0.8
        implicitWidth: userText.implicitWidth + 24
        implicitHeight: userText.implicitHeight + 16
        radius: 12
        color: Theme.ink(0.08)
        Text {
            id: userText
            x: 12; y: 8
            width: Math.min(implicitWidth, msg.width * 0.8 - 24)
            text: msg.content
            wrapMode: Text.Wrap
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: 15
        }
    }
    Renderer {
        id: renderer
        visible: msg.role === "assistant"
        Layout.fillWidth: true
        library: ChatLibrary
        response: msg.role === "assistant" ? msg.content : ""
        previousProgram: msg.previous
        isStreaming: msg.streaming
        initialState: msg.savedState !== "" ? JSON.parse(msg.savedState) : ({})
        onAction: event => msg.action(event)
        onStateUpdated: state => msg.stateSaved(state)
        onIsStreamingChanged: if (!isStreaming) settleTimer.restart()
        // Report once the final render's errors are in.
        Timer { id: settleTimer; interval: 50; onTriggered: msg.settled(renderer.program, renderer.correctionMessage) }
        queryLoader: Component { BusyIndicator { running: true; width: 24; height: 24 } }
    }
    RowLayout {
        visible: msg.role === "assistant"
        spacing: 12
        Label {
            visible: renderer.errors.length > 0 && !msg.streaming
            text: renderer.errors.length + " issue(s) in this reply"
            color: Theme.warningText
        }
        Button { text: msg.showSource ? "Hide source" : "Show source"; flat: true; onClicked: msg.showSource = !msg.showSource }
    }
    TextArea {
        visible: msg.showSource
        Layout.fillWidth: true
        readOnly: true
        text: renderer.program
        font.family: Theme.monoFamily
        font.pixelSize: 12
        wrapMode: TextEdit.WrapAnywhere
        background: Rectangle { color: Theme.sunk; radius: 8 }
    }
}

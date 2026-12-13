// SPDX-License-Identifier: MIT
// Chat with generated UI: the system prompt comes from ChatLibrary, replies render as they stream,
// a button or form in a reply sends the next user turn, and errors in a reply are sent back to
// the model once, whose fix is merged onto the reply (edit mode).
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import OpenUI
import Chat

ApplicationWindow {
    id: app
    width: 900; height: 820
    visible: true
    title: "OpenUI chat · " + client.model
    color: Theme.background
    property string recordDir: ""
    /// --send: the first message, sent once the window is up. --quit-after-reply: exit when its reply
    /// has settled (rendered, errors known): 0, or 3 when it has errors; 1 when the request failed.
    property string firstMessage: ""
    property bool quitAfterReply: false
    Component.onCompleted: {
        if (firstMessage === "") return
        if (!client.hasKey) {
            console.warn("openui-chat: --send needs OPENUI_API_KEY")
            if (quitAfterReply) Qt.exit(2)
            return
        }
        Qt.callLater(() => ask(firstMessage))
    }

    ChatClient {
        id: client
        recordDir: app.recordDir
        onDelta: text => {
            const i = messages.count - 1
            messages.setProperty(i, "content", messages.get(i).content + text)
        }
        onFinished: messages.setProperty(messages.count - 1, "streaming", false)
        onFailed: message => {
            messages.setProperty(messages.count - 1, "streaming", false)
            errorBanner.text = message
            if (app.quitAfterReply) {
                console.warn("openui-chat: " + message)
                Qt.exit(1)
            }
        }
    }

    ListModel { id: messages }
    property int corrections: 0

    function history() {
        const out = [{ role: "system", content: ChatLibrary.systemPrompt() }]
        for (let i = 0; i < messages.count; ++i) {
            const m = messages.get(i)
            out.push({ role: m.role, content: m.role === "assistant" && m.previous !== "" ? m.merged : m.content })
        }
        return out
    }
    function ask(text, display, hidden) {
        errorBanner.text = ""
        corrections = hidden ? corrections + 1 : 0
        messages.append({ role: "user", content: text, display: display ?? text, previous: "", merged: "",
                          streaming: false, hidden: !!hidden, savedState: "" })
        const h = history()
        // A correction streams into the reply it fixes, as a patch (edit mode).
        if (hidden) {
            const last = messages.count - 2
            messages.setProperty(last, "previous", messages.get(last).merged)
            messages.setProperty(last, "content", "")
            messages.setProperty(last, "streaming", true)
            messages.move(last, messages.count - 1, 1)
        } else {
            messages.append({ role: "assistant", content: "", display: "", previous: "", merged: "",
                              streaming: true, hidden: false, savedState: "" })
        }
        client.send(h, !hidden)
    }
    /// ActionEvent → the next user turn (continue_conversation) or a link (open_url).
    function onAction(event) {
        if (event.type === "open_url") { Qt.openUrlExternally(event.params.url); return }
        let text = event.humanFriendlyMessage || ""
        if (event.params && event.params.context !== undefined)
            text += "\n\nContext: " + (typeof event.params.context === "string" ? event.params.context : JSON.stringify(event.params.context))
        if (event.formState && Object.keys(event.formState).length)
            text += "\n\nForm state: " + JSON.stringify(event.formState)
        if (event.type !== "continue_conversation") text += "\n\nAction: " + event.type + " " + JSON.stringify(event.params)
        ask(text, event.humanFriendlyMessage || event.type)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Label {
            id: errorBanner
            Layout.fillWidth: true
            visible: text !== "" || !client.hasKey
            text: ""
            padding: 10
            wrapMode: Text.Wrap
            color: Theme.dangerText
            background: Rectangle { color: Theme.dangerBg }
            Component.onCompleted: if (!client.hasKey) text = "Set OPENUI_API_KEY (an OpenUI Cloud key, or a key for OPENUI_BASE_URL) and restart."
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: messages
            spacing: 18
            clip: true
            topMargin: 24; bottomMargin: 24
            leftMargin: 24; rightMargin: 24
            onCountChanged: Qt.callLater(positionViewAtEnd)
            delegate: Message {
                // A delegate with required properties gets no `model` context property: ask for it.
                required property var model
                width: list.width - 48
                role: model.role
                content: model.role === "user" ? model.display : model.content
                onAction: event => app.onAction(event)
                onStateSaved: state => messages.setProperty(index, "savedState", JSON.stringify(state))
                onSettled: (program, correction) => {
                    messages.setProperty(index, "merged", program)
                    if (app.quitAfterReply) {
                        Qt.exit(correction !== "" ? 3 : 0)
                        return
                    }
                    // Send errors back to the model once; its fix patches this reply.
                    if (correction !== "" && app.corrections < 1 && index === messages.count - 1)
                        app.ask(correction, "", true)
                }
            }
        }
        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 16
            TextField {
                id: input
                Layout.fillWidth: true
                placeholderText: "Ask for a dashboard, a form, a comparison…"
                enabled: !client.busy
                onAccepted: send.clicked()
            }
            Button {
                id: send
                text: client.busy ? "Stop" : "Send"
                onClicked: {
                    if (client.busy) { client.cancel(); messages.setProperty(messages.count - 1, "streaming", false); return }
                    if (input.text.trim() === "") return
                    app.ask(input.text.trim())
                    input.text = ""
                }
            }
        }
    }
}

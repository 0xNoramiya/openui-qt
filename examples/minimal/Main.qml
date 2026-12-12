// SPDX-License-Identifier: MIT
// The smallest OpenUI app: a Renderer with the default library, fed a program that "streams" in.
import QtQuick
import QtQuick.Controls.Basic
import OpenUI

ApplicationWindow {
    width: 720; height: 640
    visible: true
    title: "OpenUI minimal"
    color: Theme.background

    readonly property string program: `root = Stack([title, card, form])
title = TextContent("Hello from **OpenUI** in Qt Quick", "large-heavy")
card = Card([CardHeader("Weather", "Lisbon"), TextContent("Sunny, 21°C"), TagBlock(["sun", "breeze"])], "sunk")
form = Form("signup", Buttons([Button("Sign up")]), [FormControl("Email", Input("email", "you@example.com", "email", {required: true, email: true}))])
`
    property int shown: 0

    // Feed the program a few characters at a time, as a model would stream it.
    Timer {
        interval: 16; repeat: true; running: shown < program.length
        onTriggered: shown = Math.min(program.length, shown + 3)
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        Renderer {
            x: 24; y: 24
            width: parent.width - 48
            library: DefaultLibrary
            response: program.slice(0, shown)
            isStreaming: shown < program.length
            onAction: event => console.log("action:", JSON.stringify(event))
            onErrorsChanged: if (errors.length) console.log("errors:", JSON.stringify(errors))
        }
    }
}

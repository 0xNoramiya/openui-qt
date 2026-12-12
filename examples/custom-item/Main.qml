// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls.Basic
import OpenUI

ApplicationWindow {
    id: app
    required property QtObject library
    required property string program
    property int shown: 0
    width: 760; height: 820
    visible: true
    title: "OpenUI: a native C++ item"
    color: Theme.background

    // Stream the response in, about 30 characters per tick, as a model would.
    Timer {
        interval: 30; repeat: true; running: app.shown < app.program.length
        onTriggered: app.shown = Math.min(app.program.length, app.shown + 30)
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        Renderer {
            objectName: "renderer"
            x: 24; y: 24
            width: parent.width - 48
            library: app.library
            response: app.program.slice(0, app.shown)
            isStreaming: app.shown < app.program.length
        }
    }
}

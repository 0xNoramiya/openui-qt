// SPDX-License-Identifier: MIT
// Replay: the rendered UI on the left, the raw stream on the right, errors and timing below.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import OpenUI

ApplicationWindow {
    id: app
    property var streams: []
    property real speed: 1
    property string theme: "system"
    property string framesDir: ""
    property bool quitAtEnd: false
    property bool uiOnly: false
    property bool check: false
    /// --capture: the C++ side drives the stream from a virtual clock through seek(); no timers.
    property bool captureMode: false
    property int current: 0
    property int chunk: 0
    property string text: ""
    property bool playing: false
    property bool holdFrames: false
    property real startedAt: 0
    property real firstPaintMs: -1
    property real totalMs: 0
    visible: true
    title: "OpenUI replay"
    color: Theme.background
    Component.onCompleted: { Theme.mode = theme; play(0) }

    function now() { return captureMode ? clockMs : Date.now() }
    property real clockMs: 0

    function play(i) {
        current = i
        chunk = 0
        text = ""
        firstPaintMs = -1
        renderer.reset()
        startedAt = now()
        playing = streams.length > 0
        if (captureMode) return
        next.interval = 0
        next.restart()
    }

    /// When chunk i is due, in ms after the start: the first at once, then each after its own delay
    /// divided by the speed. The Timer below keeps the same schedule.
    function dueMs(i) {
        const chunks = streams[current] ? streams[current].chunks : []
        let t = 0
        for (let k = 1; k <= i && k < chunks.length; ++k) t += chunks[k].delay / speed
        return t
    }
    /// --capture: show the stream as it is `ms` after the start, then render it now.
    function seek(ms) {
        clockMs = ms
        const s = streams[current]
        if (!s || !playing) return
        let added = ""
        while (chunk < s.chunks.length && dueMs(chunk) <= ms) added += s.chunks[chunk++].text
        if (added !== "") text += added
        if (chunk >= s.chunks.length) {
            playing = false
            totalMs = dueMs(chunk - 1)
        }
        renderer.flush()
    }
    Timer {
        id: next
        onTriggered: {
            const s = app.streams[app.current]
            if (!s || app.chunk >= s.chunks.length) {
                app.playing = false
                app.totalMs = app.now() - app.startedAt
                // Hold the last frame, and let the final render (errors come once the stream
                // ends) settle before quitting.
                app.holdFrames = app.framesDir !== ""
                if (app.holdFrames || app.quitAtEnd) hold.start()
                return
            }
            app.text += s.chunks[app.chunk].text
            app.chunk++
            const n = s.chunks[app.chunk]
            interval = n ? Math.max(0, n.delay / app.speed) : 0
            restart()
        }
    }
    Timer { id: hold; interval: 1500; onTriggered: { app.holdFrames = false; if (app.quitAtEnd) app.finish() } }

    /// --quit-at-end: exit; with --check, with a status that says whether the stream rendered.
    function finish() {
        if (!check) { Qt.quit(); return }
        const s = streams[current]
        const errors = renderer.errors
        console.info("openui-replay: " + (s ? s.name : "no stream") + ": " + chunk + " chunks, " + renderer.nodeCount
                     + " nodes, " + errors.length + " errors, " + totalMs + " ms")
        for (const e of errors) console.info("  " + e.code + ": " + e.message)
        Qt.exit(!s || !renderer.rootNode || renderer.nodeCount === 0 ? 4 : errors.length > 0 ? 3 : 0)
    }

    // R replays the current stream (also with --ui-only, which hides the toolbar).
    Shortcut { sequence: "R"; onActivated: app.play(app.current) }

    header: ToolBar {
        visible: !app.uiOnly
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12; anchors.rightMargin: 12
            ComboBox {
                model: app.streams.map(s => s.name)
                currentIndex: app.current
                onActivated: i => app.play(i)
                implicitWidth: 260
            }
            Button { text: app.playing ? "Restart" : "Replay"; onClicked: app.play(app.current) }
            Label { text: "Speed" }
            Slider { from: 0.25; to: 8; value: app.speed; onMoved: app.speed = value; implicitWidth: 140 }
            Label { text: app.speed.toFixed(2) + "×" }
            Item { Layout.fillWidth: true }
            ComboBox {
                model: ["system", "light", "dark"]
                currentIndex: model.indexOf(Theme.mode)
                onActivated: i => Theme.mode = model[i]
            }
        }
    }

    SplitView {
        anchors.fill: parent
        ScrollView {
            SplitView.preferredWidth: app.uiOnly ? app.width : app.width * 0.62
            contentWidth: availableWidth
            Renderer {
                id: renderer
                objectName: "renderer"
                x: 24; y: 24
                width: parent.width - 48
                library: app.streams[app.current] && app.streams[app.current].library === "chat" ? ChatLibrary : DefaultLibrary
                response: app.text
                isStreaming: app.playing
                onRendered: if (app.firstPaintMs < 0 && rootNode) app.firstPaintMs = app.now() - app.startedAt
                onAction: event => actions.text = JSON.stringify(event, null, 2)
            }
        }
        ColumnLayout {
            visible: !app.uiOnly
            spacing: 0
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                TextArea {
                    readOnly: true
                    text: app.text
                    // The cursor stays at the end, and the view keeps it in sight: the pane follows
                    // the stream as it grows.
                    onTextChanged: cursorPosition = length
                    font.family: Theme.monoFamily
                    font.pixelSize: 12
                    wrapMode: TextEdit.WrapAnywhere
                    color: Theme.text
                    background: Rectangle { color: Theme.foreground }
                }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: 12
                spacing: 6
                Label {
                    text: "chunk " + app.chunk + " / " + (app.streams[app.current] ? app.streams[app.current].chunks.length : 0)
                          + " · nodes " + renderer.nodeCount
                          + (app.firstPaintMs >= 0 ? " · first paint " + app.firstPaintMs + " ms" : "")
                          + (!app.playing && app.totalMs ? " · done in " + app.totalMs + " ms" : "")
                    color: Theme.textSecondary
                }
                Label {
                    Layout.fillWidth: true
                    visible: renderer.errors.length > 0
                    text: renderer.errors.length + " error(s): " + renderer.errors.map(e => (e.statementId ? e.statementId + ": " : "") + e.message).join(" | ")
                    color: Theme.dangerText
                    wrapMode: Text.Wrap
                }
                Label { id: actions; Layout.fillWidth: true; visible: text !== ""; font.family: Theme.monoFamily; font.pixelSize: 11; color: Theme.textSecondary; wrapMode: Text.Wrap }
            }
        }
    }
}

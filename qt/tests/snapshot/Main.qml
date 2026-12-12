// SPDX-License-Identifier: MIT
import QtQuick
import OpenUI

Rectangle {
    id: root
    property string theme: "light"
    property bool chat: false
    color: Theme.background
    implicitHeight: renderer.implicitHeight + 32
    Component.onCompleted: Theme.mode = theme
    Renderer {
        id: renderer
        objectName: "renderer"
        x: 16; y: 16
        width: root.width - 32
        library: root.chat ? ChatLibrary : DefaultLibrary
    }
}

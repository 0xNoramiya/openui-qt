// SPDX-License-Identifier: MIT
import QtQuick
import OpenUI

Rectangle {
    id: root
    required property QtObject library
    color: Theme.background
    Renderer {
        objectName: "renderer"
        x: 16; y: 16
        width: root.width - 32
        library: root.library
    }
}

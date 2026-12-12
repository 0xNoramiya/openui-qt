// SPDX-License-Identifier: MIT
// TextContent(text, size?: small | default | large | small-heavy | large-heavy): markdown body text.
import QtQuick
import OpenUI

OMarkdown {
    property var node
    property var props
    property var ui
    readonly property string size: props.size ?? "default"
    text: props.text ?? ""
    font.pixelSize: size.startsWith("large") ? Theme.fontL : size.startsWith("small") ? Theme.fontS : Theme.fontM
    medium: size.endsWith("heavy")
}

// SPDX-License-Identifier: MIT
// InlineHeader(heading, description?)
import QtQuick
import QtQuick.Layouts
import OpenUI

ColumnLayout {
    property var node
    property var props
    property var ui
    spacing: 2
    visible: !!props.heading || !!props.description
    OMarkdown { Layout.fillWidth: true; text: props.heading ?? ""; visible: text !== ""; medium: true }
    OMarkdown { Layout.fillWidth: true; text: props.description ?? ""; visible: text !== ""; color: Theme.textSecondary }
}

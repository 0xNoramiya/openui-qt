// SPDX-License-Identifier: MIT
// Text in react-ui's typography: Inter, letter-spacing −0.01em, CSS line heights.
import QtQuick
import OpenUI

Text {
    /// CSS line-height multiplier (1.5 body, 1.25 labels and headings, 1.1 titles).
    property real cssLineHeight: 1.5
    property bool medium: false
    property bool bold: false
    color: Theme.text
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontM
    font.weight: bold ? Theme.weightBold : medium ? Theme.weightMedium : Theme.weightRegular
    font.letterSpacing: -0.15  // react-ui: −0.01em at its 14–16px sizes
    lineHeightMode: Text.FixedHeight
    lineHeight: Math.round(font.pixelSize * cssLineHeight)
    wrapMode: Text.Wrap
    verticalAlignment: Text.AlignVCenter
    onLinkActivated: link => Qt.openUrlExternally(link)
    linkColor: Theme.infoText
}

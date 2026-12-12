// SPDX-License-Identifier: MIT
// Label(text)
import QtQuick
import OpenUI

OText {
    property var node
    property var props
    property var ui
    text: props.text ?? ""
}

// SPDX-License-Identifier: MIT
// A card's surface: static (sunk-light, default border) or clickable (raised, interactive border).
import QtQuick
import OpenUI

Rectangle {
    property bool clickable: false
    radius: 14
    color: clickable ? Theme.foreground : Theme.sunkLight
    border.width: 1
    border.color: clickable ? Theme.borderInteractive : Theme.border
}

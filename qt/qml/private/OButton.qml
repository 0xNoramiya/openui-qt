// SPDX-License-Identifier: MIT
// react-ui's Button look (components/Button): variants primary/secondary/tertiary, normal or
// destructive, sizes extra-small (28) to large (40). Also IconButton's when `iconOnly`.
import QtQuick
import QtQuick.Controls.Basic as T
import OpenUI

T.AbstractButton {
    id: control
    property string variant: "primary"
    property string buttonType: "normal"
    property string size: "medium"
    property string iconPath: ""
    property bool iconOnly: false
    property bool circle: false
    property bool fillWidth: false

    readonly property bool destructive: buttonType === "destructive"
    readonly property int h: size === "extra-small" ? 28 : size === "small" ? 32 : size === "large" ? 40 : 36
    readonly property int padH: size === "large" ? 12 : size === "extra-small" ? 8 : 10
    readonly property int r: circle ? h / 2 : size === "extra-small" ? 6 : size === "small" ? 7 : size === "large" ? 10 : 8
    readonly property color fg: {
        if (variant === "primary") return destructive ? "#FFF7F7" : Theme.textAccent
        if (!enabled) return destructive ? Theme.alpha(Theme.dangerText, 0.5) : Theme.textTertiary
        return destructive ? Theme.dangerText : Theme.text
    }
    implicitHeight: h
    implicitWidth: iconOnly ? h : contentRow.implicitWidth + leftPadding + rightPadding
    leftPadding: iconOnly ? 0 : padH
    rightPadding: iconOnly ? 0 : padH
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.Button
    Accessible.name: text

    background: Rectangle {
        radius: control.r
        color: {
            const v = control.variant, d = control.destructive
            if (v === "primary") {
                if (!control.enabled) return d ? Theme.alpha(Theme.destructive, 0.4) : Theme.accentDisabled
                if (control.down) return d ? Theme.destructivePressed : Theme.accent
                if (control.hovered) return d ? Theme.destructiveHover : Theme.accentHover
                return d ? Theme.destructive : Theme.accent
            }
            if (!control.enabled) return d && v === "secondary" ? Theme.alpha(Theme.destructive, 0.02) : "transparent"
            if (control.hovered || control.down) return d ? Theme.alpha(Theme.destructive, 0.08) : Theme.highlight
            return d && v === "secondary" ? Theme.alpha(Theme.destructive, 0.02) : "transparent"
        }
        border.width: 1
        border.color: {
            const v = control.variant
            if (control.visualFocus) return Theme.accent
            if (v === "primary") return Theme.borderAccent
            if (v === "secondary") return control.destructive ? Theme.alpha(Theme.destructive, 0.08) : Theme.borderInteractive
            if (!control.enabled) return Theme.border
            return control.down ? (control.destructive ? Theme.alpha(Theme.destructive, 0.08) : Theme.borderInteractive) : "transparent"
        }
        Behavior on color { ColorAnimation { duration: 120 } }
    }
    contentItem: Item {
        implicitWidth: contentRow.implicitWidth
        implicitHeight: contentRow.implicitHeight
        Row {
            id: contentRow
            x: control.iconOnly ? (parent.width - width) / 2 : 0
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6
            IconGlyph {
                visible: control.iconPath !== ""
                path: control.iconPath
                size: 14
                color: control.fg
                anchors.verticalCenter: parent.verticalCenter
            }
            OText {
                visible: control.text !== "" && !control.iconOnly
                text: control.text
                color: control.fg
                wrapMode: Text.NoWrap
                cssLineHeight: 1.25
                font.pixelSize: control.size === "extra-small" || control.size === "small" ? Theme.fontS : Theme.fontM
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
}

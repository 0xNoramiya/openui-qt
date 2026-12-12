// SPDX-License-Identifier: MIT
// IconButton(name, icon, action?, variant? = secondary, size?, shape?). Never validates a form.
import QtQuick
import OpenUI

OButton {
    property var node
    property var props
    property var ui
    readonly property var iconProps: props.icon && props.icon.props ? props.icon.props : ({})
    text: props.name ?? ""
    iconOnly: true
    iconPath: Icons.path(iconProps.name ?? "", iconProps.category ?? "")
    variant: props.variant ?? "secondary"
    size: props.size ?? "medium"
    circle: props.shape === "circle"
    enabled: ui ? !ui.isStreaming : false
    onClicked: ui.triggerAction(props.name ?? "", props.action)
}

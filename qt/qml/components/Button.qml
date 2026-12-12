// SPDX-License-Identifier: MIT
// Button(label, action?, variant?, type?, size?). In a Form, a primary button validates the form
// first when its action sends something; secondary and tertiary never do (react-ui).
import QtQuick
import OpenUI

OButton {
    id: root
    property var node
    property var props
    property var ui
    property var overrides: ({})

    text: props.label ?? ""
    variant: props.variant === "secondary" ? "secondary" : (props.variant === "tertiary" || props.variant === "ghost") ? "tertiary" : "primary"
    buttonType: props.type === "destructive" ? "destructive" : "normal"
    size: overrides.size ?? props.size ?? "medium"
    enabled: ui ? !ui.isStreaming : false

    function needsValidation() {
        const a = props.action
        if (a && a.kind === "plan") {
            const t = a.stepTypes
            return t.indexOf("continue_conversation") >= 0 || t.indexOf("custom_action") >= 0 || t.indexOf("run_mutation") >= 0
        }
        return true
    }
    onClicked: {
        const v = ui.formValidation
        if (v && (props.variant || "primary") === "primary" && needsValidation() && !v.validateForm()) return
        ui.triggerAction(props.label ?? "", props.action)
    }
}

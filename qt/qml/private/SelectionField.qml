// SPDX-License-Identifier: MIT
// Chips/OptionCards state (react-ui): the form field `name` holds a string (single) or string[]
// (multiple) under componentType; the default is written once streaming ends.
import QtQuick
import OpenUI
import "selection.js" as S

QtObject {
    id: sel
    property var ui
    property var props
    property string componentType
    property string defaultType: "multiple"

    readonly property string type: props && props.type === "single" ? "single" : props && props.type === "multiple" ? "multiple" : defaultType
    readonly property string name: props ? props.name ?? "" : ""
    readonly property var field: ui ? ui.stateField(name, undefined) : null
    readonly property var existing: field ? field.value : undefined
    readonly property var storedDefault: S.storedDefault(type, props ? props.defaultValue : undefined)
    readonly property var selection: S.normalizeSelection(type, existing, props ? props.defaultValue : undefined)
    readonly property bool disabled: ui ? ui.isStreaming : true

    // useHydrateDefaultFieldValue
    function hydrate() {
        if (!ui || disabled) return
        if ((existing === undefined || existing === null) && storedDefault !== undefined)
            ui.setFieldValue(componentType, name, storedDefault, false)
    }
    onDisabledChanged: hydrate()
    onExistingChanged: hydrate()
    onStoredDefaultChanged: hydrate()
    Component.onCompleted: hydrate()

    property FieldRegistration registration: FieldRegistration {
        validation: sel.ui ? sel.ui.formValidation : null
        name: sel.name
        rules: sel.props ? sel.props.rules : undefined
        active: !sel.disabled
        getValue: function () {
            const v = sel.existing ?? sel.storedDefault
            return v === "" || (S.isList(v) && v.length === 0) ? undefined : v
        }
    }

    function isSelected(v) { return selection.indexOf(v) >= 0 }
    function click(v) {
        if (disabled || !ui) return
        const next = S.toggle(type, selection, v)
        const stored = type === "single" ? next[0] : next
        ui.setFieldValue(componentType, name, stored, true)
        registration.validate(type === "single" ? next[0] : (next.length ? next : undefined))
    }
}

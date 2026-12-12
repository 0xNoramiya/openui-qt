// SPDX-License-Identifier: MIT
// Registers a field with its Form's validation while it has rules and the response is not
// streaming (react-ui's registerField effect), and unregisters it on change or destruction.
import QtQuick

QtObject {
    id: reg
    property var validation: null
    property string name
    property var rules
    property bool active: true
    /// Returns the value validateForm checks.
    property var getValue: function () { return undefined }

    readonly property bool hasRules: validation ? validation.hasRules(rules ?? null) : false
    readonly property bool registered: validation !== null && hasRules && active
    property var registeredWith: null
    property string registeredName

    function alive(v) { return v && typeof v.unregisterField === "function" }
    function sync() {
        if (alive(registeredWith)) registeredWith.unregisterField(registeredName)
        registeredWith = null
        if (!registered || !validation) return
        registeredName = name
        registeredWith = validation
        validation.registerField(name, rules, () => reg.getValue())
    }
    onRegisteredChanged: sync()
    onNameChanged: sync()
    onRulesChanged: sync()
    onGetValueChanged: sync()
    onValidationChanged: sync()
    Component.onCompleted: sync()
    Component.onDestruction: if (alive(registeredWith)) registeredWith.unregisterField(registeredName)

    // The validator can be gone at teardown (focus leaves a field while the form is destroyed).
    function validate(value) { if (hasRules && alive(validation)) validation.validateField(name, value, rules) }
    function clearError() { if (alive(validation)) validation.clearFieldError(name) }
}

// SPDX-License-Identifier: MIT
// The OpenUI delegate for ImageViewport. Its root object is the C++ item itself: this file only
// maps props to properties and the item's drag requests to the bound $variables.
import QtQuick
import CustomItem

ImageViewport {
    id: viewport
    property var node
    property var props
    property var ui
    // Two-way: a $variable when the model binds one, a local value otherwise.
    readonly property var zoomField: ui ? ui.stateField("zoom", props.zoom) : null
    readonly property var brightnessField: ui ? ui.stateField("brightness", props.brightness) : null

    function num(v, fallback) { return typeof v === "number" && isFinite(v) ? v : fallback }

    source: props.source ?? ""
    zoom: num(zoomField ? zoomField.value : undefined, 1)
    brightness: num(brightnessField ? brightnessField.value : undefined, 0)
    contrast: num(props.contrast, 1)
    implicitWidth: 480
    implicitHeight: 320

    onAdjustRequested: (zoom, brightness) => {
        if (zoomField) zoomField.setValue(zoom)
        if (brightnessField) brightnessField.setValue(brightness)
    }
}

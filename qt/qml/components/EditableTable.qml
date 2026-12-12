// SPDX-License-Identifier: MIT
// EditableTable(name?, columns?, data?): edits stay local until "Save Changes", which stores the
// rows as [{id, values}] in the form named `name` (field `name`) and sends "Save Changes".
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import OpenUI

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    spacing: 8

    readonly property string name: props.name ?? ""
    readonly property var columns: props.columns ? Array.prototype.slice.call(props.columns).map(c => ({
        type: c.type ?? "text", key: c.key ?? "default", header: c.header ?? "", width: c.width, options: c.options ? Array.prototype.slice.call(c.options) : [] })) : []
    readonly property var field: ui ? ui.stateField(name, undefined) : null
    readonly property var stored: ui && field ? ui.getFormFieldValue(name, name) : undefined
    readonly property var source: {
        const s = stored !== undefined && stored !== null ? stored : props.data
        return s ? Array.prototype.slice.call(s) : []
    }
    property var rows: []
    property var baseline: null
    readonly property int changes: {
        if (!baseline) return 0
        let n = 0
        for (const r of rows) {
            const b = baseline[r.id]
            if (!b) continue
            for (const c of columns) if (r[c.key] !== b[c.key]) n++
        }
        return n
    }
    function toRows(src) {
        return src.map(d => {
            const r = { id: String(d.id) }
            const vals = d.values ? Array.prototype.slice.call(d.values) : []
            columns.forEach((c, i) => r[c.key] = vals[i])
            return r
        })
    }
    function fromRows(rs) { return rs.map(r => ({ id: r.id, values: columns.map(c => r[c.key]) })) }
    function sync() {
        rows = toRows(source)
        if (!baseline && ui && !ui.isStreaming) {
            const b = {}
            for (const r of rows) b[r.id] = Object.assign({}, r)
            baseline = b
        }
    }
    onSourceChanged: sync()
    onColumnsChanged: sync()
    Connections { target: root.ui; function onIsStreamingChanged() { root.sync() } }
    Component.onCompleted: sync()

    function commitCell(r, c, text) {
        const col = columns[c]
        let v = text
        if (col.type === "number") { v = parseFloat(text); if (!isFinite(v)) v = 0 }
        const next = rows.slice()
        next[r] = Object.assign({}, next[r])
        next[r][col.key] = v
        rows = next
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: table.implicitHeight + 2
        radius: 14
        color: "transparent"
        border.width: 1; border.color: Theme.border
        clip: true
        Flickable {
            x: 1; y: 1
            width: parent.width - 2
            height: table.implicitHeight
            contentWidth: Math.max(width, table.implicitWidth)
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Column {
                id: table
                readonly property real colW: Math.max(120, (parent.width) / Math.max(1, root.columns.length))
                Row {
                    Repeater {
                        model: root.columns
                        delegate: Item {
                            required property var modelData
                            width: modelData.width ?? table.colW; height: 45
                            RowLayout {
                                x: 12; anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - 24
                                spacing: 6
                                IconGlyph {
                                    path: Icons.path(parent.parent.modelData.type === "number" ? "hash" : parent.parent.modelData.type === "date-single" ? "calendar"
                                                     : parent.parent.modelData.type === "select" ? "list" : parent.parent.modelData.type === "url" ? "link" : "type")
                                    size: 14; color: Theme.textSecondary
                                }
                                OText { Layout.fillWidth: true; text: parent.parent.modelData.header; color: Theme.textSecondary; font.pixelSize: Theme.fontS; wrapMode: Text.NoWrap; elide: Text.ElideRight }
                            }
                        }
                    }
                }
                Rectangle { width: table.implicitWidth; height: 1; color: Theme.border }
                Repeater {
                    model: root.rows.length
                    delegate: Rectangle {
                        id: rowItem
                        required property int index
                        width: table.implicitWidth
                        height: 45
                        color: index % 2 === 1 ? Theme.highlightSubtle : "transparent"
                        Row {
                            Repeater {
                                model: root.columns.length
                                delegate: Item {
                                    required property int index
                                    readonly property var col: root.columns[index]
                                    readonly property var v: root.rows[rowItem.index] ? root.rows[rowItem.index][col.key] : undefined
                                    width: col.width ?? table.colW; height: 45
                                    T.TextField {
                                        visible: parent.col.type !== "select"
                                        anchors.fill: parent; anchors.margins: 4
                                        text: parent.v === undefined || parent.v === null ? "" : String(parent.v)
                                        font.family: Theme.fontFamily; font.pixelSize: Theme.fontS
                                        color: parent.col.type === "url" ? Theme.infoText : Theme.text
                                        leftPadding: 8
                                        background: Rectangle { radius: 6; color: parent.activeFocus ? Theme.foreground : "transparent"; border.width: parent.activeFocus ? 1 : 0; border.color: Theme.borderEmphasis }
                                        onEditingFinished: root.commitCell(rowItem.index, parent.index, text)
                                        Keys.onEscapePressed: { text = parent.v === undefined || parent.v === null ? "" : String(parent.v); focus = false }
                                    }
                                    T.ComboBox {
                                        visible: parent.col.type === "select"
                                        anchors.fill: parent; anchors.margins: 4
                                        model: parent.col.options.map(o => o.label)
                                        currentIndex: parent.col.options.findIndex(o => o.value === parent.v)
                                        font.family: Theme.fontFamily; font.pixelSize: Theme.fontS
                                        onActivated: i => root.commitCell(rowItem.index, parent.index, parent.col.options[i].value)
                                    }
                                }
                            }
                        }
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border; visible: rowItem.index < root.rows.length - 1 }
                    }
                }
            }
        }
    }
    RowLayout {
        visible: root.changes > 0
        Layout.fillWidth: true
        spacing: 8
        OText { Layout.fillWidth: true; text: root.changes + (root.changes === 1 ? " change made" : " changes made"); color: Theme.textSecondary; font.pixelSize: Theme.fontS }
        OButton {
            text: "Reset"; variant: "secondary"; size: "small"
            onClicked: root.rows = root.rows.map(r => Object.assign({}, root.baseline[r.id] ?? r))
        }
        OButton {
            text: "Save Changes"; size: "small"
            onClicked: {
                root.ui.setFormFieldValue(root.name, "EditableTable", root.name, root.fromRows(root.rows), true)
                root.ui.triggerFormAction("Save Changes", root.name)
                const b = {}
                for (const r of root.rows) b[r.id] = Object.assign({}, r)
                root.baseline = b
            }
        }
    }
}

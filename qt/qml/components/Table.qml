// SPDX-License-Identifier: MIT
// Table(columns: Col[]): column-major data (rows = the longest Col), 10 rows a page, zebra rows.
// Cells holding a component (e.g. a Tag) render it.
import QtQuick
import QtQuick.Layouts
import OpenUI
import "../private/nodes.js" as Nodes

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    spacing: 8

    readonly property var cols: Nodes.list(props.columns)
    readonly property var colData: cols.map(c => c.props.data ? (c.props.data.count !== undefined ? c.props.data.nodes : Array.prototype.slice.call(c.props.data)) : [])
    readonly property int rowCount: colData.reduce((m, d) => Math.max(m, d.length), 0)
    readonly property int pages: Math.max(1, Math.ceil(rowCount / 10))
    property int page: 1
    onPagesChanged: if (page > pages) page = pages
    readonly property bool loading: ui ? ui.isQueryLoading && rowCount === 0 : false
    readonly property int shownRows: loading ? 5 : Math.max(0, Math.min(10, rowCount - (page - 1) * 10))

    function cell(c, r) {
        const v = colData[c] ? colData[c][r] : undefined
        return v === undefined || v === null ? "" : v
    }
    function isNode(v) { return v !== null && typeof v === "object" && v.typeName !== undefined }

    // Column widths are measured once from the text (a component cell counts as 120px), not fed
    // back from each cell: that feedback re-evaluated every cell per measurement.
    FontMetrics { id: cellMetrics; font.family: Theme.fontFamily; font.pixelSize: Theme.fontS }
    readonly property var colWidths: cols.map((c, ci) => {
        let w = cellMetrics.advanceWidth(String(c.props.label ?? ""))
        const d = colData[ci] ?? []
        for (let r = 0; r < Math.min(d.length, 200); ++r) {
            const v = d[r]
            w = Math.max(w, isNode(v) ? 120 : cellMetrics.advanceWidth(v === null || v === undefined ? "" : String(v)))
        }
        return Math.ceil(w) + 24
    })
    readonly property real naturalWidth: colWidths.reduce((a, b) => a + b, 0)
    // As a browser lays out an auto-width table: when the columns fit, the spare width is shared in
    // proportion to each column's content; when they don't, each keeps its width and the table
    // scrolls sideways (contentWidth below).
    function colWidth(i, total) {
        const w = colWidths[i] ?? 0
        return naturalWidth > 0 && naturalWidth < total ? w * total / naturalWidth : w
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: flick.implicitHeight + 2
        radius: 14
        color: "transparent"
        border.width: 1; border.color: Theme.border
        clip: true
        Flickable {
            id: flick
            x: 1; y: 1
            width: parent.width - 2
            implicitHeight: grid.implicitHeight
            height: implicitHeight
            contentWidth: Math.max(width, root.naturalWidth)
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Column {
                id: grid
                width: flick.contentWidth
                Row {
                    Repeater {
                        model: root.cols.length
                        delegate: Item {
                            required property int index
                            width: root.colWidth(index, grid.width)
                            height: 45
                            Text {
                                x: 12; anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - 24
                                text: root.cols[parent.index] ? root.cols[parent.index].props.label ?? "" : ""
                                color: Theme.textSecondary
                                font.family: Theme.fontFamily; font.pixelSize: Theme.fontS
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
                Rectangle { width: grid.width; height: 1; color: Theme.border }
                Repeater {
                    model: root.shownRows
                    delegate: Rectangle {
                        id: rowItem
                        required property int index
                        readonly property int r: (root.page - 1) * 10 + index
                        width: grid.width
                        height: Math.max(45, cells.childrenRect.height)
                        color: index % 2 === 1 ? Theme.highlightSubtle : "transparent"
                        Row {
                            id: cells
                            Repeater {
                                model: root.cols.length
                                delegate: Item {
                                    id: cell
                                    required property int index
                                    readonly property var v: root.loading ? "" : root.cell(index, rowItem.r)
                                    readonly property bool component: root.isNode(v)
                                    width: root.colWidth(index, grid.width)
                                    height: Math.max(45, component && cellNode.item ? cellNode.item.implicitHeight + 24 : 45)
                                    Rectangle {
                                        visible: root.loading
                                        x: 12; anchors.verticalCenter: parent.verticalCenter
                                        width: parent.width * 0.6; height: 12; radius: 4
                                        color: Theme.sunk
                                    }
                                    Text {
                                        visible: !root.loading && !cell.component
                                        x: 12; anchors.verticalCenter: parent.verticalCenter
                                        text: cell.component ? "" : String(cell.v)
                                        color: Theme.text
                                        font.family: Theme.fontFamily; font.pixelSize: Theme.fontS
                                    }
                                    Loader {
                                        id: cellNode
                                        active: cell.component
                                        x: 12; anchors.verticalCenter: parent.verticalCenter
                                        sourceComponent: RenderNode { node: cell.v }
                                    }
                                }
                            }
                        }
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border; visible: rowItem.index < root.shownRows - 1 }
                    }
                }
            }
        }
    }
    Loader {
        active: root.pages > 1
        visible: active
        Layout.alignment: Qt.AlignRight
        sourceComponent: RowLayout {
        spacing: 8
        OButton { variant: "secondary"; size: "small"; iconOnly: true; iconPath: Icons.path("chevron-left"); text: "Previous page"; enabled: root.page > 1; onClicked: root.page-- }
        Text { text: root.page + " / " + root.pages; font.pixelSize: 13; color: "#6B7280"; font.family: Theme.fontFamily }
        OButton { variant: "secondary"; size: "small"; iconOnly: true; iconPath: Icons.path("chevron-right"); text: "Next page"; enabled: root.page < root.pages; onClicked: root.page++ }
        }
    }
}

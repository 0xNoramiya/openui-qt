// SPDX-License-Identifier: MIT
// The shared card-block layout (react-ui components/_shared/cards): grid rows of up to
// `maxPerRow` (2 columns at ≤768px, 1 at ≤480px) or a horizontal carousel. With a block `action`,
// cards are clickable: the action runs with the card's label and item context.
import QtQuick
import QtQuick.Layouts
import OpenUI
import "selection.js" as S
import "nodes.js" as Nodes

Item {
    id: root
    property var props
    property var ui
    property int maxPerRow: 3
    property int carouselWidth: 280
    property int carouselWidthSmall: 240
    property bool gridOnly: false
    /// (itemProps, index) → the label sent with the action
    property var labelFor: function (p, i) { return "Card " + (i + 1) }
    /// (itemProps, index) → item context ("Selected item: {...}")
    property var contextFor: function (p, i) { return ({ itemIndex: i }) }

    readonly property var items: Nodes.list(props.items)
    readonly property bool clickable: !!props.action && !(ui ? ui.isStreaming : true)
    readonly property bool carousel: !gridOnly && props.layout === "carousel"
    readonly property real gap: typeof props.gap === "number" ? props.gap : (typeof props.gap === "string" && parseFloat(props.gap) > 0 ? parseFloat(props.gap) : 12)
    readonly property var rows: {
        const sizes = S.rowsFor(items.length, maxPerRow, width, props.responsive !== false), out = []
        let i = 0
        for (const s of sizes) { out.push(items.slice(i, i + s).map((n, k) => ({ node: n, index: i + k }))); i += s }
        return out
    }
    implicitWidth: 600
    implicitHeight: carousel ? strip.implicitHeight : grid.implicitHeight

    function activate(n, i) {
        if (!clickable) return
        ui.triggerAction(labelFor(n.props, i), props.action, contextFor(n.props, i))
    }

    component Card: RenderNode {
        id: card
        property var entry
        property int idx
        node: entry
        overrides: ({ clickable: root.clickable })
        scale: tap.containsMouse && root.clickable ? 0.995 : 1
        Behavior on scale { NumberAnimation { duration: 200 } }
        Accessible.role: root.clickable ? Accessible.Button : Accessible.Grouping
        Accessible.name: root.labelFor(entry ? entry.props : ({}), idx)
        activeFocusOnTab: root.clickable
        Keys.onReturnPressed: root.activate(entry, idx)
        Keys.onSpacePressed: root.activate(entry, idx)
        MouseArea {
            id: tap
            anchors.fill: parent
            enabled: root.clickable
            hoverEnabled: root.clickable
            cursorShape: root.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: root.activate(card.entry, card.idx)
        }
        Rectangle {
            anchors.fill: parent; anchors.margins: -4
            radius: 18; color: "transparent"
            border.width: 2; border.color: Theme.borderAccent
            visible: card.activeFocus
        }
    }

    ColumnLayout {
        id: grid
        visible: !root.carousel
        width: root.width
        spacing: root.gap
        Repeater {
            model: root.carousel ? [] : root.rows
            delegate: RowLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: root.gap
                Repeater {
                    model: modelData
                    delegate: Card {
                        required property var modelData
                        entry: modelData.node
                        idx: modelData.index
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 1
                    }
                }
            }
        }
    }
    ListView {
        id: strip
        visible: root.carousel
        width: root.width
        implicitHeight: contentItem.childrenRect.height + 8
        height: implicitHeight
        orientation: ListView.Horizontal
        spacing: root.gap
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: root.carousel ? root.items : []
        delegate: Card {
            required property var modelData
            required property int index
            y: 4
            entry: modelData
            idx: index
            width: root.width <= 480 ? root.carouselWidthSmall : root.carouselWidth
        }
    }
}

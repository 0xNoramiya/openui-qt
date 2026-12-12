// SPDX-License-Identifier: MIT
// Tabs(items: TabItem[]): a strip of triggers over the active tab's content. While streaming, the
// active tab follows whichever tab's content grows, until the user picks one (react-ui).
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import OpenUI
import "../private/nodes.js" as Nodes

ColumnLayout {
    id: root
    property var node
    property var props
    property var ui
    spacing: 18
    visible: tabs.length > 0

    readonly property var tabs: Nodes.list(props.items).filter(n => n.props.value !== null && n.props.value !== undefined)
    property string active: ""
    property bool userPicked: false
    property var sizes: ({})
    readonly property var activeNode: tabs.find(n => String(n.props.value) === active) ?? null

    function measure() {
        const next = {}
        let grown = null
        for (const t of tabs) {
            const v = String(t.props.value)
            next[v] = t.deepRevision
            if (sizes[v] !== undefined && next[v] !== sizes[v]) grown = v
        }
        if (active === "" && tabs.length) active = String(tabs[0].props.value)
        if (!userPicked && grown !== null && ui && ui.isStreaming) active = grown
        sizes = next
    }
    onTabsChanged: measure()
    Connections {
        target: root.ui
        function onIsStreamingChanged() { root.measure() }
    }
    Instantiator {
        model: root.tabs
        delegate: Connections {
            required property var modelData
            target: modelData
            function onDeepRevisionChanged() { root.measure() }
        }
    }

    Item {
        Layout.fillWidth: true
        implicitHeight: strip.implicitHeight
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
        Flickable {
            id: strip
            width: parent.width
            implicitHeight: triggers.implicitHeight
            height: implicitHeight
            contentWidth: triggers.implicitWidth
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Row {
                id: triggers
                spacing: 18
                Repeater {
                    model: root.tabs
                    delegate: T.AbstractButton {
                        id: trigger
                        required property var modelData
                        readonly property bool current: String(modelData.props.value) === root.active
                        hoverEnabled: true
                        topPadding: 8; bottomPadding: 8
                        Accessible.role: Accessible.PageTab
                        Accessible.name: modelData.props.trigger ?? ""
                        contentItem: OText {
                            text: trigger.modelData.props.trigger ?? ""
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                            width: Math.min(implicitWidth, 232)
                            cssLineHeight: 1.25
                            medium: trigger.current
                            color: trigger.current || trigger.hovered ? Theme.text : Theme.textSecondary
                        }
                        background: Item {
                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: parent.width; height: 1.5
                                color: Theme.borderSelected
                                visible: trigger.current
                            }
                        }
                        onClicked: { root.userPicked = true; root.active = String(modelData.props.value) }
                    }
                }
            }
        }
    }
    NodeColumn {
        Layout.fillWidth: true
        spacing: 18
        nodes: root.activeNode ? root.activeNode.props.content : null
    }
}

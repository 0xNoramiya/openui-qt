// SPDX-License-Identifier: MIT
// OverviewCardBlock(items, layout?, responsive?, action?, gap?): up to 3 per row.
import OpenUI

CardBlock {
    property var node
    maxPerRow: 3
    carouselWidth: 240
    carouselWidthSmall: 200
    labelFor: (p, i) => (p.top && p.top.props ? (p.top.props.title ?? p.top.props.value) : undefined) ?? p.id ?? ("Overview card " + (i + 1))
    contextFor: (p, i) => ({
        itemIndex: i, itemId: p.id,
        itemTitle: p.top && p.top.props ? (p.top.props.title ?? p.top.props.value) : undefined,
        itemSubtitle: p.top && p.top.props ? (p.top.props.subtitle ?? p.top.props.subtext) : undefined,
        itemMetricValue: p.bottom && p.bottom.props ? p.bottom.props.value : undefined })
}

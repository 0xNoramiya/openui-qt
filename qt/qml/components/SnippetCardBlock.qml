// SPDX-License-Identifier: MIT
// SnippetCardBlock(items, layout? = grid, responsive?, action?, gap?): up to 2 per row.
import OpenUI

CardBlock {
    property var node
    maxPerRow: 2
    gridOnly: true
    function str(v) { return typeof v === "string" ? v : undefined }
    labelFor: (p, i) => (p.lhs && p.lhs.props ? p.lhs.props.title : undefined) ?? p.id ?? ("Snippet card " + (i + 1))
    contextFor: (p, i) => ({
        itemIndex: i, itemId: p.id,
        itemTitle: p.lhs && p.lhs.props ? p.lhs.props.title : undefined,
        itemSubtitle: p.lhs && p.lhs.props ? p.lhs.props.subtitle : undefined,
        itemValue: p.rhs && p.rhs.props ? p.rhs.props.value : undefined })
}

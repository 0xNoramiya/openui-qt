// SPDX-License-Identifier: MIT
// ContextCardBlock(items, layout?, responsive?, action?, gap?): up to 3 per row.
import OpenUI

CardBlock {
    property var node
    maxPerRow: 3
    function titleOf(p) { return typeof p.title === "string" ? p.title : p.title && p.title.props ? p.title.props.text : undefined }
    labelFor: (p, i) => titleOf(p) || p.id || ("Context card " + (i + 1))
    contextFor: (p, i) => ({ itemIndex: i, itemId: p.id, itemTitle: titleOf(p), itemBody: p.body,
                             itemBgColor: p.bgColor, itemBgImageSrc: p.bgImageSrc, itemBgImageAlt: p.bgImageAlt })
}

// SPDX-License-Identifier: MIT
// VisualCardBlock(items, layout?, responsive?, action?, gap?): up to 3 per row.
import OpenUI

CardBlock {
    property var node
    maxPerRow: 3
    carouselWidth: 320
    carouselWidthSmall: 280
    labelFor: (p, i) => (p.body && p.body.props ? p.body.props.value : "") || (p.tag && p.tag.props ? p.tag.props.text : "") || p.id || ("Visual card " + (i + 1))
    contextFor: (p, i) => ({ itemIndex: i, itemId: p.id,
                             itemTag: p.tag && p.tag.props ? p.tag.props.text : undefined,
                             itemBody: p.body && p.body.props ? p.body.props.value : undefined,
                             itemBodySubtext: p.body && p.body.props ? p.body.props.subtext : undefined,
                             itemBgImageSrc: p.bgImageSrc, itemBgImageAlt: p.bgImageAlt })
}

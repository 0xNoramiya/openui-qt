// SPDX-License-Identifier: MIT
// CompositeCardBlock(items, layout?, responsive?, action?, gap?): up to 2 per row.
import OpenUI

CardBlock {
    property var node
    maxPerRow: 2
    carouselWidth: 320
    carouselWidthSmall: 280
    function header(p) {
        const h = p.header && p.header.props ? p.header.props : {}
        const first = (...vs) => vs.find(v => typeof v === "string")
        return { title: first(h.title, h.value), subtitle: first(h.subtitle, h.subtext), alt: first(h.alt) }
    }
    labelFor: (p, i) => { const h = header(p); return h.title || h.alt || p.id || ("Composite card " + (i + 1)) }
    contextFor: (p, i) => {
        const h = header(p)
        const body = p.body ? (p.body.count !== undefined ? p.body.count : p.body.length) : 0
        const f = p.footer ?? {}
        return { itemIndex: i, itemId: p.id, itemHeaderTitle: h.title, itemHeaderSubtitle: h.subtitle, itemHeaderAlt: h.alt,
                 itemBodyCount: body,
                 itemFooterPrice: f.price && f.price.props ? f.price.props.value : undefined,
                 itemFooterButtonLabel: f.button && f.button.props ? f.button.props.label : undefined }
    }
}

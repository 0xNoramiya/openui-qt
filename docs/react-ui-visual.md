# react-ui visual reference (for the Qt Quick port)

This document records the visual and behavioral details of OpenUI's React `react-ui` package, which the Qt Quick/QML components in this repo copy. It was written from the sources in `ref/openui/packages/react-ui/src`. Every path below is relative to that folder. `genui-lib/<X>` is the LLM-facing wrapper: it decides which props are read, the defaults, and the mapping. `components/<X>` is the visual component (TSX + SCSS). Colors are given as token names. Section 1 lists each token's light and dark values. `node_modules` is absent, so values that live in a dependency (Radix, lucide-react, d3, react-syntax-highlighter) are labeled as such. Those values are not verified here.

Conventions: "body default" means typography mixin `typography(body, default)` (see 1.4). Px values come straight from the token scale. In a `typography(...)` mixin, "400/560" means the CSS `font-weight`. The Inter `wght` axis is then set separately: regular = 440 (light) / 420 (dark), medium = 560.

---

## 1. Design tokens (`openui-defaults.scss`, `cssUtils.scss`)

The source defines every color as `oklch()`. The hex values below come from a standard OKLCH→sRGB conversion done for this doc, and they land on the Tailwind palette (blue-600 #2563EB, etc.). `@a` means alpha. For QML `#AARRGGBB`, the alpha hex values are: 2%→05, 4%→0A, 6%→0F, 8%→14, 12%→1F, 16%→29, 20%→33, 30%→4D, 32%→52, 40%→66, 50%→80, 60%→99, 80%→CC. Dark mode is used when `prefers-color-scheme: dark` (unless `data-openui-theme="light"`) or when `data-openui-theme="dark"`. Both selectors give identical values.

### 1.1 Surfaces
| token | light | dark | used for |
|---|---|---|---|
| background | #F5F5F5 | #0A0A0A | page / chat background |
| foreground | #FDFDFD | #171717 | raised surface: carousel items, modal, clickable cards, popovers |
| popover-background | #FDFDFD | #171717 | menus |
| sunk-light | #030303 @2% | #FDFDFD @2% | static card-block cards |
| sunk | #030303 @4% | #FDFDFD @4% | Tag neutral, list indicators, inline code, sunk Card |
| sunk-deep | @8% | @8% | |
| elevated-light / elevated / elevated-strong / elevated-intense | @4 / @8 / @16 / @32% | same alphas on #FDFDFD | Steps number bubble (elevated) |
| highlight-subtle / highlight / highlight-strong / highlight-intense | @2 / @4 / @8 / @32% | @2 / @4 / @8 / @30% (#FDFDFD) | zebra rows, IconTag neutral, ContextCard |
| overlay | #000000 @40% | #000000 @60% | modal scrim, ContextCard image scrim |
| inverted-background | #030303 | #FDFDFD | IconTag "inverted" |
| info-background | #3B82F6 @12% | same | |
| success-background | #16A34A @12% | same | |
| alert-background (warning) | #EAB305 @16% | same | |
| danger-background | #DC2626 @12% | same | |
| purple-background / pink-background | #A855F7 @12% / #DB2777 @12% | same | |

Light mode alphas are over near-black #030303. Dark mode alphas are over near-white #FDFDFD, so "sunk" is a slight darkening in light mode and a slight lightening in dark mode.

### 1.2 Text
| token | light | dark |
|---|---|---|
| text-neutral-primary (and -link) | #030303 | #FAFAFA |
| text-neutral-secondary | #030303 @60% | #FAFAFA @60% |
| text-neutral-tertiary | #030303 @20% | #FAFAFA @20% |
| text-brand | #2563EB | #2563EB |
| text-white / text-black | #FFFFFF / #000000 | same |
| text-accent-primary / -secondary / -tertiary (text on accent fills) | #FDFDFD / @50% / @20% | same |
| text-info-primary | #1E40AF | #93C5FD |
| text-success-primary | #166534 | #86EFAC |
| text-alert-primary (warning) | #854D0F | #FDE046 |
| text-danger-primary | #B91C1C | #FCA5A5 |
| text-danger-secondary / -tertiary | #F87171 / #FCA5A5 | #FECACA / #FEE2E2 |
| text-pink-primary / text-purple-primary | #9D174D / #6B21A8 | #F9A8D4 / #D8B4FE |
| *-inverted (info/success/alert/pink/purple) | #DBEAFE / #DCFCE7 / #FEF9C3 / #FCE7F3 / #F3E8FF | same |
| text-danger-inverted-primary/-secondary/-tertiary | #FFF7F7 / @50% / @30% | same |

### 1.3 Interactive and borders (same in both themes unless two values are shown)
| token | value |
|---|---|
| interactive-accent-default / -pressed | #2563EB |
| interactive-accent-hover | #2563EB @80% |
| interactive-accent-disabled | #2563EB @40% |
| interactive-destructive-default / -hover / -pressed / -disabled | #DC2626 @2% / @8% / @10% / @2% |
| interactive-destructive-accent-default / -hover / -pressed / -disabled | #DC2626 / #EF4444 / #B91C1C / #DC2626 @40% |
| border-default | light #030303 @6%, dark #FDFDFD @6% |
| border-interactive | light @12%, dark @12% |
| border-interactive-emphasis | light #030303 @30%, dark #FDFDFD @40% |
| border-interactive-selected | light #030303, dark #FAFAFA |
| border-accent / -emphasis | light #2563EB @8% / @30%, dark @20% / @40% |
| border-info / -emphasis | #3B82F6 @8% / #2563EB |
| border-alert / -emphasis | #FACC16 @8% / #CA8A06 |
| border-success / -emphasis | #16A34A @8% / #16A34A |
| border-danger / -emphasis | #DC2626 @8% / #DC2626 |
| chat-user-response-bg | light #030303 @8%, dark #FDFDFD @8% |

The brand/accent color is blue #2563EB in both themes, and there is no separate dark accent. All black and white alphas are composited over whatever surface lies underneath.

### 1.4 Spacing, radius, typography, shadows
- **Spacing** (`space-*`): 000=0, 3xs=2, 2xs=4, xs=6, s=8, s-m=10, m=12, m-l=16, l=18, xl=24, 2xl=36, 3xl=48 px.
- **Radius** (`radius-*`): none=0, 3xs=1, 2xs=2, xs=4, s=6, m=8, l=10, xl=12, 2xl=14, 3xl=16, 4xl=20, 5xl=24, 6xl=28, 7xl=32, 8xl=40, 9xl=48, full=9999.
- **Fonts**: body/heading/label/numbers = "Inter", sans-serif; code = "SFMono-Regular", Menlo, monospace. Weights: regular 400, medium 560, bold 600, heavy 700. Letter-spacing −0.01em everywhere except heading-lg/xl (−0.1px) and code (0). No `font-variant-numeric` is set, so the "number" styles are Inter with the same metrics as body text.
- **Typography mixin table** (weight size/line-height):

| mixin | value |
|---|---|
| body small / default / large | 400 14/1.5, 400 16/1.5, 400 18/1.5 |
| body small-heavy / heavy / large-heavy | 560 14/1.5, 560 16/1.5, 560 18/1.5 |
| body link, body medium | = body default |
| label extra-small / small / default / large | 400 12/1.25, 400 14/1.25, 400 16/1.25, 400 18/1.25 (heavy variants: 560) |
| heading extra-small / small / medium / large / xl | 600 16/1.25, 600 18/1.25, 600 24/1.1, 600 28/1.1, 700 32/1.1 |
| number extra-small / small / default / large | 400 12/1.5, 400 14/1.5, 400 16/1.5, 400 18/1.5 (…-heavy = 560) |
| number heading-small / title-medium (heading-medium) / title (heading, heading-large) / heading-xl | 600 18/1.25, 600 24/1.1, 600 28/1.1, 600 32/1.1 |
| code small / default (heavy = 700) | 400 12/1.5, 400 14/1.5 mono |

- **Shadows** (light; the dark theme uses the same geometry with roughly 2–3× the alpha):
  - s: `0 1 3 -2 rgba(0,0,0,.02), 0 2 5 -2 rgba(0,0,0,.04)` (dark .06/.10)
  - m: `0 4 6 -2 .025, 0 2 2 -2 .05` (dark .08/.12)
  - l: `0 4 4 -2 .05, 0 4 8 -2 .04` (dark .12/.10)
  - xl: `0 8 16 -4 .08, 0 16 32 -6 .12` (dark .16/.20)
  - 2xl: `0 12 24 -6 .12, 0 24 48 -8 .16` (dark .20/.24)
  - 3xl: `0 16 32 -8 .16, 0 32 64 -12 .22` (dark .24/.28)
- **Responsive container breakpoints** (`hooks/useResponsiveContainer.ts`, measured on the container width): mobile <480, tablet 480–800, desktop >800.
- **Chart palette**: covered in the Charts section. The default light/dark themes (`../react-components/src/components/ThemeProvider/defaultTheme.ts`) define **no** chart palette keys. Every chart therefore falls back to the built-in blue ramp `OCEAN_DEFAULT`, which is the same in both themes.

---

## 2. Layout

### Stack (`genui-lib/Stack`), root of the non-chat library
- Props, in schema order: `children[]`, `direction` row|column (default **column**), `gap` none|xs|s|m|l|xl|2xl (default **m**), `align`, `justify`, `wrap` bool.
- gap: none 0, xs 6, s 8, m 12, l 18, xl 24, 2xl 36 px. An unknown value falls back to m.
- align (cross-axis): start / center / end / stretch / baseline map to flex-start / center / flex-end / stretch / baseline. When unset, CSS defaults to stretch.
- justify (main axis): start / center / end / between / around / evenly map to flex-start / center / flex-end / space-between / space-around / space-evenly. When unset, the default is flex-start.
- `wrap: true` turns on flex-wrap. With wrap, justify "between" is downgraded to "start".
- No padding, background or border.

### Card (`genui-lib/Card`, `components/Card`)
- Props: `children[]`, `variant` card|sunk|clear (default **card**), plus all Stack flex props. Defaults: direction column, gap m (12), align **stretch**, justify start, nowrap.
- Always `width:100%`, `flex:1`, `min-width:0`, so sibling Cards in a row Stack share the width equally.
- Base style: 1px transparent border, text-neutral-primary, body default. The component's own gap (24) is overridden by the wrapper's gap.
- `card`: **no background, padding or radius in react-ui CSS.** It is fully transparent despite the "elevated" description, so any elevation must come from the host.
- `sunk`: padding 18, radius 16, bg sunk, border 1px border-default, shadow-m.
- `clear`: padding 0 18 (horizontal only), radius 16, transparent.
- **Chat library root Card** (`genui-lib/openuiChatLibrary.tsx` `ChatCard`): props `children[]` and `sources[]`. It is always a vertical column with gap 12 and variant card (transparent). It appends a Sources strip when `sources` is present.

### Tabs / TabItem (`genui-lib/Tabs`, `components/Tabs`)
- `Tabs(items: TabItem[])`. `TabItem(value, trigger, content[])`. Items without a `value` are dropped. If there are no items, nothing renders.
- Behavior: the first tab is selected. While streaming, the active tab follows whichever tab's content is growing, until the user clicks a tab.
- The wrapper always uses variant **clear**. Root is a column with gap 18.
- Tab strip: a horizontal row, gap 18, no bg or padding. It scrolls horizontally with the scrollbar hidden. The container draws a full-width 1px border-default line at the bottom.
- Trigger: padding 8 0, no border or radius, and width fits the text. The label is a single line with ellipsis, max 232px.
  - Inactive: label default (400 16/1.25), text-neutral-secondary. Hover: text-primary. A base-rule shadow-s leaks through on hover, which is negligible.
  - Active: label heavy (560 16/1.25), text-primary, transparent background.
- Indicator: a 1.5px bar at the bottom, colored border-interactive-selected (black in light, white in dark), as wide as the active trigger. It animates x and width over 250ms `cubic-bezier(0.4,0,0.2,1)`.
- Overflow: left/right IconButtons (secondary, small, chevron-left/right) appear at the strip edges on a `foreground` backing with 4px inner padding. Each click scrolls by 120px, smoothly. Clicking a trigger scrolls it to the center.
- Content panel: padding 2 0, inner column with gap 18, body default.
- The non-clear base style (unused by genui) is a pill segmented control: list bg sunk, padding 4, radius 10; active trigger bg elevated, border border-default, shadow-s, radius 6, min-width 7.3rem.

### Accordion / AccordionItem (`genui-lib/Accordion`, `components/Accordion`)
- `Accordion(items: AccordionItem[])`. `AccordionItem(value, trigger, content[])`. Single-open and collapsible.
- Auto-open: the first item opens on mount, and each newly streamed item opens as it arrives. This stops after the first user interaction.
- Visual: the default variant **clear** (genui passes no variant) has no outer border or padding.
- Items are separated by a 1px border-default bottom line. The last item has none.
- Trigger row: full width, padding 18 0 (0 top on the first item), body default text-primary on the left, and a chevron-down (lucide, 16px, text-primary) on the right. The chevron rotates 180° when open, over 300ms `cubic-bezier(0.87,0,0.13,1)`.
- Content: column with gap 12 and padding-bottom 18. Its height animates open/closed over 300ms with the same curve.
- Unused variants: card (border 1px border-default, radius 14, padding 14 14 0, content gap 18, padding-bottom 12) and sunk (card + bg highlight-subtle).

### Steps / StepsItem (`genui-lib/Steps`, `components/Steps`)
- `Steps(items: StepsItem[])`. `StepsItem(title: string, details: string)`. `details` is rendered through MarkDownRenderer. Numbering is the array index + 1, starting at 1.
- Container: min-width 280, width 100%, a column of items.
- Each item is a row with gap 12:
  - **Rail** (a centered column):
    - Number bubble: 24×24 circle with 4px vertical padding, bg elevated, 1px border-default, text-secondary, label small (400 14/1.25), centered.
    - Below the bubble, a 1px-wide line in bg **sunk** stretches to the item's full height. It is hidden on the last item.
  - **Content** (column, gap 2, padding-top 4, margin-bottom 18, which is 0 on the last item):
    - Title: text-secondary. Its font mixin `typography(title, default)` is an invalid key and emits nothing, so the title **inherits** the surrounding font (body default 16/1.5 in a Card).
    - Details: column, gap 14, body default, with **`align-items:center`**. Short details text therefore appears horizontally centered, while long text fills the width.

### Carousel (`genui-lib/Carousel`, `components/Carousel`)
- `Carousel(children: Content[][], variant card|sunk = card)`. Each inner array is one slide.
- Track: a horizontal row, gap 12, scrolling horizontally with the scrollbar hidden. It uses mandatory scroll-snap with each slide snapping to its start.
- Slide: fixed width 280 (248 when the viewport is ≤400px), no shrink, padding 12, radius 14, 1px border-default, a column with gap 12, body default.
  - Background: foreground for `card`, highlight-subtle for `sunk`.
- Edge fade: when the track can scroll left and/or right, a 40px alpha mask fades that edge.
- Buttons: IconButton secondary, small, **square**, with chevron-left/right. Each sits in a `foreground` radius-6 wrapper, vertically centered, offset −12px outside the left/right edge. A button shows only when scrolling in its direction is possible.
- Click: finds the first slide whose left edge is ≥ the viewport's left edge, then smooth-scrolls to the slide one before/after it.

### Separator (`genui-lib/Separator`)
- Props: `orientation` horizontal|vertical (default horizontal, from Radix), `decorative` (affects a11y only).
- Draws a 1px border-default line, either full width (horizontal) or full height (vertical).

### Modal (visual; `components/Modal`)
- Props: `title`, `open` (reactive bool), `children[]`, `size` sm|md|lg (default md).
- Rendered in a portal.
- Scrim: fixed, full screen, color `overlay`, fade-in 150ms ease-out. Clicking it closes the modal, and so does Escape. Closing writes `false` back to `$open`.
- Panel:
  - Centered. Width 400 / 560 / 720 for sm / md / lg, capped at max-width 90vw and max-height 85vh.
  - bg foreground, text-primary, 1px border-default, radius 12, shadow `0 16 48 rgba(0,0,0,.2)`.
  - Enters over 150ms ease-out, fading in and sliding from translateY(−48%) to (−50%).
- Header: row, space-between, padding 12, bottom border border-default. Title uses body heavy (560 16).
  - Close button: 28×28, radius 6, no bg, lucide X at 18px, text-secondary, text-primary on hover.
- Body: padding 12, column with gap 12, scrolls vertically.

---

## 3. Content

### CardHeader (`components/CardHeader`)
- Props: `title?`, `subtitle?`. The genui wrapper passes neither icon nor actions.
- Column, gap 6, margin-bottom 4, overflow-wrap: break-word.
- Title: heading small (600 18/1.25), text-primary.
- Subtitle: body default, text-secondary.

### TextContent (`genui-lib/TextContent`, `components/TextContentWrapper`)
- Props: `text` (markdown), `size` small|default|large|small-heavy|large-heavy.
- `size` swaps the `--openui-text-body-default` token inside the block:

| size | paragraph/list font |
|---|---|
| small | 400 14/1.5 |
| default | 400 16/1.5 |
| large | 400 18/1.5 |
| small-heavy | 560 14/1.5 |
| large-heavy | 560 18/1.5 |

- Headings stay 600 16. `**strong**` stays 560 16 at every size, so it is larger than small text.
- Markdown features:
  - GFM: tables, autolinks. Only `~~double~~` tilde is strikethrough.
  - Math: block-only `$$…$$` (KaTeX, loaded lazily). A single `$` is literal.
  - **A single newline is a line break.**
  - Inline `[n]` citations link to the Card's `sources`.
- Element styles (shared with MarkDownRenderer, see below). Outer wrapper: column with gap 24.

### MarkDownRenderer (`genui-lib/MarkDownRenderer`, `components/MarkDownRenderer`)
- Props: `textMarkdown`, `variant` clear|card|sunk.
- The genui wrapper passes **no remark plugins**, so it is plain CommonMark: no GFM tables or strikethrough, no math, and single newlines do not break lines.
- Variants:
  - card: bg foreground, radius 8, padding 16.
  - sunk: bg sunk, radius 8, padding 16.
  - clear: nothing.
- Element styles (body default, text-primary):
  - **Headings**: h1–h6 all use heading extra-small (600 16/1.25) with margin-bottom 18, or 8 when followed by a paragraph.
  - **Paragraphs**: margin 0, with 18 between consecutive paragraphs. In TextContent, add 8 before a list.
  - **strong**: body heavy.
  - **Lists**:
    - ul: disc, padding-left 20, margin-bottom 24.
    - ol: decimal, padding-left 20, margin-bottom 20.
    - li: margin-bottom 8. Markers are text-secondary.
    - Nested lists: margin-top 8.
  - **hr**: margin 48 above and below. The line itself is the browser default 1px inset border.
  - **blockquote**: 4px left border in text-primary @70%, padding-left 16, italic, line-height 1.625, margin 25 vertical. Curly quotes “ ” are auto-inserted around it.
  - **Inline `code`**: radius 4, padding 2 4, bg sunk, 1px border-default, text-primary. The font is **body default (Inter), not monospace**.
  - **Fenced code** (or any multi-line code) becomes a CodeBlock themed by mode (oneLight / vscDarkPlus), with 25px padding and 8px vertical margin.
  - **Links**: text-info-primary, no underline, underlined on hover, open externally.
  - **Tables**: rendered with the Table primitives (bordered, radius 14, non-scrolling) and a 20px bottom margin.
  - The first and last child have no outer margins.

### Callout (`genui-lib/Callout`, `components/Callout`)
- Props: `variant` info|warning|error|success|neutral (required), `title`, `description` (markdown), `visible` (reactive bool).
- Variant mapping: **error maps to warning (amber), not danger.** An unknown value maps to info.
- Visual:
  - No background, no icon.
  - Column, padding 0 14, with a 2px left border.
  - Title: body heavy. Description: body default, text-primary.
- Colors (border / title):
  - info: border-info-emphasis #2563EB / text-info-primary.
  - warning: border-alert-emphasis #CA8A06 / text-alert-primary.
  - success: border-success-emphasis #16A34A / text-success-primary.
  - neutral: border-interactive-selected / text-primary.
  - danger: border-danger-emphasis / text-danger-primary. The component has this variant, but the genui wrapper never produces it.
- With a `$visible` binding: after 3000ms it fades out over 400ms ease-in. Opacity reaches 0 by 70% of that, and max-height then collapses to 0. After that, `$visible` is set to false.

### TextCallout (`components/TextCallout`)
- Props: `variant` neutral|info|warning|success|danger (default neutral), `title?`, `description?`.
- Full width, padding 0 16, 2px left border, content stacked in a column with no gap.
- Title: body heavy, in the variant text color.
- Description: body default, **always text-primary**.
- Border / text per variant: neutral border-interactive-selected / text-primary; info border-info-emphasis / text-info-primary; warning alert; success; danger border-danger-emphasis / text-danger-primary.

### Image (`components/Image`)
- Props: `alt`, `src?`.
- Box with a 3:2 aspect ratio (Radix AspectRatio), full width.
- The image fills it with object-fit **cover**. Radius 8, 1px border-default, bg foreground.
- On load error the image is hidden, but its space is kept.

### ImageBlock (`components/ImageBlock`)
- Props: `src`, `alt?`.
- Box: fixed 240px tall (min = max = 240), flex 1, content centered, radius 14, padding 16 20, clipped.
- Backdrop: the same image scaled 150%, centered, blurred 12px, at opacity 0.2. It bleeds 20px beyond the box.
- Foreground image: height 100%, max-width 100%, cover, a **4px border-default border**, radius 10.
- Loading spinner: centered 24px ring, 3px border, #D1D5DB with a #2563EB top segment, rotating once per second (linear).
- Mobile container (<480px): padding 0, width 100%. The image is full width with auto height and radius 14.

### ImageGallery (`components/ImageGallery`)
- Props: `images[{src, alt?, details?}]`. `details` is never shown. An empty list renders nothing.
- Grid: max-height 376, gap 8, outer radius 8, clipped. Images use cover and zoom to 1.05 on hover (300ms).
- Layout by image count:

| count | layout |
|---|---|
| 1 | one cell |
| 2 | two equal columns |
| 3 | 2×2 grid; the first image spans both rows on the left |
| 4 | 4 columns × 2 rows: image 1 spans 2×2 on the left, image 2 spans the top-right 2 columns, images 3 and 4 sit bottom-right |
| ≥5 | only the first 5 are shown: columns 2fr 1fr 1fr × 2 rows, the first spanning both rows, plus a "Show All" Button (primary, small) at 5px from the bottom-right corner |

- Viewport ≤768:
  - 5+ images: a top row of two halves, then a bottom row of three thirds.
  - 3 images: one full-width on top, two below.
- Clicking any image (or Show All) opens a gallery modal:
  - Scrim: overlay color plus a 3px backdrop blur, 300ms fade.
  - Panel: calc(100%−80px), max 720×640, foreground bg, border, radius 12, column with gap 24 and vertical padding 24.
  - Header (24px side padding): "All Photos" in heading xs (600 16) and a close IconButton (small, secondary, X).
  - Main image: contain, radius 6.
  - Thumbnail strip: gap 8, side padding 24. Thumbnails are 116 tall, min-width 174, radius 6, opacity 0.6 (0.8 on hover). The active thumbnail is at opacity 1 with a 1px border-interactive-selected border.
  - The strip's scroll buttons (extra-small, secondary) sit 24px in from the edges and each scrolls 28% of the strip width.
  - Escape or an outside click closes it. At ≤768 the panel goes full screen with no radius.

### CodeBlock (`genui-lib/CodeBlock`, `components/CodeBlock`)
- Props: `language`, `codeString`.
- The genui wrapper passes no theme, so the standalone CodeBlock is **always the dark `vscDarkPlus` theme**, even in light mode. Only fenced code inside markdown switches to oneLight in light mode.
- Highlighting comes from react-syntax-highlighter (Prism), a dependency. Recalled theme values, unverified:
  - vscDarkPlus: bg #1E1E1E, fg #D4D4D4, 13px mono, line-height 1.5, padding 1em.
  - oneLight: bg #FAFAFA, fg #383A42.
- Block: radius 8, margin 0.
- Copy button: IconButton (secondary, small, lucide `copy`) absolutely placed 8px from the top-right. Hidden at opacity 0, it fades in on hover over 200ms. After a click it shows `check-check` for 1s, with text-success-primary on success-background.

### InlineHeader (`components/InlineHeader`)
- Props: `heading`, `description?`. Both are rendered as inline markdown.
- Column, gap 2, start-aligned.
- Heading: body heavy (560 16), text-primary. Description: body default, text-secondary.
- If both are empty, nothing renders.

---

## 4. Data display

### Table / Col (`genui-lib/Table`, `components/Table`)
- Props: `Table(columns: Col[])`. `Col(label, data: any[], type?: string|number|action)`. `type` is ignored for rendering.
- The data is column-major. Row count = the **longest** `data` array, and shorter columns are padded with empty cells.
  - A cell that is an object or element ref is rendered as a component (e.g. a Tag).
  - Anything else is shown as `String(v)`, with null/undefined becoming "".
- Pagination: page size **10**. When there is more than one page, a pager row appears under the table: right-aligned, gap 8, padding-top 8.
  - IconButton (small, secondary, chevron-left 16), then the text `"{page} / {total}"` in **13px #6B7280** (hard-coded, not themed), then the chevron-right button. Each button is disabled at its end.
- While a bound query is loading and there are 0 rows, it shows a skeleton of 5 rows × max(cols, 3).
- Visual:
  - Container: 1px border-default, radius 14, clipped, scrolls horizontally with the scrollbar hidden.
  - Table: body small (400 14/1.5), full width. When the content is wider than the container, it switches to max-content width.
  - Cells: padding 12 on all sides, text-primary, **no wrapping** (`white-space:nowrap`).
  - Header cells: label in body small, text-secondary, left-aligned, with a 1px border-default bottom.
  - Body rows: a 1px border-default bottom on each except the last. **Even rows** (2nd, 4th, …) get bg highlight-subtle.
- Horizontal overflow controls: IconButtons (small, secondary, chevrons) at the top-left and top-right, 8px inset, on a foreground radius-6 backing. Each hides when scrolling that way is impossible. A click smooth-scrolls to the next/previous column's left edge.

### TagBlock (`genui-lib/TagBlock`)
- Props: `tags: string[]`, `size` sm|md|lg (default md).
- Renders neutral Tags in a wrapping row with gap 8.

### Tag (`genui-lib/Tag`, `components/Tag`)
- Props: `text`, `icon?` (Icon ref), `size` sm|md|lg (default **md**), `variant` neutral|info|success|warning|danger (default neutral).
- Row, vertically centered, label small (400 14/1.25). The text is a single line with ellipsis.
- Icon: 14px, stroke-width **2.5**, in the text color.

| size | height | padding (v × h) | radius | gap |
|---|---|---|---|---|
| sm | 24 | 4 × 6 | 6 | 4 |
| md | 32 | 6 × 8 | 6 | 6 |
| lg | 36 | 8 × 12 | 8 | 6 |

| variant | bg | text |
|---|---|---|
| neutral | sunk | text-primary |
| info | info-background | text-info-primary |
| success | success-background | text-success-primary |
| warning | alert-background | text-alert-primary |
| danger | danger-background | text-danger-primary |

Inside card blocks, Tags are always forced to **sm** (and neutral when no variant is given).

### Icon (`genui-lib/Icon`, `components/_shared/icons`)
- Props: `name` (positional first), `category?` (second). The icon set is **lucide-react**, loaded dynamically from `lucide-react/dynamicIconImports`. That is a dependency, so the catalog itself is not in the repo.
- Name resolution order (`dynamicIconImports.ts`, `iconNames.ts`):
  1. The exact key.
  2. A kebab-case normalization of PascalCase/camelCase input (e.g. `ArrowUp10` → `arrow-up-10` / `arrow-up-1-0`; `Grid2x2` → `grid-2x2` / `grid-2-x-2`).
  3. Any **word-order permutation** of a real key (e.g. `check-circle` → `circle-check`). Exact keys always win over permutations.
  4. Progressively shorter dash-prefixes (`arrow-right-thin` → `arrow-right` → `arrow`).
  5. The category fallback, if `category` is set. The table is in `categoryFallbacks.ts`: finance → `dollar-sign`, charts → `chart-line`, security → `shield`, travel → `plane`, people → `users`, time → `clock`, account → `user`, files → `file`, mail → `mail`, home → `house`, shopping → `shopping-cart`, development → `code`, weather → `cloud`, medical → `heart-pulse`, … 43 entries in all.
  6. Otherwise `circle-dot`.
- Render: 14px by default, color currentColor. Stroke 2 is the lucide default (from the dependency). Nothing renders until the icon module has loaded.

### EntityList (`components/EntityList`)
- Props: `rows[{left, right, rightVariant text|number = text}]`, `size` small|default (default **default**), `header?`, `footer?`. Header and footer only render at size default; the schema rejects them at small.
- Row: space-between, top-aligned, gap 12, padding 12 0, with a 1px border-default bottom except on the last row. Text-primary.
  - Each cell takes at most 50% width and wraps. The right cell is right-aligned.
  - Both cells render inline markdown.
- Typography:

| size | left | right (text) | right (number) | header | footer right (text / number) |
|---|---|---|---|---|---|
| default | body default 16 | body heavy 560 16 | number heavy 560 16 | both cells text-secondary | body large-heavy 560 18 / number large-heavy 560 18 (footer left: body default) |
| small | body small 14 | body small-heavy 560 14 | number small-heavy 560 14 | not rendered | not rendered |

### ListBlock / ListItem (`genui-lib/ListBlock`, `components/ListBlock`, `components/ListItem`)
- `ListBlock(items: ListItem[], variant number|image = number, size default|small = default)`. `ListItem(title, subtitle?, image?{src, alt}, actionLabel?, action?)`.
- Block: a column with gap 18 (12 at small).
- Item: a row, top-aligned, gap 12 (10 at small). An item with no subtitle is vertically centered.
- Indicator square:
  - 40×40 (36 at small), radius 8, bg sunk, text-secondary, margin-top 4.
  - If **no item in the list has a subtitle**, it shrinks to 24×24 (20 at small), radius 6, with margin-top 0.
- Indicator content:
  - number: index+1 in label default (400 16/1.25); number small (14) at small size.
  - image: the image fills the square with cover and an inner radius of 6. If the item has no image, the square is empty.
- Text: the title is body default text-primary, and the subtitle is body default text-secondary. Both are 14 (body small) at small size.
- With an `action`:
  - The item becomes clickable and gains a bottom border (border-default) with 12px padding-bottom, none on the last item.
  - Right side: `actionLabel` in body default text-secondary, then chevron-right 16, gap 4.
  - Hover: the indicator scales 1.1 and its bg turns highlight-strong; the label and chevron turn text-primary.

---

## 5. Card blocks (`components/_shared/cards`, `components/*CardBlock`)

### Shared layout
- Block props, in schema order: `items` (min 2), `layout` grid|carousel (default grid; Snippet is grid only), `responsive` (default true), `action?`, `gap?`. A numeric gap is in px; a string is any CSS length. The default gap is **12**.
- Grid rows. With maxPerRow **2** (Snippet, Composite), rows have 2 items and a trailing single. With maxPerRow **3** (Overview, Context, Visual), row sizes depend on n:

| n | rows |
|---|---|
| multiple of 3 | all 3s |
| 3k+2 | 3s with one row of 2 inserted in the middle (e.g. 5 → [3,2], 8 → [3,2,3]) |
| 3k+1 | 3s then [2,2] (e.g. 4 → [2,2], 7 → [3,2,2]) |

  Columns within a row are equal width, and items in a row stretch to equal height.
- Responsive container queries:
  - Width ≤768px: a flat 2-column grid. With an odd count, the last item spans both columns.
  - Width ≤480px: 1 column.
- Carousel: horizontal scroll with the scrollbar hidden, track padding 4 0, items not shrinking. A 48px edge fade appears on scrollable sides. There are **no arrow buttons**.

| block | carousel item width | at ≤480px |
|---|---|---|
| small (default) | 280 | 240 |
| Overview | 240 | 200 |
| medium | 320 | 280 |

- Clickable state: only when the block has an `action` and is not streaming. Clickable cards get a focus ring (2px border-accent, offset 2) and, on hover, a scale of 0.995 with the shadow removed (200ms transitions).

### SnippetCardBlock / SnippetCardItem
- `SnippetCardItem(id?, lhs: IconText|ImageText, rhs?: Text|BoldText)`. rhs is forced to size **xs**. Grid only, max 2 per row.
- Card: a row with space-between, vertically centered, gap 12, padding 10, 1px border-default, radius 14, bg sunk-light.
- Clickable card: bg foreground, border-interactive, shadow-s.
- lhs: flex 1. Title and subtitle are each one line with ellipsis, and a tooltip shows the full text when it is truncated.
- rhs: margin-left 12, right-aligned, ellipsis.
- When there is no rhs and the card is clickable, it shows chevron-right 14 in text-secondary.

### OverviewCardBlock / OverviewCardItem
- `OverviewCardItem(id?, top: IconText|ImageText|Text, bottom?: MetricIndicatorInline)`. Max 3 per row.
- Card: column, min-width 158, padding 10, 1px border-default, radius 14, bg sunk-light.
- Clickable card: bg foreground, border-interactive, shadow-m.
- Inner column: space-between, gap 18. The top row (min-height 24) holds the top slot and, when clickable, chevron-right 14 in text-secondary at the top right. The bottom holds the metric.

### ContextCardBlock / ContextCardItem
- `ContextCardItem(id?, title: string|Tag, body?: inline-md, bgColor?: "gray", bgImageSrc?, bgImageAlt?)`. Max 3 per row.
- Card: padding 12, **no border**, radius 12, min-width 196.
- Background: highlight-subtle (static), highlight (clickable), or highlight (gray).
- Inner column: space-between, gap 18. The top slot has min-height 24.
- Title:
  - A string renders as body small (14) in text-secondary.
  - A Tag renders as a Tag sm.
- Body: body heavy (560 16), inheriting text-primary.
- Clickable: a chevron-right 16 at opacity 0.7.
- With `bgImageSrc`: the image is cover and centered, with an `overlay` scrim on top.
  - Text: white. A string title is white @60%.
  - Tag: bg rgba(0,0,0,.4), white text, 2px blur.
- The component also supports info/success/warning/danger tints (bg = *-background, text = *-primary, title @0.8 opacity, tag bg elevated), but the genui schema only exposes "gray".

### CompositeCardBlock / CompositeCardItem
- `CompositeCardItem(id?, header?: IconText|ImageText|ImageTextLarge|Text|Image, body: [Text|BoldText|MetricIndicatorInline|IconText|Image|Area/Bar/LineChart|ListBlock|TagBlock|EntityList], footer?{price?: BoldText|MetricIndicatorWithStrikethrough, button?: Button})`. Max 2 per row.
- Card: column, gap 12, min-width 240, height 100% (cards in a row are equal height), padding 12, 1px border-default, radius **16**, bg sunk-light.
- Clickable card: bg foreground, border-interactive, shadow-m.
- Sections:
  - Header: column, gap 12.
  - Body: column, gap 12, flex 1.
  - Footer: pinned to the bottom (margin-top auto), a column with gap 8, children full width.
- Forced child props:
  - Body Text/BoldText → size xs.
  - Charts → height **180**.
  - ListBlock → small.
  - EntityList → small, with header and footer stripped.
  - TagBlock → sm.
  - Button → small.
- Inline markdown `**bold**` inside the card renders at weight 560.

### VisualCardBlock / VisualCardItem
- `VisualCardItem(body: BoldText, id?, bgImageSrc?, tag?: Tag, bgImageAlt?)`. Max 3 per row.
- Card: column, min-height 280, height 100%, radius 16, clipped, bg highlight-subtle, 1px border-default.
- Background: the image is full-bleed with cover. It sits under a vertical gradient from rgba(0,0,0,.12) at the top to rgba(0,0,0,.56) at the bottom.
- Top row: padding 12, min-height 24.
  - Tag: sm, bg rgba(0,0,0,.4), white text, 2px backdrop blur.
  - When clickable: a chevron-right 16 chip (same dark translucent bg, white, padding 4, radius 6) on the right.
- Bottom panel: pinned to the bottom with margins 12 (left/right/bottom), padding 8 10, bg foreground, 1px border-default, radius 10. It holds the BoldText at its default size sm (560 16).
- Clickable: shadow-s and border-interactive. On hover the card scales 0.995 and the background image zooms 1.04 over 250ms.

---

## 6. Inline building blocks

### Text / BoldText (`genui-lib/Text`, `genui-lib/BoldText`, `components/TextBlock`)
- Props, in this order: `variant` text|number (default text), `value`, `subtext?`, `subtextVariant` text|number|metric (default text), `size` xs|sm|md|lg (default **sm**).
- Primary text is text-primary and secondary text is text-secondary. Both render inline markdown and are left-aligned.
- `subtextVariant: "metric"`: a subtext starting with "+" is text-success-primary, and one starting with "-" is text-danger-primary.
- Effective typography (all line-height 1.5; the "number" variant has identical metrics):

| component, size | primary | subtext (gap 0) |
|---|---|---|
| Text xs | 400 14 | 400 14 |
| Text sm | 400 16 | 400 14 |
| Text md | 400 16 | 400 16 |
| Text lg | 400 18 | 400 16 |
| BoldText xs | 560 14 | 400 14 |
| BoldText sm | 560 16 | 400 14 |
| BoldText md | 560 16 | 400 16 |
| BoldText lg | 560 18 | 400 16 |

### IconText (`components/IconText`, uses `components/IconTag`)
- Props: `icon` (Icon ref), `iconVariant` neutral|info|success|warning|danger|inverted|filled|soft (default neutral; filled and soft map to neutral), `iconSize` (**ignored**: the badge is always size "l"), `title`, `subtitle?`, `bold` (default false), `layout` horizontal|vertical (default horizontal).
- Badge: 36×36, radius 8, glyph 16px.
- Badge colors:
  - neutral: bg highlight, glyph text-primary.
  - info/success/warning/danger: same as Tag.
  - inverted: bg inverted-background, glyph in the `background` color.
- Layout:
  - Horizontal: a top-aligned row, gap 12. The badge has margin-top 2.
  - Vertical: a column, gap 12, start-aligned.
- Text: a TextBlock at size xs (horizontal) or sm (vertical).

| layout | title (regular / bold) | subtitle |
|---|---|---|
| horizontal | 400 14 / 560 14 | 400 14, text-secondary, gap 0 |
| vertical | 400 16 / 560 16 | 400 14 |

  The CSS also has a "horizontal title = 560 14" rule, but it loses on specificity, which is why a regular horizontal title stays 400.
- Other IconTag sizes, for reference: xs 20 (r4, glyph 12), s 24 (r6, glyph 14), m 32 (r6, glyph 14), l 36 (r8, glyph 16), xl 40 (r8, glyph 16).

### ImageText (`components/ImageText`)
- Props: `src`, `alt?` (defaults to the title), `title`, `subtitle?`, `bold`, `layout` horizontal|vertical, `imageSize?` (px).
- Thumbnail: a square of `imageSize`, or 40 when it is not set. Radius 8, bg sunk, image cover.
- Layout:
  - Horizontal: a row, **vertically centered**, gap 12. The text has padding-top 2.
  - Vertical: a column, start-aligned.
- Text: same as IconText.

### ImageTextLarge (`components/ImageTextLarge`)
- Props: `src`, `alt?`, `title`, `subtitle?`. `bold` is in the schema but ignored.
- Full-width column, gap 12.
- Image: 180px tall, cover, radius 8, bg sunk.
- Title: 560 16, text-primary. Subtitle: 400 14, text-secondary. No gap between them.

### MetricIndicatorInline / MetricIndicatorWithStrikethrough (`components/MetricIndicator`)
- Props:
  - Inline: `value`, `subtext?`, `trend?{direction up|down, value: number}`.
  - Strikethrough: additionally `previousValue?`, placed after subtext in the schema.
- Value: number heavy (560 16), text-primary.
- Trend: the text `"+{value}%"` (up) or `"-{value}%"` (down), with the sign taken from the direction. It uses number small (400 14) with margin-bottom 1, colored text-success-primary for up and text-danger-primary for down.
- Inline layout: a wrapping row, baseline-aligned, gap 4: value, trend, then the subtext (body small 14, text-secondary) on the same line.
- Strikethrough layout:
  - Row (bottom-aligned, gap 6): value, then previousValue (number small 14, text-secondary, line-through), then trend.
  - Subtext on its own line below, with a 2px gap.

---

## 7. Charts

Source: `genui-lib/Charts/*.ts` (LLM wrappers) → `components/Charts/**` (renderers). **Correction to the brief:** these charts do **not** use recharts. They are hand-written SVG on `d3-scale`/`d3-shape` (`scaleBand`, `scaleLinear().nice()`, `curveMonotoneX`, `pie()`, `arc()`). Recharts appears only in comments and in `shared/mini/*` (out of scope). Everything below is read from source; only d3's internal `nice()`/`ticks()` rounding and the Radix/floating-ui internals are not verifiable here.

### Shared chart conventions

**Registration** (`genui-lib/openuiLibrary.tsx`, same lists in `openuiChatLibrary.tsx`):
- "Charts (2D)": `BarChart`→`BarChartCondensed`, `LineChart`→`LineChartCondensed`, `AreaChart`→`AreaChartCondensed`, `RadarChart`, `HorizontalBarChart`, `Series`.
- "Charts (1D)": `PieChart`, `RadialChart`, `SingleStackedBarChart`, `Slice`. "Charts (Scatter)": `ScatterChart`, `ScatterSeries`, `Point`.
- Prompt notes: `LineChart(labels, [Series("Name", values)])`, array pluck `LineChart(data.rows.day, [Series("Views", data.rows.views)])`, `PieChart(labels, values, "donut")`. Wrap charts in a Card with a CardHeader; use Tabs to switch chart types.

**genui wrapper rules** (`genui-lib/helpers.ts`):
- Every wrapper passes `isAnimationActive:false`, so genui charts have **no entrance animations**. Hover springs still run. SingleStackedBarChart passes nothing, but its default is also false.
- 2D wrappers return `null` (nothing rendered, not even "No data") when `labels` or `series` is null, or the built data is empty.
- `buildChartData`, **Series form:** one row per label, `{category: label, [s.category]: s.values[i]}`.
  - A Series with a non-string `category` or non-array `values` is skipped. Duplicate names overwrite (last wins).
  - Index `i >= values.length` is **left out of the row** (reads as missing). Values beyond `labels.length` are dropped.
  - A Series with **0 values never appears** in any row: no legend entry, no color slot.
- `buildChartData`, **tabular form** (`series[0]` is an array, e.g. SQL columns/results): `labels` are column names, `row[0]` is the category, columns 1+ become series named `labels[1..]`. SQL NULL stays null (a gap).
- `toChartNumber` (`utils/chartValue.ts`): finite numbers, numeric strings, booleans (1/0), Date and bigint are values. `null`/`undefined`, `""`, NaN, ±Inf and non-numeric strings are missing. Tooltips print missing as **"No data"**.
- Series keys are collected **first-seen across rows**, excluding `category`. That order fixes color, legend and tooltip order.

**Palette** (`utils/paletteUtils.ts`):
- `resolvePalette` order: `customPalette` (never set by genui), `theme[<chartKey>]`, `theme.defaultChartPalette`, then `OCEAN_DEFAULT`. Default themes set no palettes, so all charts get OCEAN_DEFAULT: `[0]#0D47A1 [1]#1565C0 [2]#1976D2 [3]#1E88E5 [4]#2196F3 [5]#42A5F5 [6]#64B5F6 [7]#90CAF9 [8]#BBDEFB [9]#E3F2FD [10]#EFF8FF`.
- `getDistributedColors(ramp, N)`, middle-out:
  - N=1 → `[5]` #42A5F5. N=2 → `[4],[6]` (clamped).
  - N≥3 → index `((5 + i − floor((N−1)/2)) mod 11)`: 3→4,5,6; 4→4..7; 5→3..7; 6→3..8; 11→0..10; the 12th wraps to `[0]`.
  - The 7th and later series are near-white (#BBDEFB→#EFF8FF) and hard to see on a light surface. That is faithful.
- Colors key to the **original** series index, so hiding a series in the legend never recolors the rest.
- Palette key per chart: Bar, HorizontalBar, SingleStackedBar → `barChartPalette` (HorizontalBar does **not** use `horizontalBarChartPalette`). Line → `lineChartPalette`, Area → `areaChartPalette`, Pie → `pieChartPalette`, Radial → `radialChartPalette`, Radar → `radarChartPalette`, Scatter → `defaultChartPalette`.
- **Exception:** SingleStackedBar uses the raw ramp in order (`ramp[i % 11]`, starting at #0D47A1), not distributed colors.

**Sizes** (`utils/constants.ts`): `CHART_MARGIN_TOP = 10`, `DEFAULT_CHART_HEIGHT = 296`, `MIN_TICK_SPACING = 40`.
- Y-tick hint = `max(2, floor(innerHeight/40))`, passed to d3 `ticks()`, which picks nice values, so the rendered count can differ.
- Width is always 100% of the parent.
- Height: a numeric `height` is the svg+legend box and the legend is deducted from it (`fitLegendInHeight` defaults to true when height is set). With no height, the plot is 296px and the legend is added **below**. Polar charts with no height use a fallback `availableHeight = 300`.
- Empty state (`chart-empty`): centered flex, min-height 200px, "No data available" in typography(body, default), text-neutral-secondary. genui wrappers rarely reach it because they return null first.

**Number formats:**
- Axis ticks (`numberTickFormatter`, `utils/styleUtils.ts`): |v| ≥ 1e3/1e6/1e9/1e12 → K/M/B/T, 1 decimal below 10× the unit, 0 above (1500 → "1.5K", 25000 → "25K"). Non-integers below 1000 → `toFixed(2)`. Integers as-is.
- Tooltips (`shared/core/PortalTooltip/utils/index.ts`): |v| < 100000 → `toLocaleString()` ("12,345.5"). Above → floor to 1 decimal + K/M/B/T (123456 → "123.4K").

**Y axis, grid, tick style:**
- Y tick text right-aligned at `x = width − 8`, vertically centered. Axis width = widest formatted tick + 10, clamped 20–200 (40 before hydration/measurement).
- Every SVG tick and axis label (`svg-tick-label`): typography(label, extra-small) = 12px/1.25, fill text-neutral-secondary.
- Grid: horizontal lines only, at the y ticks, border-default, dash `3 3`. When the domain goes below 0, the 0 line is solid.
- The y domain always includes 0 (`[min(0,dataMin), max(0,dataMax)]`, then `.nice()`).

**Condensed ("fit") x axis** (`utils/xAxisLabelLayout.ts`, `CondensedXAxis.tsx`):
- Default variant `singleLine`. Band height = `max(lineHeight+13, 30)` = **30px**, never more than 50% of the drawable height.
- Labels hang 4px below the plot (`dominantBaseline=hanging`), centered on their category.
- Thinning: `interval = ceil((min(widestLabel,40)+8)/slotWidth)` (every n-th label drawn). Box width = `slotWidth*interval − 8`.
- Text that doesn't fit is ellipsized ("…", canvas-measured). First and last boxes are clipped to the plot edges.
- A truncated label shows its full text in a Radix tooltip (300ms delay, sideOffset 1, class `openui-chart-label-tooltip`; no chart SCSS styles it).
- No rotation: genui never requests "angled".

**Legend** (`DefaultLegend`; cartesian, radar, scatter):
- Placed **below** the chart. Container: column, gap 8px (space-s), padding-top 12px (space-m), centered.
- Items: centered row, gap 12px, wrapping. Each is a 10×10 swatch in the series color (radius-2xs = 2px), gap 6px (space-xs), then a label in label extra-small, text-neutral-primary.
- Click toggles the series: the item drops to opacity 0.3, the series leaves the plot and tooltip, and the y domain recomputes.
- Collapse: items are packed by measured text width + 10 + 12 gap, minus the toggle button's width. The first item always shows.
  - Overflow → tertiary small Button `"{n} more"` with ChevronDown; that row is `nowrap; overflow:hidden`.
  - Expanded → all items wrap; the button reads "Show Less" with ChevronUp. Button: label extra-small, padding-left 4, padding-right 2.
- Non-condensed charts (HorizontalBar, Scatter) draw captions *above* the items: `"X-Axis: <xLabel>"` and `"Y-Axis: <yLabel>"`. Prefix text-neutral-secondary, value text-neutral-primary, gap 12.

**Condensed captions** (genui Bar, Line, Area): `yLabel` is an HTML div **above** the plot at top-left (label extra-small, text-neutral-secondary, padding-bottom 8px). `xLabel` is a centered div below the plot, same style. Neither goes in the legend.

**Tooltip** (`ChartTooltip.tsx`, `portalTooltip.scss`):
- Portal on body, follows the pointer: floating-ui `right-start`, offset 20, flip, shift padding 8. Glides on a spring (480/38) and fades in over 0.12s.
- Panel: grid, gap 6px, padding 6px, min-width 128, max-width 240, radius-l (10px), 1px border-default, background foreground, shadow-s, text label extra-small.
- Top to bottom: header label (category) in text-neutral-primary, a 1px border-default separator, then the items.
- Item: 10×10 swatch (radius 2px), name in text-neutral-secondary, value in text-neutral-primary (tabular-nums, nowrap, ellipsis). 1px separators between items, none after the last.
- **≤2 items:** name above value (gap 4); the swatch gets a 2px top margin.
- **>2 items:** one row per item, name and value pushed apart (space-between, gap 8).
- **>10 items:** first 5, then a separator and `"Click to view all {N−5}"`. Nothing is clickable (pointer-events none).

**Hover:** cartesian charts pick the nearest category by x. Touch move acts as hover; touch end clears it.

### BarChart (LLM `BarChart` → `BarChartCondensed` → `BarChart condensed`)
- **Schema order:** `labels: string[]`, `series: Series[]`, `variant?: "grouped"|"stacked"` (default grouped), `xLabel?`, `yLabel?`, `height?: number` (default 296 plot + legend below).
- **Layout:** fit mode, so categories share the width and there is **no horizontal scroll**. X is a band scale, paddingInner 0.2, paddingOuter 0.1.
- **Grouped:** each band splits into an inner band per series (padding 0.05). Each bar is capped at **16px** wide (`DEFAULT_MAX_BAR_WIDTH`) and centered in its slot.
- **Stacked:** one bar per category, capped at 16px and centered. Stacked by sign: positives up from 0, negatives down. Only the outermost segment in each direction is rounded; zero-height segments are skipped and never take the rounding.
- **Bar shape:** corner radius **4** on the outer end only (top corners; bottom for negatives); the base stays flat. Fill is the series color at full opacity.
- **Internal line** (on by default): 1px vertical line, rgba(255,255,255,0.3), round caps, through the bar's center, inset 6px from each end. Drawn only when the bar is at least 8px tall and 3px wide. Same color in dark mode.
- **Missing/non-numeric:** a 0-height bar (`Number(v)||0`); the tooltip says "No data".
- **Hover:** a column highlight rect (full band width, full plot height, rx 4, text-neutral-primary at opacity 0.04) glides between columns on a spring (320/26) and fades over 120ms. No dimming of other bars.
- **Tooltip:** header = category, one item per visible series.

### LineChart (LLM `LineChart` → `LineChartCondensed`)
- **Schema:** `labels`, `series`, `variant?: "linear"|"natural"|"step"` (default **natural**), `xLabel?`, `yLabel?`, `height?`.
- **X scale:** point scale, range `[slot/2, width − slot/2]`, slot = width ÷ N.
- **Curves:** natural = d3 **curveMonotoneX** (no overshoot), not curveNatural. linear = curveLinear. step = curveStep, stepping at the midpoint, so the first and last points also get flat runs. Unknown or empty variants fall back to natural.
- **Stroke:** 2px in the series color, no fill. Static dots off.
- **Missing values:** NaN breaks the line (a gap). A point with no neighbor on either side gets a lone dot: r 3, series fill, 1px foreground stroke.
- **Hover** (activeDots true; crosshair **false**; highlight **false**): one active dot per series rides the curve (spring 320/26). Outer r 4 (fill foreground, stroke border-default 1px), inner r 2 in the series color. No dot where the value is missing. The crosshair, if enabled, would be border-default 1px dash `4 4`.
- **Tooltip:** category, then every visible series.

### AreaChart (LLM `AreaChart` → `AreaChartCondensed`)
- **Schema:** same as LineChart: `labels`, `series`, `variant?` (default natural), `xLabel?`, `yLabel?`, `height?`.
- **Stacked by default:** AreaChart's prop default is `stacked = true` and genui never overrides it. Stack offset "none" keeps one running total per row, so a negative value lowers it. A missing value adds 0 and its band is clipped out at that x (1px padding).
- **Fill:** vertical linear gradient per series, the series color at **opacity 0.6 at 5% → 0 at 95%** (top to bottom of the band's bounding box).
- **Edge stroke:** 2px along the running total, series color. Lone points: dot r 3, 1px foreground stroke.
- **Hover:** same active dots as LineChart, placed at the stacked total. Crosshair and highlight off.
- **Tooltip:** raw per-series values, not cumulative totals.

### HorizontalBarChart (LLM `HorizontalBarChart` → `BarChart orientation="horizontal"`)
- **Schema:** `labels`, `series`, `variant?: "grouped"|"stacked"` (default grouped), `xLabel?`, `yLabel?`. **No height prop**: total 296, legend below.
- **Layout** (`hooks/cartesian/useHorizontalBarChartOrchestrator.ts`, `BarChart/parts/horizontalBarGeometry.ts`): a vertically scrolling body of rows over a fixed **40px** value-axis band (1px border-default top border, 4px padding-top). Body height = 256.
- **Rows:** a label line, then the bars.
  - Label height = `max(lineHeight+8, 24)` = 24. HTML div: label extra-small, text-neutral-secondary, padding-left 12px, one line with ellipsis.
  - Bars **16px** thick, **10px** between grouped bars, **16px** group padding below.
  - Group height = grouped `n·26 − 10 + 24 + 16`, stacked `16 + 24 + 16` = 56. A single row is at least 80 tall.
- **Scrolling:** content that fits is centered vertically. Otherwise it gets 10px top/bottom padding and scrolls (scrollbar hidden). A 36px column on the right holds up/down chevron IconButtons (extra-small, secondary, background foreground). Each snaps one group; a disabled button is `visibility:hidden`.
- **Value scale:** linear, domain includes 0, `nice()`, range `[2, width−2]`. Ticks hint `floor(width/60)`, numberTickFormatter. The first tick label is anchored at its start and the last at its end, so neither clips. Dashed vertical grid lines (`3 3`, border-default) through the rows.
- **Grouped bars:** grow from 0; the far end is rounded radius 4 (right for positive, left for negative).
- **Stacked bars:** positives stack right, negatives left. Only the last segment each way is rounded; a lone segment rounds like a grouped bar.
- **Internal line:** when the bar is at least 8px long; inset 6px, 1px. **rgba(255,255,255,.3) in light mode, rgba(0,0,0,.3) in dark mode.**
- **Missing:** a 0-length bar; tooltip "No data".
- **Hover:** a full-width row band (one group tall, rx 4, text-neutral-primary at 0.04) springs vertically to the hovered row. Every other row's bars drop to **opacity 0.4**.
- **Legend:** DefaultLegend below, with "X-Axis:"/"Y-Axis:" captions. `xLabel` passes straight through even though x is the value axis here.

### Series (virtual)
`Series(category: string, values: (number|null)[])`. It renders null; only its props are read by `buildChartData` (rules above). `null` means missing: a gap in Line/Area, a 0-height bar in Bar, a skipped vertex in Radar. A values array shorter than labels is missing at the tail; extra values are ignored.

### RadarChart (LLM `RadarChart`)
- **Schema:** `labels` (the axes), `series`. Nothing else exposed.
- **Defaults** (`RadarChart/RadarChart.tsx`): `variant "line"`, so **fill opacity is 0** (outlines only; the 0.2 area variant is unreachable from genui). `gridShape "polygon"`, 5 levels, dots off, legend on.
- **Size:** `chartSize = clamp(150, min(500, containerWidth, 300 − legendIfFit))`, square and centered. `maxRadius = 0.35·chartSize`. Radial scale linear `[0, max over visible values]`, not nice'd, no tick labels.
- **Geometry:** axis i at angle `2πi/N − π/2` (first axis at 12 o'clock, then clockwise).
- **Grid:** 5 concentric polygons at (k/5)·maxRadius, plus spokes. Stroke **border-interactive**, 1px, **solid**.
- **Series:** polygon stroked 2px in the series color. A missing value splits the outline into polylines (center fill wedges are invisible here). An isolated present vertex gets a dot r 4, 1.5px foreground stroke.
- **Axis labels:** svg-tick-label style, at `maxRadius + clamp(6, 0.15·size − lineHeight, 16)`.
  - Anchor follows the angle (start/middle/end). Vertical alignment bottom/middle/top by the ±0.3 sin threshold.
  - Up to 2 lines; 1 line near vertical (|sin| ≥ 0.7). Width is budgeted against the container width (4px edge margin, svg overflow visible).
  - Hidden when the budget is under 12px. Truncated labels show a hover tooltip.
- **Hover:** nearest axis by angle. An active dot (r 4 outer in foreground with border-default stroke, r 2 inner in the series color) fades in at each series' vertex on that axis.
- **Tooltip:** axis label, then every series value. **Legend:** DefaultLegend below, toggleable.

### PieChart (LLM `PieChart`)
- **Schema:** `labels: string[]`, `values: number[]`, `variant?: "pie"|"donut"` (default pie), `appearance?: "circular"|"semiCircular"` (default circular).
- **Data:** each label pairs with `values[i]`. A non-number becomes **0**, not missing; extra values are dropped. Legacy `PieChart([Slice…])` (labels holds Slice nodes, values empty) is read via `buildSliceData`. No data → `PieChartSkeleton` while a query loads, else null.
- **Order and color:** slices are **sorted by value, descending**, before colors are assigned. The largest starts at 12 o'clock and the rest go clockwise (d3 angle 0 = top). Colors are distributed over the sorted order, so for N≥3 the largest slice gets the darkest color.
- **Layout:** the default `legendVariant "stacked"` wraps the chart in `ChartWithStackedLegend`.
  - Container **≥400px:** chart and legend side by side, each `flex:1`, gap 20, min-height 296, legend height 296.
  - **<400px:** legend under the chart.
- **Size:** `chartSize = clamp(150, min(500, chartColumnWidth, 300))` (semi-circular uses 600 in place of the 300 cap). Outer radius = 0.45·size.
- **Pie:** padAngle 0, cornerRadius 0.
- **Donut** (unusual): the colored band is only the **outer 10%** (inner radius 0.9·R). Under it, each slice draws a "track" wedge from a hole radius (0.28·0.9·R ≈ 0.25R) out to 0.9R, filled **sunk**. Result: a thin colored rim over a gray disc with a small hole. Pad angle 0.5°.
- **Semi-circular:** −90°→+90° (top half). Svg height = size/2 + 10; the center sits 10px above the bottom.
- **Hover:** the hovered slice slides **8px outward** along its bisector (spring 400/25) with `brightness(1.08)`. Others go to fill-opacity 0.4 (200ms ease). The hit area stays at the original position.
- **Tooltip:** header = slice label, one item `{label: value}`, 2-item vertical layout.
- **Stacked legend** (`shared/core/StackedLegend/*`):
  - Rows 32px tall, padding 4/8, radius-m (8). A hovered row, or the row linked to the hovered slice, gets a sunk background.
  - Row: 10×10 swatch (radius 2) centered in a 32px column (scales 1.2 on hover, 1.3 active), label in label-small text-neutral-primary with ellipsis, value right-aligned as a **percentage with 1 decimal** of the visible total.
  - Click toggles the slice (opacity 0.3). Legend hover and slice hover highlight each other.
  - Side by side, an overflowing list shows a header: `"{N} labels"` (label-small, text-neutral-secondary) plus up/down extra-small IconButtons, each scrolling one row.
  - Stacked (width <450, or more than 6 items): first **6** items, then a full-width secondary small button "Show more"/"Show less".

### RadialChart (LLM `RadialChart`)
- **Schema:** `labels`, `values` (Slice legacy fallback as Pie). Non-numbers become 0.
- **Defaults:** circular, `grid` false, **cornerRadius 10**, stacked legend (same `ChartWithStackedLegend` as Pie).
- **Data:** sorted by value descending; distributed colors over the sorted order.
- **Rings:** `maxRadius = 0.45·size`, `minRadius = 0.25·maxRadius`. Ring i (i=0 = largest value) is the **innermost**, spanning `minRadius + i·t + 2` to `minRadius + (i+1)·t`, with `t = (max−min)/N` (2px gap).
- **Arc:** starts at 12 o'clock, clockwise. Sweep = value ÷ maxValue × 360°, so the largest is a full circle. No background track.
- **Hover:** others go to fill-opacity 0.4; the hovered ring gets brightness 1.08. No pop-out. Tooltip as Pie.
- **Grid** (unused in genui): dashed `4 4` circles in border-default.

### SingleStackedBarChart (LLM `SingleStackedBarChart` → `SegmentedBar`)
- **Schema:** `labels`, `values`. Slice fallback; non-numbers become 0.
- **Rendering:** HTML, not SVG (`SegmentedBar/SegmentedBar.tsx`, `segmentedBar.scss`).
- **Track:** width 100%, height **20px**, background `background`, radius-s (6), shadow-s, padding 4px (2xs), gap 2px (3xs), overflow hidden.
- **Segments:**
  - Width = value ÷ total % (negatives clamp to 0); min width 2px; shadow-s.
  - First segment's left corners and last segment's right corners are radius-xs (4).
  - Each has a centered 1px line in **border-accent-emphasis**, inset 5px each side.
  - **Input order, not sorted.** Colors from the raw ramp in order: #0D47A1, #1565C0, …
- **Hover:** other segments go to opacity 0.5 (0.2s). A tooltip appears **above** the segment (`placement top`): header = label; items "Value" (numberTickFormatter, e.g. 1.5K) and "Percentage" (x.x%).
- **Legend:** DefaultLegend after a Separator, padding-top 0, container gap 12. Each item shows `label` + `xx.x%` (text-neutral-secondary), or "No data" when missing. Click does nothing.

### Slice (virtual)
`Slice(category: string, value: number)`. It renders null. It is consumed only through the legacy path `buildSliceData(labels)` by Pie, Radial and SingleStackedBar, where the value goes through `toChartNumber`. A null value marks the slice missing (the legend says "No data") and it counts as 0.

### ScatterChart (LLM `ScatterChart`)
- **Schema:** `datasets: ScatterSeries[]`, `xLabel?`, `yLabel?`.
- **Data:** each dataset unwraps to `{name, data:[{x,y,z?}]}`.
  - A point without a numeric x or y is dropped; an invalid z is dropped.
  - **`z` never affects size:** every dot has the same radius.
  - Empty datasets → null. Datasets with no points → domain 0..100.
- **Size:** total height 296 = 10 top margin + plot + **28px** x-axis band. The svg spans the container width.
- **Scales:** domain = data min..max, `nice()`, **not anchored at 0**. Y axis as cartesian. X axis: NumericXAxis, ticks hint `floor(width/60)`, centered labels.
- **Grid:** both horizontal and vertical, dashed `3 3`, border-default.
- **Dots:** r **4**, dataset color fill, 1.5px foreground stroke. Colors from `defaultChartPalette`, distributed by dataset index.
- **Hover:** nearest point within **30px**. That dot grows to r 6; other datasets dim to fill/stroke opacity 0.3 (0.15s).
- **Tooltip:** header = dataset name; items `{xLabel ?? "X": x}` and `{yLabel ?? "Y": y}`.
- **Legend:** DefaultLegend below, with "X-Axis:"/"Y-Axis:" captions.

### ScatterSeries (virtual)
`ScatterSeries(name: string, points: Point[])`. It renders null; ScatterChart reads its props. The name is both the legend key and the color key, so two datasets with the same name share a color and toggle together.

### Point (virtual)
`Point(x: number, y: number, z?: number)`. It renders null; ScatterChart reads its props. Values go through `toChartNumber`, so numeric strings work. `z` is parsed but has no visual effect.

---

## 8. Form controls

Sources: `genui-lib/<Name>/{schema.ts,index.tsx}` (props) and `components/<Name>/*.{tsx,scss}` (look). All sizes in px. Fields are `box-sizing: border-box` unless noted, so the heights below include the 1px border. Fonts: `body default` = Inter 16/24, `body small` = 14/21, `body heavy` = 16/24 w560, `label default` = 16/20, `label small` = 14/17.5. Every font has letter-spacing -0.01em. "Regular" weight is the Inter `wght` axis at 440 in light mode and 420 in dark (`openui-defaults.scss`), not a plain 400. Shadows: `shadow-s` = `0 1px 3px -2px rgba(0,0,0,.02), 0 2px 5px -2px rgba(0,0,0,.04)`; `shadow-m` = `0 4px 6px -2px rgba(0,0,0,.025), 0 2px 2px -2px rgba(0,0,0,.05)`. The dark theme raises the alphas to .06/.10 and .08/.12. Every genui control is `disabled` while the response is streaming.

### Form / FormControl / Label / Hint (layout + text)
- **Form** (`genui-lib/Form`). Props: `name`, `buttons` (Buttons ref), `fields` (FormControl[], default []). It is a vertical column with a **16 gap**: the fields come first, then the Buttons row.
- **FormControl** (`genui-lib/FormControl`). Props: `label`, `input` (Input | TextArea | Select | DatePicker | Slider | CheckBoxGroup | RadioGroup | Chips | OptionCards), `hint?`. It is a vertical column with an **8 gap** (`components/FormControl/formControl.scss`), holding Label, then the input, then the hint or error line. Children stretch to full width because the column's align-items is stretch.
- **Label** (`components/Label`): body default 16/24, `text-neutral-primary`. When disabled the text is `text-neutral-tertiary`. The required asterisk is a plain "*" placed **2px** after the text (`margin-left: space-3xs`), **in the same color as the label, not red**. It shows when `input.props.rules.required === true`. The genui code passes `className="text-sm font-medium"`, which are Tailwind classes. The library ships no rule for them, so ignore them unless the host app runs Tailwind. The genui **Label** component (prop `text`) renders the same Label on its own.
- **Hint** (`components/FormControl/Hint/hint.scss`): body small 14/21, `text-neutral-secondary`, laid out as a row with a 6 gap. The **error** form uses `text-danger-primary` and has a lucide `AlertCircle` icon (14px) in front of the message. An error replaces the hint.
- **The field itself is never drawn red in genui.** `FormControlRenderer` never passes `hasError` to `<FormControl>`, so the context is always false and the Input/TextArea error styles below are never applied. Only the red hint line appears. Decide deliberately whether to copy this.

### Button (`components/Button`, genui `genui-lib/Button`)
Genui props, in schema order: `label`, `action?`, `variant?` (primary | secondary | tertiary; "ghost" is also mapped to tertiary), `type?` (normal | destructive → `buttonType`), `size?` (extra-small | small | medium | large). Defaults: primary, medium, normal. Genui buttons have no icons. The base component supports `iconLeft`/`iconRight`, sized 1em with a 6 gap.
Base styles: `display:flex; align-items:center`. There is **no justify-content**, so content sits at the start (left). Border 1px (transparent unless a variant sets it). Transition: all properties, 0.12s ease. Font weight is regular (not medium). There is no custom focus style, so the browser's default focus outline is what shows.

| size | height | pad V / H | font | radius |
|---|---|---|---|---|
| extra-small | 28 | 4.25 / 8 | label small 14/17.5 | 6 |
| small | 32 | 6.25 / 10 | label small 14/17.5 | 7 |
| medium (default) | 36 | 7 / 10 | label default 16/20 | 8 |
| large | 40 | 9 / 12 | label default 16/20 | 10 |

| variant | bg | text | border | shadow | hover | pressed | disabled |
|---|---|---|---|---|---|---|---|
| primary | interactive-accent-default | text-accent-primary | border-accent | shadow-m | bg interactive-accent-hover, no shadow | bg interactive-accent-pressed | bg interactive-accent-disabled, no shadow |
| secondary | transparent | text-neutral-primary | border-interactive | shadow-m | bg highlight, no shadow | bg highlight | text text-neutral-tertiary, no shadow |
| tertiary | transparent | text-neutral-primary | transparent | – | bg highlight | bg highlight + border border-interactive | text text-neutral-tertiary, **border border-default** |
| destructive primary | interactive-destructive-accent-default | text-danger-inverted-primary | border-accent | – | interactive-destructive-accent-hover | interactive-destructive-accent-pressed | interactive-destructive-accent-disabled |
| destructive secondary | interactive-destructive-default | text-danger-primary | border-danger | – | interactive-destructive-hover | interactive-destructive-hover | bg interactive-destructive-disabled, text text-danger-tertiary |
| destructive tertiary | transparent | text-danger-primary | transparent | – | interactive-destructive-hover | interactive-destructive-hover + border border-danger | text text-danger-tertiary |

**Buttons** (`components/Buttons`). Genui props: `buttons` (Button[]), `direction?` (row, the default, maps to horizontal; column maps to vertical). Spacing is a **12 gap**. A row wraps (`flex-wrap: wrap`), and each button sizes to its content. A column is 100% wide, so the buttons stretch to full width with their label still left-aligned.

### IconButton (`components/IconButton`, genui `genui-lib/IconButton`)
Genui props: `name` (the aria-label and action label), `icon` (Icon ref), `action?`, `variant?` (primary | secondary | tertiary), `size?` (extra-small … large), `shape?` (square | circle). **Genui defaults: variant secondary**, size medium, shape square. The base component defaults to primary. Genui has no destructive option.
The colors per variant and state are **identical to Button**, including the destructive set (`appearance="destructive"`). The button is square, padding 0, with the icon centered.

| size | box | icon slot | square radius |
|---|---|---|---|
| 3-extra-small (not in genui) | 20 | 10 | 6 |
| 2-extra-small (not in genui) | 24 | 12 | 5 |
| extra-small | 28 | 14 | 6 |
| small | 32 | 16 | 7 |
| medium | 36 | 16 | 8 |
| large | 40 (min 40) | 16 | 10 |

Circle shape uses radius 9999. In genui the glyph is a lucide icon rendered through `IconWrapper`. Its default `size={14}` makes the svg **14×14**, centered in the slot. The icon is drawn in currentColor, so it takes the variant's text color.

### Input (`components/Input`, genui `genui-lib/Input`)
Genui props: `name`, `placeholder?` (default ""), `type?` (text | email | password | number | url; default text), `rules`, `value` (reactive). Genui always uses size **medium**.
Font body default 16/24, color `text-neutral-primary`, background `highlight-subtle`, border 1px `border-interactive`, width 100%. Box-shadow, border color and background each transition over 0.16s ease.

| size | height | pad V / H | radius |
|---|---|---|---|
| small | 32 | 3 / 8 | 7 |
| medium | 36 | 5 / 11 | 8 |
| large | 40 | 7 / 12 | 10 |

- Placeholder: `text-neutral-secondary`.
- Hover: border stays `border-interactive` (no visible change).
- **Focus**: border `border-interactive-emphasis` plus an outer ring `0 0 0 2.5px border-default`. Outline none.
- **Error** (`hasError`): border `border-danger-emphasis` plus an outer ring `0 0 0 2.5px border-danger`. The ring shows even without focus, and the same style holds when focused.
- Disabled: bg `sunk`, border `border-default`, text `text-neutral-tertiary`.

### TextArea (`components/TextArea`, genui `genui-lib/TextArea`)
Genui props: `name`, `placeholder?`, `rows?` (default **3**), `rules`, `value`. Same palette as Input. Padding 8 vertical / 12 horizontal, **radius 12**, not resizable, height = rows × 24 + 18 (3 rows = 90). Placeholder, focus (emphasis border plus 2.5px `border-default` ring) and disabled match Input. **Error shows only a `border-danger-emphasis` border, with no ring.**

### Select (`components/Select`, genui `genui-lib/Select`, menu `components/_menu.scss`)
Genui props: `name`, `items` (SelectItem{`value`,`label`}[]), `placeholder?` (default **"Select..."**), `rules`, `value`, `size?` (small | medium | large → sm/md/lg; default md). Items with no `value` are dropped. When `label` is missing, the value is shown.
**Trigger**: inline-flex, space-between, 8 gap. Its width comes from its content; it fills the row only because the FormControl column stretches it. Background `highlight-subtle`, border 1px **`border-default`** (Input uses border-interactive), body default 16/24, text `text-neutral-primary`. No focus ring (outline none). **No error style.** Chevron: lucide `ChevronDown` 16×16 at the trailing edge. It rotates 180° when open (0.2s, cubic-bezier(.4,0,.2,1)).

| size | height | pad V / H | font | radius |
|---|---|---|---|---|
| sm | 32 | 4.5 / 8 | body small 14/21 | 7 |
| md | 36 | 5 / 11 | body default 16/24 | 8 |
| lg | 40 | 7 / 12 | body default 16/24 | 10 |

Placeholder text is `text-neutral-secondary`. On hover the bg becomes `highlight` and the border `border-interactive`; a selected value keeps `text-neutral-primary`. Open: border `border-interactive`, bg `highlight`. Disabled: bg `highlight-subtle`, text `text-neutral-tertiary`, border `border-default`.

**Dropdown menu** (Radix popper placement): it opens below the trigger with a 2px offset. Its min width is the trigger width (`--radix-select-trigger-width`), its max height is 372, and it clips overflow. Collision flipping is Radix default behavior and is not in the source.
- Surface: radius **14**, no CSS border. The background is `foreground` mixed 6% toward `text-white` in oklch, which looks the same in light mode and slightly lighter grey in dark mode.
- Shadow: a 1px hairline ring in `text-neutral-primary` at 6% (`0 0 0 1px`), plus `0 4px 12px -2px rgba(0,0,0,.05)` and `0 16px 32px -8px rgba(0,0,0,.08)`.
- Viewport padding: 4 top and bottom, 0 at the sides.
- Opening animation: fades in from opacity 0 and scales from .95 to 1 over 180ms ease-out, from the top center.
- **Rows**: height **32**, padding 0 16, **trailing padding 24** to make room for the tick. Square corners, except the first and last rows, which get radius 10 (14 − 4) on their outer corners. Body default; the content-sm size uses body small 14. Row color is `text-neutral-primary`, but the option text span (`.openui-select-item-text`) is **`text-neutral-secondary`**, so option labels render grey.
- Row states: hovered, focused or checked rows get bg `highlight`. Disabled rows are at 50% opacity.
- Tick: lucide `Check` 16px in a 14×14 box, **right 8**, vertically centered, shown on the checked row, in the row's primary color.
- Group label: padding 8 16 4, 12px/12px, `text-neutral-primary` at 60%.
- Separator: 1px `border-default` top border, margin 4 0. Group spacing: 2 gap.

### DatePicker (`components/DatePicker/helpers/components/floatingDatePickerRenderer.scss`, genui `genui-lib/DatePicker`)
Genui props: `name`, `mode?` (single | range; default single), `rules`, `value`.
**Trigger**: full width, space-between, padding 8 vertical / 12 horizontal, so the height is **42** (24 + 16 + 2), taller than Input md. Border 1px `border-default`, **radius 8**, bg **`sunk`**, `shadow-s`, body default 16/24 in `text-neutral-primary`, with text overflow ellipsized on one line. Placeholder text is "Select a date" (or "Select a range" in range mode) in `text-neutral-secondary`. A chosen date shows as `MMM d, yyyy`; a range shows as two such dates. Hover (closed) and open both set the border to `border-interactive` and keep bg `sunk`. Trailing lucide `ChevronDown` 16px rotates 180° when open (0.2s). No focus or error styles. The trigger is a div, so it cannot be disabled.
**Popover**: opens bottom-start with a 5px offset, flipping to the other side when needed (floating-ui). Width fits its content. Background `foreground`, **radius 14**, border 1px `border-interactive`, `shadow-s`, same scale-and-fade animation as the Select menu. Inside it, the calendar has padding 18, rows of **40×40** day cells with radius 8, label default text, and `label small` weekday headers in `text-neutral-secondary`. Day states: hover bg `highlight-subtle`; today bg `sunk`; selected bg `interactive-accent-default` with `text-accent-primary`; range middle bg `highlight`. Previous/next buttons are hidden, so navigation uses month and year dropdowns.

### CheckBoxGroup / CheckBoxItem (`components/CheckBoxGroup`, `components/CheckBoxItem`)
Genui props: `name`, `items` (CheckBoxItem{`label`, `description` (a **required** string), `name`, `defaultChecked?`}[]), `rules`, `value` (record name → bool). **Genui never sets a group variant, so the group is always "clear".**
- Group: column, **6 gap**, radius 12. Clear: no border, no padding. Card: 1px `border-default` border, padding 12. Sunk: card plus bg `sunk`. These three variants are shared with Radio and Switch groups.
- Item row: flex with items aligned to the top, **8 gap** between box and text, padding 2 vertical. The text column holds the label (body default 16/24, `text-neutral-primary`; disabled `text-neutral-tertiary`) and an optional description (body default 16/24, **same size**, `text-neutral-secondary`). Long words wrap anywhere.
- **Box**: 16×16 (a Radix button), radius 4, 1px border `border-interactive`, transparent background, **margin-top 4** so it centers on the 24px first line.
  - Checked: bg `interactive-accent-default`. **The border stays `border-interactive`.**
  - Hover (unchecked): bg `sunk`.
  - Disabled: the box uses `text-neutral-tertiary` and opacity is unchanged.
- **Check glyph**: svg 10×8, path `M9 1 L3.5 6.5 L1 4`, stroke **1.5** with round caps and joins, colored `text-accent-primary`, centered in the box.

### RadioGroup / RadioItem (`components/RadioGroup`, `components/RadioItem`)
Genui props: `name`, `items` (RadioItem{`label`, `description` (required string), `value`}[]), `defaultValue?`, `rules`, `value`. The group variant is always clear (column, 6 gap). The row layout and text styles match the checkbox.
**Indicator**: 16×16, margin-top 4, drawn as three stacked svg circles on a 16 viewBox:
1. A filled disc of radius 7.
2. A 1px stroke at radius 6.5 (the border).
3. An inner dot of radius 4 (8px across).

| state | disc | border | inner dot |
|---|---|---|---|
| unchecked | foreground | border-interactive | foreground (invisible) |
| unchecked hover | foreground | border-interactive | **border-interactive** (an 8px grey dot) |
| checked | interactive-accent-default | border-accent | **foreground** (a white center: an accent ring with an 8px hole) |
Disabled: opacity 0.5.

### SwitchGroup / SwitchItem (`components/SwitchGroup`, `components/SwitchItem`)
Genui props: `name`, `items` (SwitchItem{`label?`, `description?`, `name`, `defaultChecked?`}[]), **`variant?` (clear | card | sunk; default clear; this group does pass it through)**, `value`. Group styles are as described for checkboxes (6 gap; card and sunk get padding 12, radius 12, 1px `border-default`).
- **Track**: 24×16 outer size, radius 9999, border 1px `border-default`, bg `sunk`, padding 2, margin-top 4. The track is a Radix `<button>`; the SCSS sets no box-sizing, and the outer size assumes the browser's default `border-box` for buttons, which is also what makes the thumb travel symmetric.
  - Checked: bg `interactive-accent-default`, border `border-accent`.
  - Hover (unchecked): border `border-interactive`.
  - Disabled: opacity 0.5.
  - The background color animates over 150ms, cubic-bezier(.4,0,.2,1).
- **Thumb**: 10×10 circle, `foreground`, `shadow-s`, vertically centered, inset 3 from the left. When checked it slides **+8 px** (from x 3 to 11, leaving 3 on the right), over 150ms with the same curve.
- The label and description sit beside the track with an 8 gap. Both are body default; the label is `text-neutral-primary` and the description `text-neutral-secondary`.

### Chips (`components/Chips`, genui `genui-lib/Chips`)
Genui props: `name`, `type` (single | multiple, **default multiple**), `items` (ChipItem{`value`, `label`, `icon?`, `disabled?`}[], default []), `rules`, `defaultValue?` (a string or string[]). Chips does not use ToggleGroup or ToggleItem.
- Container: wrapping flex row, **8 gap** both ways.
- Chip: inline-flex, padding **6 vertical / 8 horizontal**, 1px `border-interactive` border, **radius 8**, label default 16/20, so the height is **34**. Transparent background, text `text-neutral-primary`. Optional icon is **14×14**, separated from the text by a 6 gap. The text stays on one line with an ellipsis.
- Hover (unselected): border `border-default`, bg `sunk-light`.
- **Selected**: border `border-interactive-selected`, bg `highlight-strong`. There is no check glyph and the text color does not change.
- Focus-visible: 2px `border-accent` outline with a 2 offset.
- Disabled (per chip or while streaming): opacity 0.6.
- Border, background and opacity transition over 0.15s.

### OptionCards (`components/OptionCards`, genui `genui-lib/OptionCards`)
Genui props: `name`, `type` (single | multiple, **default single**), `items` (OptionCard{`value`, `title`, `subtitle?`, `topContent?` (Icon or Image), `disabled?`}[]), `rules`, `defaultValue?`. Title and subtitle support inline markdown.

**Layout**: cards fill rows of at most 3, with a **12 gap** between rows and between columns. Every card in a row stretches to the row's tallest card. Row grouping (`getRowConfiguration(n, 3)` in `components/_shared/cards/smallCardBlockUtils.ts`):
- When n % 3 = 0: all rows of 3.
- When n % 3 = 2: rows of 3 with one row of 2 inserted in the middle (5 → 3,2; 8 → 3,2,3).
- When n % 3 = 1: rows of 3, ending in 2,2 (4 → 2,2; 7 → 3,2,2).

The grid responds to its own width (a container query):
- At **768 or narrower**: a plain 2-column grid. With an odd count, the last card spans both columns.
- At **480 or narrower**: 1 column.

**Card**:
- Padding **10**, 1px `border-interactive` border, **radius 14**, transparent background, content start-aligned.
- Content is a column with a **12 gap**: the top slot, then the text block.
- Top slot, icon variant: a **32×32** tile, radius 6, bg `sunk`, icon in `text-neutral-primary` (lucide 14px through IconWrapper).
- Top slot, image variant: **72×72**, radius 8, image cropped to fill.
- Text block: title and subtitle with a 2 gap. Title is **body heavy 16/24 w560** in `text-neutral-primary`. Subtitle is body small 14/21 in `text-neutral-secondary`.

**Card states**:
- Hover (unselected): border `border-interactive-emphasis`.
- **Selected**: bg `sunk`, border `border-interactive-selected`. There is no radio or check indicator.
- Disabled: opacity 0.5, with title and subtitle in `text-neutral-tertiary`.
- Focus-visible: 2px `border-accent` outline with a 2 offset.
- Transitions: 0.16s ease-out.

### Slider (`components/Slider/{Slider,SliderBlock}.tsx`, `slider.scss`, genui `genui-lib/Slider`)
Genui props: `name`, `variant` (continuous | discrete, **required**), `min`, `max`, `step?`, `defaultValue?` (number[]; one entry gives one thumb, two entries give a range), `label?` (the field `name` is shown when it is missing), `rules`, `value`.

**Header row** (above the slider): space-between, margin-bottom **14** (8 when an error is shown).
- Label: label default 16/20 in `text-neutral-primary`, with padding-top 6.
- Right side, continuous variant: an editable value **Input** (medium, 36 high), text right-aligned with 8 side padding. It is **80** wide for a single value; a range shows two **64**-wide inputs joined by an **8×2** `text-neutral-secondary` dash with 6 gaps.
- Right side, discrete variant: a **Select** md trigger 36 high instead, **100** wide (single) or 80 wide (range).
- Value errors appear below as label small `text-danger-primary` with an `AlertCircle` (14px) and a 4 gap; the input border becomes `border-danger-emphasis`.
- While streaming, the right-side controls are hidden.

**Track**:
- Outer bar: **10** tall, bg `sunk`, radius 6, 10 horizontal padding.
- Interaction area inside it: 20 tall, at least 100 wide.
- Filled range: `interactive-accent-default`, radius 6. It extends 10 past the left end and 8 past the right end into the padding, so the fill starts flush with the bar's left edge. When a single thumb sits at the minimum, the fill is transparent.

**Thumb**:
- **20×20**, radius 6, background `foreground`, a 1px `border-default` outline, `shadow-s`.
- Inner hover: bg `sunk` (0.2s).
- Center dot: **6×6**, radius 1, `interactive-accent-default`.
- Thumbs stay inside the track bounds (Radix default inset).

**Value bubble** (it appears only while the thumb is hovered or focused):
- Font: label small 14 in `text-neutral-primary`.
- Box: bg `foreground`, padding 4, radius 6, 1px `border-interactive`, `shadow-s`.
- Position: horizontally centered on the thumb with its top edge 35 above the thumb.
- Fades in over 0.2s.

**Discrete dots**: one **4×4** circle per step, centered on the step position. Dots outside the selected value(s) are `text-neutral-tertiary`; dots inside the selection are `foreground` (white on the fill).

**Min/max labels**: a row under the track (8 above it, 4 side padding) with min at the left and max at the right, label small 14 in `text-neutral-secondary`. Numbers of 1000 or more use compact lowercase form, such as "1.5k".

**Disabled**: the whole slider is at opacity 0.5 and ignores input.

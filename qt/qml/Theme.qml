// SPDX-License-Identifier: MIT
// Design tokens for the OpenUI components, light and dark: react-ui's openui-defaults.scss
// (docs/react-ui-visual.md §1). `Theme.mode` is "system" (follows the OS), "light" or "dark".
pragma Singleton
import QtQuick

QtObject {
    id: theme

    property string mode: "system"
    readonly property bool dark: mode === "dark"
                                 || (mode === "system" && Qt.styleHints.colorScheme === Qt.ColorScheme.Dark)

    // Alpha over near-black (light) or near-white (dark), as the react-ui tokens are defined.
    function ink(alpha) { return dark ? Qt.rgba(0xFD / 255, 0xFD / 255, 0xFD / 255, alpha) : Qt.rgba(3 / 255, 3 / 255, 3 / 255, alpha) }
    function alpha(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }

    // ── surfaces ──
    readonly property color background: dark ? "#0A0A0A" : "#F5F5F5"
    /// Raised surface: modal, popovers, clickable cards, carousel slides.
    readonly property color foreground: dark ? "#171717" : "#FDFDFD"
    readonly property color sunkLight: ink(0.02)
    readonly property color sunk: ink(0.04)
    readonly property color sunkDeep: ink(0.08)
    readonly property color elevated: ink(0.08)
    readonly property color highlightSubtle: ink(0.02)
    readonly property color highlight: ink(0.04)
    readonly property color highlightStrong: ink(0.08)
    readonly property color overlay: dark ? "#99000000" : "#66000000"
    readonly property color invertedBackground: dark ? "#FDFDFD" : "#030303"

    // ── text ──
    readonly property color text: dark ? "#FAFAFA" : "#030303"
    readonly property color textSecondary: dark ? "#99FAFAFA" : "#99030303"
    readonly property color textTertiary: dark ? "#33FAFAFA" : "#33030303"
    readonly property color textMuted: textSecondary
    readonly property color textDisabled: textTertiary
    readonly property color textAccent: "#FDFDFD"
    readonly property color brand: "#2563EB"

    // ── interactive and borders ──
    readonly property color accent: "#2563EB"
    readonly property color accentHover: "#CC2563EB"
    readonly property color accentDisabled: "#662563EB"
    readonly property color destructive: "#DC2626"
    readonly property color destructiveHover: "#EF4444"
    readonly property color destructivePressed: "#B91C1C"
    readonly property color border: ink(0.06)
    readonly property color borderInteractive: ink(0.12)
    readonly property color borderEmphasis: dark ? Qt.rgba(0xFD / 255, 0xFD / 255, 0xFD / 255, 0.40) : Qt.rgba(3 / 255, 3 / 255, 3 / 255, 0.30)
    readonly property color borderSelected: dark ? "#FAFAFA" : "#030303"
    readonly property color borderAccent: dark ? "#332563EB" : "#142563EB"
    readonly property color focus: "#4D2563EB"

    // ── status ──
    readonly property color infoBg: "#1F3B82F6"
    readonly property color successBg: "#1F16A34A"
    readonly property color warningBg: "#29EAB305"
    readonly property color dangerBg: "#1FDC2626"
    readonly property color infoText: dark ? "#93C5FD" : "#1E40AF"
    readonly property color successText: dark ? "#86EFAC" : "#166534"
    readonly property color warningText: dark ? "#FDE046" : "#854D0F"
    readonly property color dangerText: dark ? "#FCA5A5" : "#B91C1C"
    readonly property color infoBorder: "#2563EB"
    readonly property color successBorder: "#16A34A"
    readonly property color warningBorder: "#CA8A06"
    readonly property color dangerBorder: "#DC2626"
    readonly property color error: dangerText

    function statusBg(v) {
        switch (v) {
        case "info": return infoBg
        case "success": return successBg
        case "warning": return warningBg
        case "danger": case "error": return dangerBg
        default: return sunk
        }
    }
    function statusText(v) {
        switch (v) {
        case "info": return infoText
        case "success": return successText
        case "warning": return warningText
        case "danger": case "error": return dangerText
        default: return text
        }
    }
    function statusBorder(v) {
        switch (v) {
        case "info": return infoBorder
        case "success": return successBorder
        case "warning": return warningBorder
        case "danger": case "error": return dangerBorder
        default: return borderSelected
        }
    }

    // ── charts: react-ui's OCEAN_DEFAULT ramp, same in both themes ──
    readonly property var chartRamp: ["#0D47A1", "#1565C0", "#1976D2", "#1E88E5", "#2196F3", "#42A5F5",
                                      "#64B5F6", "#90CAF9", "#BBDEFB", "#E3F2FD", "#EFF8FF"]
    /// getDistributedColors: middle-out picks from the ramp for `n` series.
    function chartColors(n) {
        const r = chartRamp, out = []
        if (n <= 0) return out
        if (n === 1) return [r[5]]
        if (n === 2) return [r[4], r[6]]
        const start = 5 - Math.floor((n - 1) / 2)
        for (let i = 0; i < n; ++i) out.push(r[((start + i) % 11 + 11) % 11])
        return out
    }

    // ── spacing, radii ──
    readonly property var space: ({ "none": 0, "3xs": 2, "2xs": 4, "xs": 6, "s": 8, "s-m": 10, "m": 12,
                                    "m-l": 16, "l": 18, "xl": 24, "2xl": 36, "3xl": 48 })
    /// Stack gap names: none 0, xs 6, s 8, m 12, l 18, xl 24, 2xl 36 (unknown → m).
    function gap(name, fallback) {
        const g = ({ "none": 0, "xs": 6, "s": 8, "m": 12, "l": 18, "xl": 24, "2xl": 36 })[name]
        return g === undefined ? (fallback === undefined ? 12 : fallback) : g
    }
    readonly property int radiusXs: 4
    readonly property int radiusS: 6
    readonly property int radiusM: 8
    readonly property int radiusL: 10
    readonly property int radiusXl: 12
    readonly property int radius2xl: 14
    readonly property int radius3xl: 16

    // ── type: Inter, as react-ui ──
    property FontLoader interLoader: FontLoader { source: Qt.resolvedUrl("fonts/InterVariable.ttf") }
    property FontLoader interItalicLoader: FontLoader { source: Qt.resolvedUrl("fonts/InterVariable-Italic.ttf") }
    readonly property string fontFamily: interLoader.status === FontLoader.Ready ? interLoader.name : Qt.application.font.family
    readonly property string monoFamily: Qt.platform.os === "osx" ? "Menlo" : Qt.platform.os === "windows" ? "Consolas" : "DejaVu Sans Mono"
    readonly property int weightRegular: dark ? 420 : 440
    readonly property int weightMedium: 560
    readonly property int weightBold: 600
    readonly property int weightHeavy: 700
    readonly property int fontXs: 12
    readonly property int fontS: 14
    readonly property int fontM: 16
    readonly property int fontL: 18
    readonly property int fontXl: 24
    readonly property int font2xl: 28
    readonly property int controlHeight: 36

    // ── chart number formats (react-ui utils/styleUtils.ts, PortalTooltip) ──
    function formatTick(v) {
        const a = Math.abs(v)
        if (a < 1000) return Number.isInteger(v) ? String(v) : v.toFixed(2)
        const u = a >= 1e12 ? 1e12 : a >= 1e9 ? 1e9 : a >= 1e6 ? 1e6 : 1e3
        const s = u === 1e12 ? "T" : u === 1e9 ? "B" : u === 1e6 ? "M" : "K"
        if (a >= 10 * u) return Math.round(v / u) + s
        const f = (v / u).toFixed(1)
        return (f.endsWith(".0") ? f.slice(0, -2) : f) + s
    }
    function formatValue(v) {
        if (v === null || v === undefined || Number.isNaN(v)) return "No data"
        const a = Math.abs(v)
        if (a < 100000) return Number(v).toLocaleString(Qt.locale("en_US"), "f", Number.isInteger(v) ? 0 : 1)
        const units = [[1e12, "T"], [1e9, "B"], [1e6, "M"], [1e3, "K"]]
        for (const [u, s] of units)
            if (a >= u) return (Math.floor(v / u * 10) / 10) + s
        return String(v)
    }
}

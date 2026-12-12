// SPDX-License-Identifier: MIT
// Chart helpers ported from react-ui components/Charts (d3-scale nice/ticks, d3-shape curves) and
// genui-lib/helpers.ts buildChartData.
.pragma library

function list(v) {
    if (v === null || v === undefined || typeof v !== "object") return null
    if (v.count !== undefined && v.nodes !== undefined) return v.nodes
    return typeof v.length === "number" ? Array.prototype.slice.call(v) : null
}

/// toChartNumber: finite numbers, numeric strings and booleans; anything else is missing (NaN).
function num(v) {
    if (typeof v === "number") return isFinite(v) ? v : NaN
    if (typeof v === "boolean") return v ? 1 : 0
    if (typeof v === "string" && v.trim() !== "") { const n = Number(v); return isFinite(n) ? n : NaN }
    return NaN
}

/// buildChartData (Series form): categories, series keys in first-seen order, values[key][i].
function build(labels, series) {
    const cats = (list(labels) ?? []).map(l => l === null || l === undefined ? "" : String(l))
    const sers = (list(series) ?? []).map(s => s && s.props ? s.props : s).filter(s => s)
    const keys = [], values = {}
    // Tabular form: series[0] is itself an array of rows.
    if (sers.length && list(sers[0]) && !sers[0].category) {
        const rows = sers.map(r => list(r) ?? [])
        const names = cats.slice(1)
        const outCats = rows.map(r => String(r[0] ?? ""))
        names.forEach((n, k) => { keys.push(n); values[n] = rows.map(r => num(r[k + 1])) })
        return { categories: outCats, keys: keys, values: values }
    }
    for (const s of sers) {
        const vals = list(s.values)
        if (typeof s.category !== "string" || !vals || vals.length === 0) continue
        if (!(s.category in values)) keys.push(s.category)
        values[s.category] = cats.map((_, i) => i < vals.length ? num(vals[i]) : NaN)
    }
    return { categories: cats, keys: keys, values: values }
}

/// Labels and values for the 1D charts; the legacy Slice form when labels holds Slice nodes.
function build1d(labels, values) {
    const ls = list(labels) ?? []
    if (ls.length && ls[0] && ls[0].props && ls[0].typeName === "Slice")
        return ls.map(s => ({ label: String(s.props.category ?? ""), value: num(s.props.value), missing: !isFinite(num(s.props.value)) }))
    const vs = list(values) ?? []
    return ls.map((l, i) => { const v = num(vs[i]); return { label: String(l ?? ""), value: isFinite(v) ? v : 0, missing: false } })
}

// ── d3-array ticks / d3-scale nice ──
const e10 = Math.sqrt(50), e5 = Math.sqrt(10), e2 = Math.sqrt(2)
function tickIncrement(start, stop, count) {
    const step = (stop - start) / Math.max(0, count), power = Math.floor(Math.log10(step)), error = step / Math.pow(10, power)
    const factor = error >= e10 ? 10 : error >= e5 ? 5 : error >= e2 ? 2 : 1
    return power >= 0 ? factor * Math.pow(10, power) : -Math.pow(10, -power) / factor
}
function nice(start, stop, count) {
    let prestep
    if (start === stop) return [start, stop]
    for (let i = 0; i < 10; ++i) {
        const step = tickIncrement(start, stop, count)
        if (step === prestep) break
        if (step > 0) { start = Math.floor(start / step) * step; stop = Math.ceil(stop / step) * step }
        else if (step < 0) { start = Math.ceil(start * step) / step; stop = Math.floor(stop * step) / step }
        else break
        prestep = step
    }
    return [start, stop]
}
function ticks(start, stop, count) {
    if (!(count > 0) || start === stop) return [start]
    const inc = tickIncrement(start, stop, count), out = []
    if (!isFinite(inc) || inc === 0) return [start]
    if (inc > 0) {
        const i0 = Math.ceil(start / inc), i1 = Math.floor(stop / inc)
        for (let i = i0; i <= i1; ++i) out.push(i * inc)
    } else {
        const i0 = Math.ceil(start * -inc), i1 = Math.floor(stop * -inc)
        for (let i = i0; i <= i1; ++i) out.push(i / -inc)
    }
    return out
}
/// The y domain: includes 0, nice'd.
function yDomain(lo, hi, count) {
    if (!isFinite(lo) || !isFinite(hi)) { lo = 0; hi = 1 }
    lo = Math.min(0, lo); hi = Math.max(0, hi)
    if (lo === hi) hi = lo + 1
    return nice(lo, hi, count)
}

// ── d3-shape curves → SVG path data ──
function sign(x) { return x < 0 ? -1 : 1 }
/// Runs of consecutive defined points.
function segments(pts) {
    const out = []
    let cur = []
    for (const p of pts) {
        if (p && isFinite(p.y)) cur.push(p)
        else if (cur.length) { out.push(cur); cur = [] }
    }
    if (cur.length) out.push(cur)
    return out
}
function linearPath(seg) { return seg.map((p, i) => (i ? "L" : "M") + p.x + " " + p.y).join("") }
function stepPath(seg) {
    let d = "M" + seg[0].x + " " + seg[0].y
    for (let i = 1; i < seg.length; ++i) {
        const m = (seg[i - 1].x + seg[i].x) / 2
        d += "L" + m + " " + seg[i - 1].y + "L" + m + " " + seg[i].y + "L" + seg[i].x + " " + seg[i].y
    }
    return d
}
/// curveMonotoneX (Fritsch–Carlson tangents, as d3).
function monotonePath(seg) {
    const n = seg.length
    if (n < 3) return linearPath(seg)
    const t = new Array(n)
    for (let i = 1; i < n - 1; ++i) {
        const h0 = seg[i].x - seg[i - 1].x, h1 = seg[i + 1].x - seg[i].x
        const s0 = (seg[i].y - seg[i - 1].y) / (h0 || (h1 < 0 && -0)), s1 = (seg[i + 1].y - seg[i].y) / (h1 || (h0 < 0 && -0))
        const p = (s0 * h1 + s1 * h0) / (h0 + h1)
        t[i] = (sign(s0) + sign(s1)) * Math.min(Math.abs(s0), Math.abs(s1), 0.5 * Math.abs(p)) || 0
    }
    const slope2 = (a, b, tt) => { const h = b.x - a.x; return h ? (3 * (b.y - a.y) / h - tt) / 2 : tt }
    t[0] = slope2(seg[0], seg[1], t[1])
    t[n - 1] = slope2(seg[n - 2], seg[n - 1], t[n - 2])
    let d = "M" + seg[0].x + " " + seg[0].y
    for (let i = 1; i < n; ++i) {
        const a = seg[i - 1], b = seg[i], dx = (b.x - a.x) / 3
        d += "C" + (a.x + dx) + " " + (a.y + dx * t[i - 1]) + " " + (b.x - dx) + " " + (b.y - dx * t[i]) + " " + b.x + " " + b.y
    }
    return d
}
function curve(variant, seg) {
    return variant === "linear" ? linearPath(seg) : variant === "step" ? stepPath(seg) : monotonePath(seg)
}

/// An arc wedge between radii r0 < r1, angles in radians with 0 at 12 o'clock, clockwise.
function wedge(cx, cy, r0, r1, a0, a1) {
    const big = a1 - a0 > Math.PI ? 1 : 0
    const pt = (r, a) => (cx + r * Math.sin(a)) + " " + (cy - r * Math.cos(a))
    if (a1 - a0 >= 2 * Math.PI - 1e-6) {
        // full ring: two halves
        const half = (a0 + a1) / 2
        return wedge(cx, cy, r0, r1, a0, half) + wedge(cx, cy, r0, r1, half, a1)
    }
    let d = "M" + pt(r1, a0) + "A" + r1 + " " + r1 + " 0 " + big + " 1 " + pt(r1, a1)
    if (r0 > 0) d += "L" + pt(r0, a1) + "A" + r0 + " " + r0 + " 0 " + big + " 0 " + pt(r0, a0) + "Z"
    else d += "L" + cx + " " + cy + "Z"
    return d
}

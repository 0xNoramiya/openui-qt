// SPDX-License-Identifier: MIT
// react-ui genui-lib/selectionFieldUtils.ts and smallCardBlockUtils.ts.
.pragma library

/// QML hands list props over as sequence objects: Array.isArray is false for them.
function isList(v) { return v !== null && v !== undefined && typeof v === "object" && typeof v.length === "number" }
function list(v) { return isList(v) ? Array.prototype.slice.call(v) : null }
function strings(v) { return isList(v) ? list(v).filter(x => typeof x === "string") : [] }

/// The shown selection: the stored value, else the default.
function normalizeSelection(type, stored, def) {
    if (type === "single") {
        if (typeof stored === "string" && stored !== "") return [stored]
        if (isList(stored) && typeof stored[0] === "string") return [stored[0]]
        if (typeof def === "string" && def !== "") return [def]
        if (isList(def) && typeof def[0] === "string") return [def[0]]
        return []
    }
    if (isList(stored)) return strings(stored)
    if (typeof stored === "string" && stored !== "") return [stored]
    if (isList(def)) return strings(def)
    if (typeof def === "string" && def !== "") return [def]
    return []
}

/// The default written to the form once streaming ends.
function storedDefault(type, def) {
    if (type === "single") {
        if (typeof def === "string" && def) return def
        if (isList(def) && typeof def[0] === "string" && def[0]) return def[0]
        return undefined
    }
    if (isList(def)) return strings(def)
    if (typeof def === "string") return def ? [def] : []
    return undefined
}

function toggle(type, selection, v) {
    if (type === "single") return selection[0] === v ? [] : [v]
    return selection.indexOf(v) >= 0 ? selection.filter(x => x !== v) : selection.concat([v])
}

/// Rows of at most `max` cards: n%3==0 → 3s; n%3==2 → a 2-row in the middle; n%3==1 → 3s then 2,2.
function rowConfiguration(n, max) {
    if (n <= 0) return []
    if (max === 2) {
        const rows = []
        for (let i = 0; i < Math.floor(n / 2); ++i) rows.push(2)
        if (n % 2) rows.push(1)
        return rows
    }
    if (n === 1) return [1]
    if (n % 3 === 0) return Array(n / 3).fill(3)
    if (n % 3 === 2) {
        const rows = Array(Math.floor(n / 3)).fill(3)
        rows.splice(Math.ceil(rows.length / 2), 0, 2)
        return rows
    }
    return Array(Math.floor((n - 4) / 3)).fill(3).concat([2, 2])
}

/// Responsive rows: ≤480 one column, ≤768 two (an odd last spans both), else rowConfiguration.
function rowsFor(n, max, width, responsive) {
    if (responsive !== false && width > 0 && width <= 480) return Array(n).fill(1)
    if (responsive !== false && width > 0 && width <= 768) {
        const rows = Array(Math.floor(n / 2)).fill(2)
        if (n % 2) rows.push(1)
        return rows
    }
    return rowConfiguration(n, max)
}

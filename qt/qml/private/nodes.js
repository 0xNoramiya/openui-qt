// SPDX-License-Identifier: MIT
// Node lists in bindings. Reading a NodeList's `nodes` property here (not calling a C++ function)
// makes the binding depend on it, so it re-evaluates when rows stream in.
.pragma library

/// The Nodes of a NodeList, a single Node or an array; [] otherwise.
function list(v) {
    if (v === null || v === undefined || typeof v !== "object") return []
    if (v.nodes !== undefined && v.count !== undefined) return v.nodes
    if (v.typeName !== undefined) return [v]
    if (typeof v.length === "number") return Array.prototype.slice.call(v).filter(x => x && x.typeName !== undefined)
    return []
}

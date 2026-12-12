// Generates library/lucide.json: every lucide icon name react-ui can load (lucide-react's
// dynamicIconImports keys, aliases included) → SVG path data on a 24×24 stroke grid. Run from
// conformance/: node scripts/gen-icons.mjs. Lucide is ISC licensed (see library/LUCIDE_LICENSE).
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const lucide = path.join(here, "../node_modules/@openuidev/react-ui/node_modules/lucide-react");
const version = JSON.parse(fs.readFileSync(path.join(lucide, "package.json"), "utf8")).version;
const dynamic = await import(pathToFileURL(path.join(lucide, "dist/esm/dynamicIconImports.js")).href);
const map = dynamic.default;

const num = (v) => Number(v ?? 0);
// A path's leading "m" is absolute in SVG, but joined after other subpaths it would be relative.
// Rewrite "m x y [pairs…]" as "M x y [l pairs…]": the pairs after a moveto are implicit linetos,
// relative after "m".
const NUM = /^[\s,]*([+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?)/;
function absoluteStart(d) {
  d = d.trim();
  if (d[0] !== "m") return d;
  let rest = d.slice(1);
  const x = rest.match(NUM); rest = rest.slice(x[0].length);
  const y = rest.match(NUM); rest = rest.slice(y[0].length);
  const more = rest.match(NUM);
  return `M${x[1]} ${y[1]}` + (more ? "l" + rest.trimStart() : rest);
}

function toPath([tag, a]) {
  switch (tag) {
    case "path": return absoluteStart(a.d);
    case "circle": {
      const cx = num(a.cx), cy = num(a.cy), r = num(a.r);
      return `M${cx - r} ${cy}a${r} ${r} 0 1 0 ${2 * r} 0a${r} ${r} 0 1 0 ${-2 * r} 0`;
    }
    case "ellipse": {
      const cx = num(a.cx), cy = num(a.cy), rx = num(a.rx), ry = num(a.ry);
      return `M${cx - rx} ${cy}a${rx} ${ry} 0 1 0 ${2 * rx} 0a${rx} ${ry} 0 1 0 ${-2 * rx} 0`;
    }
    case "rect": {
      const x = num(a.x), y = num(a.y), w = num(a.width), h = num(a.height);
      let rx = num(a.rx ?? a.ry), ry = num(a.ry ?? a.rx);
      rx = Math.min(rx, w / 2); ry = Math.min(ry, h / 2);
      if (!rx && !ry) return `M${x} ${y}h${w}v${h}h${-w}Z`;
      return `M${x + rx} ${y}h${w - 2 * rx}a${rx} ${ry} 0 0 1 ${rx} ${ry}v${h - 2 * ry}a${rx} ${ry} 0 0 1 ${-rx} ${ry}` +
        `h${-(w - 2 * rx)}a${rx} ${ry} 0 0 1 ${-rx} ${-ry}v${-(h - 2 * ry)}a${rx} ${ry} 0 0 1 ${rx} ${-ry}Z`;
    }
    case "line": return `M${num(a.x1)} ${num(a.y1)}L${num(a.x2)} ${num(a.y2)}`;
    case "polyline":
    case "polygon": {
      const pts = String(a.points).trim().split(/[\s,]+/).map(Number);
      let d = `M${pts[0]} ${pts[1]}`;
      for (let i = 2; i < pts.length; i += 2) d += `L${pts[i]} ${pts[i + 1]}`;
      return tag === "polygon" ? d + "Z" : d;
    }
    default: throw new Error(`unknown element ${tag}`);
  }
}

const icons = {};
const files = new Map();
for (const name of Object.keys(map).sort()) {
  // The thunk's source names the module file: () => import('./icons/x.js')
  const m = String(map[name]).match(/icons\/([\w-]+)\.js/);
  if (!m) throw new Error(`no module for ${name}`);
  if (!files.has(m[1])) {
    const src = fs.readFileSync(path.join(lucide, "dist/esm/icons", `${m[1]}.js`), "utf8");
    const lit = src.match(/const __iconNode = (\[[\s\S]*?\]);\n/);
    if (!lit) throw new Error(`no iconNode in ${m[1]}`);
    files.set(m[1], new Function(`return ${lit[1]}`)().map(toPath));
  }
  icons[name] = m[1];
}
// Store each drawing once; names point at it.
const drawings = {};
for (const [file, paths] of files) drawings[file] = paths;
const out = { version, icons, drawings };
fs.writeFileSync(path.join(here, "../../library/lucide.json"), JSON.stringify(out));
console.log(`lucide ${version}: ${Object.keys(icons).length} names, ${files.size} drawings`);

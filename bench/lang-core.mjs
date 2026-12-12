// The same measurement against the reference: @openuidev/lang-core's streaming parser, fed the
// same programs in the same 4-character chunks. Run from the repo root:
//   node --experimental-require-module bench/lang-core.mjs
import fs from "node:fs";
import { createRequire } from "node:module";
const require = createRequire(new URL("../conformance/package.json", import.meta.url));
const { createStreamingParser, createParser } = require("@openuidev/lang-core");

const lib = JSON.parse(fs.readFileSync(new URL("../library/openui.json", import.meta.url), "utf8"));

function largeReport(sections) {
  let s = "root = Stack([title";
  for (let i = 0; i < sections; ++i) s += `, sec${i}`;
  s += '])\ntitle = TextContent("Annual report", "large-heavy")\n';
  for (let i = 0; i < sections; ++i) {
    s += `sec${i} = Card([h${i}, t${i}, c${i}, tbl${i}])\n`;
    s += `h${i} = CardHeader("Section ${i}", "Details for region ${i}")\n`;
    s += `t${i} = TextContent("Revenue grew **${i % 17}%** this quarter, driven by enterprise renewals.")\n`;
    s += `c${i} = BarChart(["Q1", "Q2", "Q3", "Q4"], [Series("Revenue", [${(i % 7) + 1}, 4, 5, 7]), Series("Cost", [2, 3, 3, 4])])\n`;
    s += `tbl${i} = Table([Col("Metric", ["Users", "Churn", "NPS"]), Col("Value", [${1000 + i}, 2.1, 54])])\n`;
  }
  return s;
}
const programs = [
  ["card (4 statements)", 'root = Stack([card])\ncard = Card([CardHeader("Weather", "Lisbon"), TextContent("Sunny, 21°C"), tags])\ntags = TagBlock(["sun", "breeze"])\n'],
  ["dashboard (≈12 statements)", 'root = Stack([header, kpis, chart, table])\nheader = CardHeader("Q3 revenue review", "From the warehouse")\nkpis = OverviewCardBlock([k1, k2, k3])\nk1 = OverviewCardItem("rev", Text("text", "Revenue"), MetricIndicatorInline("$4.2M"))\nk2 = OverviewCardItem("ord", Text("text", "Orders"), MetricIndicatorInline("18,240"))\nk3 = OverviewCardItem("churn", Text("text", "Churn"), MetricIndicatorInline("2.1%"))\nchart = BarChart(["NA", "EU", "APAC"], [Series("2025", [1.2, 0.9, 0.7]), Series("2026", [1.4, 1.1, 1.2])])\ntable = Table([Col("Region", ["NA", "EU", "APAC"]), Col("Revenue", [1.4, 1.1, 1.2])])\n'],
  ["report (≈500 statements)", largeReport(100)],
];

const stat = (us) => {
  us.sort((a, b) => a - b);
  const total = us.reduce((a, b) => a + b, 0);
  return { meanUs: total / us.length, p99Us: us[Math.min(us.length - 1, Math.floor(us.length * 0.99))], maxUs: us[us.length - 1], totalMs: total / 1000 };
};
const out = [];
for (const [name, text] of programs) {
  const chunks = [];
  for (let i = 0; i < text.length; i += 4) chunks.push(text.slice(i, i + 4));
  let best = null;
  for (let r = 0; r < 3; ++r) {
    const p = createStreamingParser(lib.schema, lib.root);
    const times = [];
    for (const c of chunks) {
      const t0 = process.hrtime.bigint();
      p.push(c);
      times.push(Number(process.hrtime.bigint() - t0) / 1000);
    }
    const t0 = process.hrtime.bigint();
    p.getResult(true);
    times[times.length - 1] += Number(process.hrtime.bigint() - t0) / 1000;
    const s = stat(times);
    if (!best || s.totalMs < best.totalMs) best = s;
  }
  const b0 = process.hrtime.bigint();
  createParser(lib.schema, lib.root).parse(text);
  const batchUs = Number(process.hrtime.bigint() - b0) / 1000;
  out.push({ program: name, bytes: text.length, chunks: chunks.length, parser: best, batchUs });
}
if (process.argv.includes("--json")) console.log(JSON.stringify(out));
else for (const r of out)
  console.log(`${r.program.padEnd(28)} ${String(r.bytes).padStart(6)} ${String(r.chunks).padStart(6)} | parser mean ${r.parser.meanUs.toFixed(1)} p99 ${r.parser.p99Us.toFixed(1)} max ${r.parser.maxUs.toFixed(1)} µs | total ${r.parser.totalMs.toFixed(1)} ms | batch ${r.batchUs.toFixed(1)} µs`);

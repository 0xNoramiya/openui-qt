// Extracts OpenUI Lang programs from the OpenUI docs (```text / ```openui-lang / bare fences
// whose body starts with a statement) into corpus/docs/. Run once against a checkout:
//   node scripts/extract-docs-corpus.mjs <openui-repo>
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const repo = process.argv[2];
if (!repo) throw new Error("usage: extract-docs-corpus.mjs <openui-repo>");
const out = path.join(path.dirname(fileURLToPath(import.meta.url)), "..", "corpus", "docs");
fs.mkdirSync(out, { recursive: true });

const STATEMENT = /^\s*\$?[A-Za-z_]\w*\s*=(?!=)/;
const files = [];
(function walk(dir) {
  for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
    const p = path.join(dir, e.name);
    if (e.isDirectory()) walk(p);
    else if (/\.mdx?$/.test(e.name)) files.push(p);
  }
})(path.join(repo, "docs", "content"));
files.push(path.join(repo, "spec", "language.md"), path.join(repo, "spec", "overview.md"));

let n = 0;
const seen = new Set();
for (const file of files.sort()) {
  const text = fs.readFileSync(file, "utf8");
  const re = /^```([\w-]*)[^\n]*\n([\s\S]*?)^```/gm;
  let m;
  while ((m = re.exec(text))) {
    const [, lang, body] = m;
    if (!["", "text", "openui-lang", "openui"].includes(lang)) continue;
    const lines = body.split("\n").filter((l) => l.trim() && !/^\s*(\/\/|#)/.test(l));
    if (!lines.length || !STATEMENT.test(lines[0])) continue;
    // Prose blocks ("name = value" tables) are rare; require a call or a $var somewhere.
    if (!/[A-Z]\w*\(|\$\w+/.test(body)) continue;
    if (seen.has(body)) continue;
    seen.add(body);
    const rel = path.relative(repo, file).replace(/[\\/]/g, "__").replace(/\.mdx?$/, "");
    fs.writeFileSync(path.join(out, `${String(++n).padStart(3, "0")}-${rel}.oui`), body);
  }
}
console.log(`${n} programs → ${out}`);

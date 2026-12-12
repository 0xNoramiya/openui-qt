// openui-qt conformance harness. The oracle is @openuidev/lang-core (the reference
// implementation, pinned in package.json); the subject is openui_core through `openui-parse --jsonl`.
//
//   node --experimental-require-module run.mjs [--build DIR] [--cli PATH] [--quick]
//                                              [--out ../CONFORMANCE.md] [--readme ../README.md | --no-readme]
//
// Writes CONFORMANCE.md, and the headline between the conformance markers in README.md (not in
// --quick mode, whose numbers are smaller).
//
// Areas:
//   parse      one-shot ParseResult of every corpus program, compared as exact JSON
//   streaming  seeded random chunkings (code-point boundaries, mid-token, mid-string): every
//              intermediate ParseResult equals the oracle's, the final one equals the one-shot parse
//   edit       mergeStatements output for fixture patches and generated patches
//   prompt     the system prompt generated from react-ui's library spec (openui-prompt)
//   message    stored-message markers: parseMessage (batch and every streaming prefix),
//              parseResponseBundle (react-lang's, with Cloud scripts) and buildMessage
//   fixtures   the official spec/fixtures/1.0 cases (run natively by openui-fixtures)
// Known divergences live in divergences.json, each with the reason. Anything else fails.

import { spawn, spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import readline from "node:readline";
import { fileURLToPath } from "node:url";
import { buildMessage, createParser, createStreamingParser, generateSystemPrompt, mergeStatements, parseMessage } from "@openuidev/lang-core";

// react-lang does not export parseResponseBundle: evaluate its region of the shipped bundle.
const parseResponseBundle = (() => {
  const src = fs.readFileSync(path.join(path.dirname(fileURLToPath(import.meta.url)), "node_modules/@openuidev/react-lang/dist/index.mjs"), "utf8");
  const region = src.match(/\/\/#region src\/responseBundle\.ts\n([\s\S]*?)\/\/#endregion/);
  if (!region) throw new Error("responseBundle region not found in react-lang");
  return new Function("parseMessage$1", `${region[1]}\nreturn parseResponseBundle;`)(parseMessage);
})();

const here = path.dirname(fileURLToPath(import.meta.url));
const repo = path.join(here, "..");
const args = process.argv.slice(2);
const opt = (name, def) => {
  const i = args.indexOf(name);
  return i === -1 ? def : args[i + 1];
};
const QUICK = args.includes("--quick");
const BIN = path.resolve(repo, opt("--build", "build"));
const exe = (name) => {
  for (const p of [path.join(BIN, name), path.join(BIN, name + ".exe"), path.join(BIN, "Release", name + ".exe")])
    if (fs.existsSync(p)) return p;
  return null;
};
const CLI = opt("--cli", exe("cli/openui-parse") ?? path.join(BIN, "cli", "openui-parse"));
const FIXTURES_BIN = opt("--fixtures-bin", exe("core/tests/openui-fixtures"));
const PROMPT_BIN = opt("--prompt-bin", exe("cli/openui-prompt"));
const OUT = path.resolve(here, opt("--out", "../CONFORMANCE.md"));
const README = QUICK || args.includes("--no-readme") ? null : path.resolve(here, opt("--readme", "../README.md"));

// ─── Libraries ───

function loadLibrary(name, file, pick) {
  const data = JSON.parse(fs.readFileSync(file, "utf8"));
  const { schema, root } = pick(data);
  return { name, file, schema, root, data };
}
const LIBS = {
  fixtures: loadLibrary("fixtures", path.join(here, "fixtures/1.0/library.json"), (d) => d),
  openui: loadLibrary("openui", path.join(repo, "library/openui.json"), (d) => d),
  "openui-chat": loadLibrary("openui-chat", path.join(repo, "library/openui-chat.json"), (d) => d),
};

// ─── Corpus ───

/** mulberry32 */
function rng(seed) {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function listFiles(dir, re) {
  if (!fs.existsSync(dir)) return [];
  const out = [];
  (function walk(d) {
    for (const e of fs.readdirSync(d, { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name))) {
      const p = path.join(d, e.name);
      if (e.isDirectory()) walk(p);
      else if (re.test(e.name)) out.push(p);
    }
  })(dir);
  return out;
}

function buildCorpus() {
  const cases = [];
  const add = (group, id, lib, input) => cases.push({ group, id: `${group}/${id}`, lib, input });

  // Official fixtures: every program text they contain.
  const fx = path.join(here, "fixtures/1.0");
  for (const file of listFiles(fx, /^(input\.oui|patch\.oui|chunks\.json)$/)) {
    const rel = path.relative(fx, file).replace(/\\/g, "/");
    const text = file.endsWith(".json") ? JSON.parse(fs.readFileSync(file, "utf8")).join("") : fs.readFileSync(file, "utf8");
    add("fixtures", rel, "fixtures", text);
  }
  for (const file of listFiles(path.join(here, "corpus/docs"), /\.oui$/))
    add("docs", path.basename(file, ".oui"), "openui", fs.readFileSync(file, "utf8"));
  const edge = JSON.parse(fs.readFileSync(path.join(here, "corpus/edge.json"), "utf8"));
  for (const [name, text] of Object.entries(edge)) add("edge", name, "openui", text);
  for (const file of listFiles(path.join(repo, "examples/replay/streams"), /\.oui$/))
    add("recorded", path.basename(file, ".oui"), "openui", fs.readFileSync(file, "utf8"));

  // Malformed: seeded mutations of every well-formed program.
  const base = cases.filter((c) => c.group !== "fixtures" || c.id.endsWith("input.oui"));
  const SYMBOLS = ['"', "'", "(", ")", "[", "]", "{", "}", ",", "=", ":", "?", "$", "@", "#", "/", "\n", "\\", "`", " "];
  base.forEach((c, i) => {
    const cps = Array.from(c.input);
    if (cps.length < 4) return;
    const r = rng(1000 + i);
    const at = () => Math.floor(r() * cps.length);
    const muts = {
      truncate: () => cps.slice(0, at()).join(""),
      delete: () => {
        const j = at();
        return [...cps.slice(0, j), ...cps.slice(j + 1)].join("");
      },
      insert: () => {
        const j = at();
        return [...cps.slice(0, j), SYMBOLS[Math.floor(r() * SYMBOLS.length)], ...cps.slice(j)].join("");
      },
      swap: () => {
        const j = Math.min(at(), cps.length - 2);
        const x = [...cps];
        [x[j], x[j + 1]] = [x[j + 1], x[j]];
        return x.join("");
      },
    };
    for (const [kind, f] of Object.entries(muts)) add("malformed", `${c.id}~${kind}`, c.lib, f());
  });
  return cases;
}

/** Random chunking at code-point boundaries: sizes 1..max. */
function chunkify(text, seed, max = 24) {
  const cps = Array.from(text);
  const r = rng(seed);
  const out = [];
  for (let i = 0; i < cps.length; ) {
    const n = 1 + Math.floor(r() * max);
    out.push(cps.slice(i, i + n).join(""));
    i += n;
  }
  return out;
}

// ─── Oracle ───

const json = (v) => JSON.stringify(v);

function oracleParse(lib, input) {
  try {
    return json(createParser(lib.schema, lib.root).parse(input));
  } catch (e) {
    return `throws: ${e.message}`;
  }
}

function oracleStream(lib, chunks) {
  try {
    const p = createStreamingParser(lib.schema, lib.root);
    const trace = chunks.map((c) => json(p.push(c)));
    return { trace, result: json(p.getResult(true)) };
  } catch (e) {
    return { trace: [], result: `throws: ${e.message}` };
  }
}

// ─── Subject ───

class Cli {
  constructor(lib) {
    this.proc = spawn(CLI, ["--jsonl", "--library", lib.file, ...(lib.root ? ["--root", lib.root] : [])], {
      stdio: ["pipe", "pipe", "inherit"],
    });
    this.pending = [];
    readline.createInterface({ input: this.proc.stdout }).on("line", (line) => this.pending.shift()?.(line));
    this.proc.on("exit", (code) => {
      for (const p of this.pending.splice(0)) p(`{"error":"openui-parse exited with ${code}"}`);
    });
  }
  request(req) {
    return new Promise((resolve) => {
      this.pending.push((line) => resolve(line));
      this.proc.stdin.write(json(req) + "\n");
    });
  }
  close() {
    this.proc.stdin.end();
  }
}

/** Splits our response line into its JSON parts without re-serializing them. */
function field(line, key) {
  const obj = JSON.parse(line);
  // A result whose JSON is too long to print: lang-core's JSON.stringify throws on those.
  if (obj.error?.startsWith("result-too-large")) return "throws: Invalid string length";
  if (obj.error) return `error: ${obj.error}`;
  return obj[key] === undefined ? undefined : key === "merged" ? obj[key] : json(obj[key]);
}

// ─── Divergences ───

const DIVERGENCES = JSON.parse(fs.readFileSync(path.join(here, "divergences.json"), "utf8")).divergences;
function knownDivergence(area, id) {
  return DIVERGENCES.find((d) => d.area === area && new RegExp(d.match).test(id));
}

// ─── Diff helper ───

function firstDifference(a, b) {
  let i = 0;
  while (i < a.length && i < b.length && a[i] === b[i]) i++;
  const from = Math.max(0, i - 80);
  return `oracle …${a.slice(from, i + 120)}…\n      ours   …${b.slice(from, i + 120)}…`;
}

/**
 * The stream-vs-batch invariant holds for text that ends complete, and ignores meta.statementCount:
 * lang-core's streaming parser counts a redefined statement once per definition, its batch parser
 * once per name; and when the text ends inside an unclosed redefinition, the stream keeps the
 * completed definition (docs/SPEC_NOTES.md D11).
 */
function withoutCount(text) {
  try {
    const r = JSON.parse(text);
    if (r?.meta) r.meta.statementCount = 0;
    return JSON.stringify(r);
  } catch {
    return text;
  }
}

// ─── Areas ───

const results = { parse: [], streaming: [], edit: [], prompt: [], message: [], fixtures: [] };
/** Intermediate ParseResults (one after every chunk) found identical to the oracle's. */
let streamedIdentical = 0;
function record(area, id, ok, detail) {
  const known = ok ? null : knownDivergence(area, id);
  results[area].push({ id, status: ok ? "pass" : known ? "known" : "fail", detail, reason: known?.reason });
}

async function runParseAndStreaming(cases) {
  const clis = Object.fromEntries(Object.values(LIBS).map((l) => [l.name, new Cli(l)]));
  const seeds = QUICK ? [1] : [1, 2, 3];
  await Promise.all(
    cases.map(async (c, ci) => {
      const lib = LIBS[c.lib];
      const cli = clis[c.lib];
      // parse
      const want = oracleParse(lib, c.input);
      const got = field(await cli.request({ op: "parse", input: c.input }), "result");
      record("parse", c.id, want === got, want === got ? undefined : firstDifference(want, got));
      // streaming
      const chunkings = seeds.map((s) => ({ label: `seed ${s}`, chunks: chunkify(c.input, s * 7919 + ci) }));
      if (Array.from(c.input).length <= 400) chunkings.push({ label: "per code point", chunks: Array.from(c.input) });
      for (const { label, chunks } of chunkings) {
        const oracle = oracleStream(lib, chunks);
        const line = await cli.request({ op: "parse", chunks, trace: true });
        const ours = JSON.parse(line);
        const id = `${c.id} [${label}]`;
        if (ours.error) {
          record("streaming", id, false, ours.error);
          continue;
        }
        const trace = ours.trace.map(json);
        const final = json(ours.result);
        let detail;
        const bad = trace.findIndex((t, i) => t !== oracle.trace[i]);
        if (bad !== -1)
          detail = `after chunk ${bad + 1}/${chunks.length} ${json(chunks.slice(0, bad + 1).join("").slice(-40))}:\n      ${firstDifference(oracle.trace[bad], trace[bad])}`;
        else if (final !== oracle.result) detail = `final: ${firstDifference(oracle.result, final)}`;
        else if (!JSON.parse(got).meta?.incomplete && withoutCount(final) !== withoutCount(got))
          detail = `final streamed result differs from our one-shot parse`;
        record("streaming", id, !detail, detail);
        if (!detail) streamedIdentical += trace.length;
      }
    }),
  );
  for (const c of Object.values(clis)) c.close();
}

function makePatch(program, seed) {
  const r = rng(seed);
  const lines = program.split("\n").filter((l) => /^\s*\$?[A-Za-z_]\w*\s*=(?!=)/.test(l));
  if (!lines.length) return null;
  const pick = () => lines[Math.floor(r() * lines.length)];
  const out = [];
  const name = (l) => /^\s*(\$?\w+)/.exec(l)[1];
  const edited = pick();
  out.push(edited.replace(/"([^"\\]*)"/, '"$1 (edited)"'));
  if (r() < 0.5 && lines.length > 2) out.push(`${name(pick())} = null`);
  if (r() < 0.5) out.push(`extra${seed % 97} = TextContent("added")`);
  if (r() < 0.3) out.unshift("```openui-lang");
  if (out[0] === "```openui-lang") out.push("```");
  return out.join("\n");
}

async function runEdit(cases) {
  const cli = new Cli(LIBS.openui);
  const pairs = [];
  const fx = path.join(here, "fixtures/1.0");
  for (const file of listFiles(fx, /^patch\.oui$/)) {
    const dir = path.dirname(file);
    pairs.push({
      id: `fixtures/${path.relative(fx, dir).replace(/\\/g, "/")}`,
      existing: fs.readFileSync(path.join(dir, "input.oui"), "utf8"),
      patch: fs.readFileSync(file, "utf8"),
    });
  }
  cases
    .filter((c) => c.group === "docs" || c.group === "edge" || c.group === "recorded")
    .forEach((c, i) => {
      for (const s of QUICK ? [1] : [1, 2]) {
        const patch = makePatch(c.input, i * 31 + s);
        if (patch) pairs.push({ id: `${c.id} [patch ${s}]`, existing: c.input, patch });
      }
    });
  // Patches that arrive while the program is still streaming.
  cases
    .filter((c) => c.group === "docs")
    .forEach((c, i) => {
      const cps = Array.from(c.input);
      pairs.push({ id: `${c.id} [partial patch]`, existing: c.input, patch: cps.slice(0, Math.floor(cps.length * rng(i)())).join("") });
    });
  await Promise.all(
    pairs.map(async (p) => {
      let want;
      try {
        want = mergeStatements(p.existing, p.patch);
      } catch (e) {
        want = `throws: ${e.message}`;
      }
      const got = field(await cli.request({ op: "merge", existing: p.existing, patch: p.patch }), "merged");
      record("edit", p.id, want === got, want === got ? undefined : firstDifference(json(want), json(got)));
    }),
  );
  cli.close();
}

function runPrompt() {
  if (!PROMPT_BIN) {
    results.prompt.push({ id: "openui-prompt", status: "fail", detail: "openui-prompt binary not built" });
    return;
  }
  for (const lib of [LIBS.openui, LIBS["openui-chat"]]) {
    const variants = [
      { id: `${lib.name}: library.prompt(promptOptions)`, args: [], want: lib.data.prompt },
      { id: `${lib.name}: library.prompt()`, args: ["--no-options"], want: lib.data.promptNoOptions },
      ...(lib.data.promptVariants ?? []).map((v) => ({ id: `${lib.name}: ${v.label}`, args: ["--options", JSON.stringify(v.options)], want: v.prompt })),
    ].filter((v) => v.want !== undefined);
    for (const v of variants) {
      const r = spawnSync(PROMPT_BIN, ["--library", lib.file, ...v.args], { encoding: "utf8", maxBuffer: 1 << 26 });
      const got = r.status === 0 ? r.stdout : `exit ${r.status}: ${r.stderr}`;
      record("prompt", v.id, got === v.want, got === v.want ? undefined : firstDifference(v.want, got));
    }
  }
  // OpenUI Cloud mode: generateSystemPrompt({ cloud: true, library?, promptOptions?, instructions? })
  const cloudCases = [
    { id: "cloud: built-in library", args: [], spec: {} },
    { id: "cloud: built-in library + instructions", args: ["--instructions", "Answer in French."], spec: { instructions: "Answer in French." } },
    { id: "cloud: options without a library (throws)", args: ["--options", '{"preamble":"x"}'], spec: { promptOptions: { preamble: "x" } } },
    { id: "cloud: openui library", args: ["--library", LIBS.openui.file], spec: { library: LIBS.openui.data.spec } },
    { id: "cloud: chat library + options + instructions",
      args: ["--library", LIBS["openui-chat"].file, "--options", '{"additionalRules":["Be brief"],"toolCalls":true,"examples":[]}', "--instructions", "Hi"],
      spec: { library: LIBS["openui-chat"].data.spec, promptOptions: { additionalRules: ["Be brief"], toolCalls: true, examples: [] }, instructions: "Hi" } },
    { id: "cloud: invalid library (throws)", args: ["--library", path.join(here, "prompt-invalid-library.json")],
      spec: { library: JSON.parse(fs.readFileSync(path.join(here, "prompt-invalid-library.json"), "utf8")).spec } },
  ]
  for (const c of cloudCases) {
    let want
    try {
      want = generateSystemPrompt({ cloud: true, ...c.spec })
    } catch (e) {
      want = `throws: ${e.message}`
    }
    const res = spawnSync(PROMPT_BIN, ["--cloud", ...c.args], { encoding: "utf8", maxBuffer: 1 << 26 })
    const got = res.status === 0 ? res.stdout : `exit ${res.status}: ${res.stderr}`
    record("prompt", c.id, got === want, got === want ? undefined : firstDifference(want, got))
  }
  for (const r of JSON.parse(fs.readFileSync(path.join(here, "prompt-specs.json"), "utf8"))) {
    const res = spawnSync(PROMPT_BIN, ["--raw-spec", JSON.stringify(r.spec)], { encoding: "utf8" });
    const got = res.status === 0 ? res.stdout : `exit ${res.status}: ${res.stderr}`;
    record("prompt", `generatePrompt: ${r.label}`, got === r.prompt, got === r.prompt ? undefined : firstDifference(r.prompt, got));
  }
}

function runFixtures() {
  if (!FIXTURES_BIN) {
    results.fixtures.push({ id: "openui-fixtures", status: "fail", detail: "openui-fixtures binary not built" });
    return;
  }
  const report = path.join(here, ".fixtures-report.json");
  spawnSync(FIXTURES_BIN, [path.join(here, "fixtures/1.0"), "--report", report], { encoding: "utf8" });
  const data = JSON.parse(fs.readFileSync(report, "utf8"));
  fs.rmSync(report);
  for (const [id, r] of Object.entries(data)) record("fixtures", id, r.status === "pass", r.diffs?.join("\n      "));
}


// ─── Stored messages ───

function messageCorpus(programs) {
  const P = programs.slice(0, 6);
  const out = [];
  const add = (id, text) => out.push({ id, text });
  const ctxs = [undefined, { a: 1, s: "x" }, "plain text context", [1, 2], null];
  const attrs = [undefined, { library: "openui" }, { name: "Sales dashboard", "k&y": "a=b c+d/é!'()~*" }, { empty: "" }];
  P.forEach((prog, i) => {
    add(`plain ${i}`, prog);
    ctxs.forEach((context, j) =>
      attrs.forEach((attributes, k) =>
        [false, true].forEach((end) =>
          add(`built ${i}/${j}/${k}/${end}`, buildMessage({ content: prog, context, attributes, end })),
        ),
      ),
    );
  });
  const prog = P[0] ?? 'root = Stack([])';
  // Regenerated responses: a content line right after cut-off text, possibly mid-line.
  add("retry mid-line", `]]>openui:content\n${prog.slice(0, 20)}]]>openui:content?library=x\n${prog}\n]]>openui:end`);
  add("retry after end", `]]>openui:content\nold = 1\n]]>openui:end\n]]>openui:content\n${prog}`);
  add("end before content", `]]>openui:end\n]]>openui:content\n${prog}`);
  add("context before content", `]]>openui:context\n{"x":1}\n]]>openui:content\n${prog}`);
  add("crlf", `]]>openui:content?a=1\r\n${prog.replace(/\n/g, "\r\n")}\r\n]]>openui:context\r\n{"b":2}\r\n]]>openui:end\r\n`);
  add("end then newline", `]]>openui:content\n${prog}\n]]>openui:end\n`);
  add("end then text", `]]>openui:content\n${prog}\n]]>openui:end\ntrailing`);
  add("unknown marker", `]]>openui:content\n${prog}\n]]>openui:mystery?x=1\nbody\n]]>openui:end`);
  add("not a marker", `]]>openui:Content\n${prog}\n]]>openui:\n]]>openui:content1`);
  add("marker in string", `root = Text("]]>openui:end")\n]]>openui:content\nroot = Text("]]>openui:content")`);
  add("bad attributes", `]]>openui:content?%E0%A4%A=1&b=%ZZ&=x&c&d=1=2&e=%F0%9F%98%80\n${prog}`);
  add("context not json", `]]>openui:content\n${prog}\n]]>openui:context\n{"half": `);
  // OpenUI Cloud scripts sections.
  const scripts = JSON.stringify([{ name: "sales_total", code: "async ({ tools }) => 1" }, { name: "a_first", code: "() => 2" }]);
  add("scripts", `]]>openui:content?name=Report\n${prog}\n]]>openui:scripts {"count":2}\n${scripts}\n]]>openui:end`);
  add("scripts no end", `]]>openui:content\n${prog}\n]]>openui:scripts {"count":2}\n${scripts}`);
  add("scripts bad count", `]]>openui:content\n${prog}\n]]>openui:scripts {"count":3}\n${scripts}\n]]>openui:end`);
  add("scripts dup", `]]>openui:content\n${prog}\n]]>openui:scripts {"count":2}\n[{"name":"a","code":""},{"name":"a","code":""}]\n]]>openui:end`);
  add("scripts bare", `]]>openui:content\n${prog}\n]]>openui:scripts\n${scripts}\n]]>openui:end`);
  add("scripts unframed", `${prog}\n]]>openui:scripts {"count":0}\n[]`);
  add("scripts first", `]]>openui:scripts {"count":0}\n[]\n${prog}`);
  add("scripts in comment", `]]>openui:content\n# ]]>openui:scripts {"count":0}\n${prog}`);
  add("scripts then marker", `]]>openui:content\n${prog}\n]]>openui:scripts {"count":1}\n[{"name":"x","code":"1"}]\n]]>openui:context\n{"c":1}\n]]>openui:end`);
  add("empty", "");
  add("only marker", "]]>openui:content");
  add("prefix only", "]]>openui:con");
  return out;
}

async function runMessage(corpus) {
  const cli = new Cli(LIBS.openui);
  const cases = messageCorpus(corpus.filter((c) => c.group === "docs").map((c) => c.input));
  const checks = [];
  const bundleOf = (text, streaming) => {
    const b = parseResponseBundle(text, streaming);
    return { ...b, scripts: [...b.scripts].sort() };
  };
  for (const c of cases) {
    const cps = Array.from(c.text);
    // Every prefix while streaming (bounded on long texts), then the whole text both ways.
    const step = QUICK ? Math.max(1, Math.ceil(cps.length / 60)) : Math.max(1, Math.ceil(cps.length / 400));
    const prefixes = [];
    for (let n = 0; n <= cps.length; n += step) prefixes.push(n);
    if (prefixes[prefixes.length - 1] !== cps.length) prefixes.push(cps.length);
    for (const n of prefixes) {
      const text = cps.slice(0, n).join("");
      checks.push({ id: `${c.id} @${n}/${cps.length} streaming`, text, streaming: true });
    }
    checks.push({ id: `${c.id} complete`, text: c.text, streaming: false });
  }
  await Promise.all(
    checks.map(async (k) => {
      const wantM = json(parseMessage(k.text, { streaming: k.streaming }));
      const gotM = field(await cli.request({ op: "message", raw: k.text, streaming: k.streaming }), "message");
      let wantB;
      try {
        wantB = json(bundleOf(k.text, k.streaming));
      } catch (e) {
        wantB = `throws: ${e.message}`;
      }
      const gotB = field(await cli.request({ op: "bundle", response: k.text, streaming: k.streaming }), "bundle");
      const ok = wantM === gotM && wantB === gotB;
      record("message", k.id, ok, ok ? undefined : wantM !== gotM ? firstDifference(wantM, gotM) : firstDifference(wantB, gotB));
    }),
  );
  // buildMessage
  const builds = [];
  for (const content of ["root = Stack([])", "", "a\nb"])
    for (const context of [undefined, null, "text", { k: [1, "é"] }])
      for (const attributes of [undefined, {}, { name: "Q3 report", "x y": "1+1=2 & ~(ok)!'*" }])
        for (const end of [false, true]) builds.push({ content, context, attributes, end });
  await Promise.all(
    builds.map(async (b, i) => {
      const want = buildMessage(b);
      const got = field(await cli.request({ op: "build", ...b }), "built");
      record("message", `buildMessage #${i}`, json(want) === got, json(want) === got ? undefined : firstDifference(json(want), got));
    }),
  );
  cli.close();
}

// ─── Report ───

function pct(n, d) {
  return d ? `${((100 * n) / d).toFixed(1)}%` : "n/a";
}

const num = (n) => n.toLocaleString("en-US");

function writeReport(corpus) {
  const versions = Object.fromEntries(
    ["@openuidev/lang-core", "@openuidev/react-ui"].map((n) => [
      n,
      JSON.parse(fs.readFileSync(path.join(here, "node_modules", n, "package.json"), "utf8")).version,
    ]),
  );
  const coreVersion = versions["@openuidev/lang-core"];
  // The language itself: what the headline counts.
  const LANGUAGE = [
    ["fixtures", "Official conformance fixtures (spec/fixtures/1.0)"],
    ["parse", "One-shot parse, exact ParseResult JSON"],
    ["streaming", "Streaming: chunked streams, every intermediate result + final"],
    ["edit", "Edit mode (mergeStatements)"],
    ["prompt", "System prompt generation"],
  ];
  // The message protocol around it: stored-message markers and Cloud bundles. Reported apart.
  const PROTOCOL = [["message", "Stored messages and Cloud bundles (parseMessage, parseResponseBundle, buildMessage)"]];
  const tally = (areas) => {
    let total = 0;
    let passed = 0;
    let open = 0;
    const rows = areas.map(([k, label]) => {
      const rs = results[k];
      const p = rs.filter((r) => r.status === "pass").length;
      const kn = rs.filter((r) => r.status === "known").length;
      total += rs.length;
      passed += p;
      open += rs.length - p;
      return `| ${label} | ${num(rs.length)} | ${num(p)} | ${kn} | ${rs.length - p - kn} | **${pct(p, rs.length)}** |`;
    });
    return { total, passed, open, rows };
  };
  const language = tally(LANGUAGE);
  const protocol = tally(PROTOCOL);
  const fx = results.fixtures;
  const fxPass = fx.filter((r) => r.status === "pass").length;
  const fxInteractions = fx.filter((r) => r.id.includes("#interactions")).length;
  const headline =
    language.open === 0
      ? `**${fxPass}/${fx.length} official spec fixture checks and ${num(streamedIdentical)} streaming intermediate results, identical to \`@openuidev/lang-core\` ${coreVersion}.**`
      : `**${fxPass}/${fx.length} official spec fixture checks; ${num(language.passed)} of ${num(language.total)} language checks identical to \`@openuidev/lang-core\` ${coreVersion}.**`;
  const table = ["| Area | Checks | Pass | Known divergence | Fail | Rate |", "| --- | ---: | ---: | ---: | ---: | ---: |"];
  const groups = {};
  for (const c of corpus) groups[c.group] = (groups[c.group] ?? 0) + 1;
  const lines = [
    "# Conformance",
    "",
    headline,
    "",
    `Oracle: \`@openuidev/lang-core\` ${coreVersion} (library specs from \`@openuidev/react-ui\` ${versions["@openuidev/react-ui"]}).`,
    `Generated by \`conformance/run.mjs\`${QUICK ? " (quick mode)" : ""}. Do not edit by hand.`,
    "",
    "## The language",
    "",
    `${num(language.passed)} of ${num(language.total)} checks agree exactly (${pct(language.passed, language.total)}). ` +
      `The ${fx.length} fixture checks are the ${fx.length - fxInteractions} cases in \`spec/fixtures/1.0\`, ` +
      `plus ${fxInteractions} that also replay the case's interactions (events, state, tool calls). ` +
      `The ${num(results.streaming.length)} streaming checks are chunked streams; each compares every intermediate ` +
      `\`ParseResult\` (one after every chunk) and the final one: ${num(streamedIdentical)} intermediate results in all.`,
    "",
    ...table,
    ...language.rows,
    "",
    `Corpus: ${Object.entries(groups).map(([g, n]) => `${n} ${g}`).join(", ")} programs. ` +
      "`malformed` are seeded mutations (truncation, deletion, insertion, swap) of the others. " +
      "Streaming runs each program through 3 seeded random chunkings (1 to 24 code points, so chunks split tokens, strings and escapes) " +
      "plus one code point at a time for programs up to 400 code points.",
    "",
    "## The message protocol",
    "",
    "Stored assistant messages wrap a program in markers, and OpenUI Cloud bundles add scripts. These checks " +
      "cover that envelope, not the language, so the headline leaves them out. They are many because " +
      "every streaming prefix of every message is checked.",
    "",
    `${num(protocol.passed)} of ${num(protocol.total)} checks agree exactly (${pct(protocol.passed, protocol.total)}).`,
    "",
    ...table,
    ...protocol.rows,
    "",
  ];
  const known = Object.values(results).flat().filter((r) => r.status === "known");
  lines.push("## Known divergences", "");
  if (!known.length) lines.push("None.", "");
  else {
    const byReason = {};
    for (const r of known) (byReason[r.reason] ??= []).push(r.id);
    for (const [reason, ids] of Object.entries(byReason)) {
      lines.push(`- ${reason}`, `  (${ids.length} check${ids.length === 1 ? "" : "s"}: ${ids.slice(0, 5).map((i) => `\`${i}\``).join(", ")}${ids.length > 5 ? ", …" : ""})`);
    }
    lines.push("");
  }
  const failed = Object.entries(results).flatMap(([a, rs]) => rs.filter((r) => r.status === "fail").map((r) => ({ a, ...r })));
  lines.push("## Failures", "");
  if (!failed.length) lines.push("None.", "");
  else
    for (const f of failed.slice(0, 200))
      lines.push(`- **${f.a}** \`${f.id}\``, "  ```", `      ${f.detail ?? ""}`.replace(/```/g, "ˋˋˋ"), "  ```");
  fs.writeFileSync(OUT, lines.join("\n") + "\n");
  if (README) writeReadmeHeadline(headline);
  return { language, protocol, failed: failed.length };
}

/** Replaces the README's generated headline (between the conformance markers). */
function writeReadmeHeadline(headline) {
  const begin = "<!-- conformance:begin (generated by conformance/run.mjs) -->";
  const end = "<!-- conformance:end -->";
  const text = fs.readFileSync(README, "utf8");
  const a = text.indexOf(begin);
  const b = text.indexOf(end);
  if (a === -1 || b < a) throw new Error(`${README}: conformance markers not found`);
  const block = [begin, `${headline} [Report](CONFORMANCE.md).`, end].join("\n");
  fs.writeFileSync(README, text.slice(0, a) + block + text.slice(b + end.length));
}

// ─── Main ───

if (!fs.existsSync(CLI)) {
  console.error(`openui-parse not found at ${CLI}; build first or pass --cli`);
  process.exit(2);
}
const corpus = buildCorpus();
const t0 = Date.now();
runFixtures();
await runParseAndStreaming(corpus);
await runEdit(corpus);
runPrompt();
await runMessage(corpus);
const { language, protocol, failed } = writeReport(corpus);
for (const [area, rs] of Object.entries(results)) {
  const p = rs.filter((r) => r.status === "pass").length;
  console.log(`${area.padEnd(10)} ${p}/${rs.length}`);
}
console.log(`language ${language.passed}/${language.total} (${pct(language.passed, language.total)}), ${streamedIdentical} streaming intermediates identical`);
console.log(`protocol ${protocol.passed}/${protocol.total} (${pct(protocol.passed, protocol.total)})`);
console.log(`${failed} failing, ${((Date.now() - t0) / 1000).toFixed(1)}s → ${path.relative(process.cwd(), OUT)}`);
process.exit(failed ? 1 : 0);

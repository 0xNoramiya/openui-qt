#!/usr/bin/env node
// SPDX-License-Identifier: MIT
// Frame-exact capture of the browser half: index.html?capture in headless Chromium, one frame at a
// time on the same virtual clock as `openui-replay --capture`. See README.md.
//
//   node capture.mjs --out DIR [--fps 60] [--speed 1] [--width 600] [--height 900] [--scale 2]
//                    [--stream examples/streams/recorded.jsonl] [--hold 1.5] [--expect QT_DIR/capture.json]
//
// Writes DIR/frame-NNNNN.png and DIR/capture.json. --expect fails unless the chunks land on the
// same frames as in that capture.
import { createServer } from "node:http";
import { mkdir, readFile, readdir, rm, writeFile } from "node:fs/promises";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";
import { chromium } from "playwright";

const here = path.dirname(fileURLToPath(import.meta.url));
const repo = path.resolve(here, "../..");
const { values: o } = parseArgs({
  options: {
    out: { type: "string" },
    fps: { type: "string", default: "60" },
    speed: { type: "string", default: "1" },
    width: { type: "string", default: "600" },
    height: { type: "string", default: "900" },
    scale: { type: "string", default: "1" },
    stream: { type: "string", default: "examples/streams/recorded.jsonl" },
    hold: { type: "string", default: "1.5" },
    expect: { type: "string" },
  },
});
const fail = (message) => {
  console.error(`capture.mjs: ${message}`);
  process.exit(1);
};
if (!o.out) fail("--out DIR is required");
const fps = Number(o.fps);
const speed = Number(o.speed);
const width = Number(o.width);
const height = Number(o.height);
const scale = Number(o.scale);
const hold = Number(o.hold);
if (!(fps >= 1 && fps <= 240)) fail("--fps must be 1 to 240");
for (const [name, v] of Object.entries({ speed, width, height, scale })) if (!(v > 0)) fail(`--${name} must be positive`);
if (!(hold >= 0)) fail("--hold is seconds");
const streamFile = path.resolve(repo, o.stream);
if (!streamFile.startsWith(repo + path.sep)) fail("--stream must be inside the repository");

// The page fetches the stream, so serve the repository over HTTP.
const types = { ".html": "text/html", ".js": "text/javascript", ".mjs": "text/javascript", ".json": "application/json" };
const server = createServer(async (req, res) => {
  const pathname = decodeURIComponent(new URL(req.url, "http://x").pathname);
  const target = path.resolve(repo, "." + pathname, pathname.endsWith("/") ? "index.html" : "");
  if (target !== repo && !target.startsWith(repo + path.sep)) return res.writeHead(403).end();
  try {
    const body = await readFile(target);
    res.writeHead(200, { "content-type": types[path.extname(target)] ?? "text/plain; charset=utf-8" }).end(body);
  } catch {
    res.writeHead(404).end();
  }
});
await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
const base = `http://127.0.0.1:${server.address().port}`;

const out = path.resolve(o.out);
await mkdir(out, { recursive: true });
for (const f of await readdir(out)) if (/^frame-\d+\.png$/.test(f)) await rm(path.join(out, f));

// One rasterizer thread, whole tiles, grayscale text antialiasing: subpixel (LCD) text depends on
// whether a layer happened to be composited when the frame was drawn, so it is turned off.
const browser = await chromium.launch({
  args: ["--disable-lcd-text", "--disable-partial-raster", "--num-raster-threads=1", "--force-color-profile=srgb"],
});
const pageErrors = [];
try {
  const page = await browser.newPage({ viewport: { width, height }, deviceScaleFactor: scale });
  page.on("pageerror", (e) => pageErrors.push(e.message));
  page.on("console", (m) => m.type() === "error" && pageErrors.push(m.text()));
  const stream = "/" + path.relative(repo, streamFile).split(path.sep).join("/");
  const query = new URLSearchParams({ capture: "", fps: String(fps), speed: String(speed), stream });
  await page.goto(`${base}/demo/side-by-side/?${query}`);
  await page.waitForFunction(() => typeof window.__captureReady === "function", null, { timeout: 60000 }).catch(() =>
    fail(`the page did not load its capture mode${pageErrors.length ? ":\n  " + pageErrors.join("\n  ") : ""}`),
  );
  const chunks = await page.evaluate(async () => (await window.__captureReady()).chunks);

  const holdFrames = Math.ceil(hold * fps);
  const chunkFrames = [];
  let streamEndFrame = -1;
  let frame = 0;
  for (;; ++frame) {
    if (frame / fps > 600) fail("the capture ran past ten minutes");
    const state = await page.evaluate((f) => window.__capture.seek(f), frame);
    while (chunkFrames.length < state.chunk) chunkFrames.push(frame);
    if (streamEndFrame < 0 && !state.playing) streamEndFrame = frame;
    await page.screenshot({ path: path.join(out, `frame-${String(frame).padStart(5, "0")}.png`) });
    if (streamEndFrame >= 0 && frame >= streamEndFrame + holdFrames) break;
  }

  const capture = {
    fps,
    frames: frame + 1,
    width: Math.round(width * scale),
    height: Math.round(height * scale),
    devicePixelRatio: scale,
    stream: path.basename(streamFile),
    speed,
    chunks,
    chunkFrames,
    streamEndFrame,
    holdFrames,
    renderer: "@openuidev/browser-bundle 0.2.4 (react-lang + react-ui), openuiChatLibrary",
    pageErrors,
  };
  await writeFile(path.join(out, "capture.json"), JSON.stringify(capture, null, 2) + "\n");
  console.log(`capture.mjs: captured ${capture.frames} frames at ${fps} fps to ${out}`);

  if (o.expect) {
    const qt = JSON.parse(await readFile(o.expect, "utf8"));
    for (const key of ["fps", "chunks", "streamEndFrame", "holdFrames", "frames"])
      if (qt[key] !== capture[key]) fail(`${key} is ${capture[key]} here and ${qt[key]} in ${o.expect}`);
    if (JSON.stringify(qt.chunkFrames) !== JSON.stringify(chunkFrames))
      fail(`the chunks land on other frames than in ${o.expect}`);
    console.log(`capture.mjs: every chunk lands on the same frame as in ${o.expect}`);
  }
  if (pageErrors.length) fail(`the page logged errors:\n  ${pageErrors.join("\n  ")}`);
} finally {
  await browser.close();
  server.close();
}

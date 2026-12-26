#!/usr/bin/env node
// coach-switch-v1: makes the one file a player downloads when they switch the AI coach on, from coach/ in this repo.
//   app/build/coach-package/openVaim-coach.bin      upload this to the release, next to openVaim-Setup.exe
//   app/build/coach-package/coach-package.json      goes into the app: name, size and SHA-256 of that file
// Neither the setup nor the app contains Coach itself. Runs in `npm run build` (prebuild), or alone with
// `npm run coach`; not built again while coach/ stays the same. A copy without these two files has no AI coach.
//   COACH_PLATFORM=win32-x64  builds for another system than this one
import fs from "node:fs";
import path from "node:path";
import crypto from "node:crypto";
import { createRequire } from "node:module";
import { execFileSync } from "node:child_process";
import { fileURLToPath } from "node:url";

const { pack } = createRequire(import.meta.url)("../app/coach-package.js");
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), ".."), src = path.join(root, "coach");
const out = path.join(root, "app", "build", "coach-package"), FILE = "openVaim-coach.bin";
const platform = process.env.COACH_PLATFORM || `${process.platform}-${process.arch}`;
const NEEDED = ["main.cjs", "host.cjs", "worker.mjs", "mcp.mjs", "adapter.js", "pov.js", "viewer.js", "preload.cjs", `node_modules/@duckdb/node-bindings-${platform}/duckdb.node`];
const SKIP = /(^|\/)(node_modules|dist|test|smoke|apps\/coach\/embed)$/; // built, or not part of the download

function walk(dir, skip = /^$/, at = "") {
  return fs.readdirSync(path.join(dir, at), { withFileTypes: true }).flatMap((e) => {
    const rel = at + e.name;
    return skip.test(rel) ? [] : e.isDirectory() ? walk(dir, skip, rel + "/") : [rel];
  }).sort();
}
const sha256 = (data) => crypto.createHash("sha256").update(data).digest("hex");
const run = (...args) => execFileSync("npx", ["--yes", ...args], { cwd: src, stdio: "inherit", shell: process.platform === "win32", env: { ...process.env, COACH_PLATFORM: platform } });

// Line endings differ between checkouts; they do not change what is built.
const source = sha256([platform, sha256(fs.readFileSync(fileURLToPath(import.meta.url), "utf8").replaceAll("\r\n", "\n")),
  ...walk(src, SKIP).map((f) => f + sha256(fs.readFileSync(path.join(src, f), "latin1").replaceAll("\r\n", "\n")))].join("\n"));
let now = {};
try { now = JSON.parse(fs.readFileSync(path.join(out, "coach-package.json"), "utf8")); } catch {}
if (now.source === source && fs.existsSync(path.join(out, FILE)) && fs.statSync(path.join(out, FILE)).size === now.size) {
  console.log("The AI coach is built already.");
} else {
  const { packageManager } = JSON.parse(fs.readFileSync(path.join(src, "package.json"), "utf8")); // pnpm@x.y.z
  run(packageManager, "install", "--frozen-lockfile");
  run(packageManager, "run", "build");
  const made = path.join(src, "apps", "coach", "embed"), files = walk(made);
  const missing = NEEDED.filter((f) => !files.includes(f));
  if (missing.length) throw new Error("The AI coach was not built completely: " + missing.join(", "));
  const data = pack(files.map((f) => [f, fs.readFileSync(path.join(made, f))]));
  fs.mkdirSync(out, { recursive: true });
  fs.rmSync(path.join(out, "coach-package.json"), { force: true });
  fs.writeFileSync(path.join(out, FILE), data);
  fs.writeFileSync(path.join(out, "coach-package.json"), JSON.stringify({ format: 1, file: FILE, platform, size: data.length, sha256: sha256(data), source }));
  console.log(`Built the AI coach for ${platform}: ${(data.length / 1e6).toFixed(1)} MB in ${out}`);
}

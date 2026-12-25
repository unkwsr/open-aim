#!/usr/bin/env node
// signed-release-v1: GitHub's build machine has the repository, but not the ~16 GB of engine packs. Those were
// already published, so this takes their list from a manifest instead of from disk:
//   1. writes app/content-list.json (what the installed game downloads on first start)
//   2. stops when a game file in the repository differs from the published one (it needs a content upload first)
//   3. downloads the few files the setup itself needs that are not in git (*.terrain.bin under base/)
// Usage: node scripts/ci-content.mjs --manifest path/to/manifest.json [--previous path/to/last-release-manifest.json]
// The manifest is a release's openVaim-manifest.json, or openVaim-content.json made by
// `build-update-pack.mjs --content-only`. That second one has no base/ files, so step 3 reads --previous.
import fs from "node:fs";
import path from "node:path";
import crypto from "node:crypto";
import zlib from "node:zlib";
import { execFileSync } from "node:child_process";
import { fileURLToPath } from "node:url";
import { CONTENT, isContentPath } from "./content-roots.mjs";
import { writeContentList } from "./content-groups.mjs";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const option = (name) => { const i = process.argv.indexOf(name); return i < 0 ? "" : process.argv[i + 1] || ""; };
if (!option("--manifest")) throw new Error("--manifest is required");
const readManifest = (file) => JSON.parse(fs.readFileSync(file, "utf8"));
const manifest = readManifest(option("--manifest"));
const previous = option("--previous") ? readManifest(option("--previous")) : manifest;
// A folder that was still inside the setup when the content list was made is taken from the last release.
const listed = (to) => manifest.files.some(f => f.path.startsWith(to + "/"));
for (const { to } of CONTENT) if (!listed(to)) manifest.files.push(...previous.files.filter(f => f.path.startsWith(to + "/")));
const byPath = new Map(manifest.files.map(f => [f.path, f]));
const sha256 = (data) => crypto.createHash("sha256").update(data).digest("hex");

async function published(f) {
  const url = `https://github.com/unkwsr/open-aim/releases/download/${f.tag}/openVaim-pack-${f.part}.bin`;
  const response = await fetch(url, { headers: { Range: `bytes=${f.offset}-${f.offset + f.length - 1}` } });
  if (response.status !== 206) throw new Error(`${f.path}: GitHub answered ${response.status}`);
  const raw = Buffer.from(await response.arrayBuffer());
  const data = f.gz ? zlib.gunzipSync(raw) : raw;
  if (data.length !== f.size || sha256(data) !== f.sha256) throw new Error(`${f.path}: the download did not pass its check`);
  return data;
}

const content = manifest.files.filter(f => isContentPath(f.path));
for (const { to } of CONTENT) {
  if (!content.some(f => f.path.startsWith(to + "/"))) throw new Error(`The manifest has no files for ${to}`);
}

const tracked = execFileSync("git", ["-C", root, "ls-files", "-z", "app/site/aim-maps", "app/site/aim-viewmodel", "app/site/media", "base/aim-maps"], { maxBuffer: 1 << 26 })
  .toString("utf8").split("\0").filter(f => f && path.posix.basename(f) !== "source.json");
const changed = [];
for (const file of tracked) {
  const data = fs.readFileSync(path.join(root, file));
  const want = byPath.get(file.replace(/^app\//, ""));
  if (want && [want.sha256, want.from].includes(sha256(data))) continue; // from: a new file, published only as a smaller copy
  // Text files may have been published with other (or mixed) line endings, which is not a change.
  if (want && !data.includes(0)) {
    const lf = data.toString("latin1").replaceAll("\r\n", "\n");
    if ([lf, lf.replaceAll("\n", "\r\n")].some(text => sha256(Buffer.from(text, "latin1")) === want.sha256)) continue;
    if ((await published(want)).toString("latin1").replaceAll("\r\n", "\n") === lf) continue;
  }
  changed.push(file);
}
if (changed.length) {
  throw new Error(`${changed.length} game file(s) are new or changed since the published content:\n  ${changed.slice(0, 20).join("\n  ")}\n` +
    "Upload the new content first: docs/release-updates.md, \"When game files changed\".");
}
writeContentList(content.map(f => f.small ? [f.path, f.small.size, f.size] : [f.path, f.size]));
console.log(`${tracked.length} repository files match the published ones.`);

for (const f of previous.files) {
  if (!f.path.startsWith("base/") || isContentPath(f.path) || !f.path.endsWith(".terrain.bin")) continue;
  const data = await published(f);
  const target = path.join(root, ...f.path.split("/"));
  fs.mkdirSync(path.dirname(target), { recursive: true });
  fs.writeFileSync(target, data);
  console.log(`Downloaded ${f.path}`);
}

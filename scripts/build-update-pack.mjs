#!/usr/bin/env node
// patch-updater-v1: builds the two extra release assets the in-app patch updater uses.
//
//   openVaim-manifest.json   every file under resources/ with size + sha256, and where its bytes live
//   openVaim-pack[-N].bin    only the files that are new in this release (gzip'd when that helps)
//
// A file that did not change keeps pointing at the pack of the older release that first shipped it, so a
// release only uploads what changed. The game downloads just the byte ranges of the files it is missing.
//
// Usage (after `npm run build` in app/):
//   node scripts/build-update-pack.mjs --version 1.5.1 [--prev latest | --prev path/to/old-manifest.json | --prev none]
//        [--resources app/dist/win-unpacked/resources] [--out app/dist/upload-1.5.1]
// --prev latest (default) downloads openVaim-manifest.json from the newest GitHub release.
// --prev none makes a full pack (needed once: the first release that ships this updater).
// game-files-v1: the files the setup leaves out (scripts/content-roots.mjs) are packed too, as if they sat under
// resources/; the installed game downloads them on first start. --no-content skips them (old setups only).
// signed-release-v1, for the GitHub build, which does not have the big game files:
//   --content-only             packs just those files and writes openVaim-content.json (run on the PC that has them)
//   --content-manifest <file>  takes those files from that list (or an older release's manifest) instead of the disk
// Upload every file it writes (manifest + packs) to the vX.Y.Z release next to openVaim-Setup.exe.
import fs from "node:fs";
import path from "node:path";
import crypto from "node:crypto";
import zlib from "node:zlib";
import { fileURLToPath } from "node:url";
import { CONTENT, contentFiles, isContentPath } from "./content-roots.mjs";
import { groupContent } from "./content-groups.mjs";

const here = path.dirname(fileURLToPath(import.meta.url));
const appDir = path.resolve(here, "..", "app");
const args = Object.fromEntries(process.argv.slice(2).join(" ").split(/\s*--/).filter(Boolean)
  .map(part => { const [k, ...v] = part.split(/\s+/); return [k, v.join(" ")]; }));
const version = args.version || JSON.parse(fs.readFileSync(path.join(appDir, "package.json"), "utf8")).version;
if (!/^\d+\.\d+\.\d+$/.test(version)) throw new Error("--version must look like 1.5.1");
const tag = "v" + version;
const resources = path.resolve(args.resources || path.join(appDir, "dist", "win-unpacked", "resources"));
const out = path.resolve(args.out || path.join(appDir, "dist", "upload-" + version));
const prevArg = args.prev || "latest";
const contentOnly = "content-only" in args;
const contentManifest = args["content-manifest"] ? JSON.parse(fs.readFileSync(args["content-manifest"], "utf8")) : null;
if (contentOnly && contentManifest) throw new Error("Use --content-only or --content-manifest, not both.");
const PART_LIMIT = 1900 * 1024 * 1024; // GitHub release assets must stay under 2 GiB
const electron = JSON.parse(fs.readFileSync(path.join(appDir, "node_modules", "electron", "package.json"), "utf8")).version;

// The packaged package.json inside app.asar must say the same version, or the game would offer the update forever.
const asarVersion = contentOnly ? version : readAsarPackageVersion(path.join(resources, "app.asar"));
if (asarVersion !== version) throw new Error(`app.asar says ${asarVersion}, not ${version}. Rebuild with the right package.json version.`);

async function loadPrevious() {
  if (prevArg === "none") return null;
  let text;
  if (prevArg === "latest") {
    const api = await fetch("https://api.github.com/repos/unkwsr/open-aim/releases/latest", { headers: { "User-Agent": "openVaim-release" } });
    if (!api.ok) throw new Error("GitHub API " + api.status);
    const rel = await api.json();
    const asset = rel.assets?.find(a => a.name === "openVaim-manifest.json");
    if (!asset) { console.log(`Latest release ${rel.tag_name} has no openVaim-manifest.json: building a FULL pack.`); return null; }
    text = await (await fetch(asset.browser_download_url)).text();
  } else text = fs.readFileSync(prevArg, "utf8");
  const prev = JSON.parse(text);
  if (prev.format !== 1 && prev.format !== 2) throw new Error("Unknown previous manifest format");
  return prev;
}

function walk(dir, base = dir, list = []) {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) walk(full, base, list);
    else if (entry.isFile()) list.push(path.relative(base, full).split(path.sep).join("/"));
  }
  return list.sort();
}
function sha256(buffer) { return crypto.createHash("sha256").update(buffer).digest("hex"); }

const prev = await loadPrevious();
if (prev && prev.electron !== electron) console.log(`Electron changed (${prev.electron} -> ${electron}); old players will get the full installer anyway.`);
const known = new Map(); // sha256 -> location in an older pack
for (const f of (prev?.files || []).flatMap(f => f.small ? [f, f.small] : [f])) if (!known.has(f.sha256)) known.set(f.sha256, { tag: f.tag, part: f.part, offset: f.offset, length: f.length, gz: f.gz });

fs.mkdirSync(out, { recursive: true });
const files = [];
// Content uploaded for this same version already uses the first pack numbers.
const contentEntries = contentManifest ? contentManifest.files.filter(f => isContentPath(f.path)) : [];
if (contentManifest && !contentEntries.length) throw new Error("--content-manifest lists no game files.");
// A folder that was still inside the setup when that list was made keeps the last release's copies.
if (contentManifest) for (const { to } of CONTENT) if (!contentEntries.some(f => f.path.startsWith(to + "/")))
  contentEntries.push(...(prev?.files || []).filter(f => f.path.startsWith(to + "/")));
const firstPart = 1 + Math.max(0, ...contentEntries.flatMap(f => f.small ? [f, f.small] : [f]).filter(f => f.tag === tag).map(f => f.part));
let part = firstPart, partSize = 0, partFd = null, newBytes = 0, reused = 0;
const packName = n => `openVaim-pack-${n}.bin`;
function openPart() { partFd = fs.openSync(path.join(out, packName(part)), "w"); partSize = 0; }
const sources = contentOnly ? [] : walk(resources).map(rel => ({ rel, full: path.join(resources, rel) }));
if (contentManifest) {
  // As on the PC build: a content file that is inside the setup is packed from there.
  const have = new Set(sources.map(s => s.rel.toLowerCase()));
  for (const f of contentEntries) if (!have.has(f.path.toLowerCase())) { files.push(f); reused += f.size; }
} else if (!("no-content" in args)) {
  const have = new Set(sources.map(s => s.rel.toLowerCase()));
  for (const c of contentFiles()) if (!have.has(c.rel.toLowerCase())) sources.push(c);
  sources.sort((a, b) => (a.rel < b.rel ? -1 : a.rel > b.rel ? 1 : 0));
}
for (const { rel, full, from } of sources) {
  const data = fs.readFileSync(full);
  const hash = sha256(data);
  const old = known.get(hash);
  // A smaller copy of a file that players already have: the entry stays the old one, so no older version downloads it
  // again, and `small` is what a new download gets (app/game-files.js).
  const add = (loc) => {
    const entry = { path: rel, size: data.length, sha256: hash, ...loc }, before = from && known.get(from.sha256);
    if (before) { delete entry.path; files.push({ path: rel, size: from.size, sha256: from.sha256, ...before, small: entry }); }
    else files.push(from ? { ...entry, from: from.sha256 } : entry);
  };
  if (old) { add(old); reused += data.length; continue; }
  let body = data, gz = false;
  if (data.length > 512) {
    const zipped = zlib.gzipSync(data, { level: 9 });
    if (zipped.length < data.length * 0.9) { body = zipped; gz = true; }
  }
  if (!partFd) openPart();
  if (partSize > 0 && partSize + body.length > PART_LIMIT) { fs.closeSync(partFd); part++; openPart(); }
  fs.writeSync(partFd, body);
  const loc = { tag, part, offset: partSize, length: body.length, gz };
  partSize += body.length; newBytes += body.length;
  add(loc);
  known.set(hash, loc);
}
if (partFd) fs.closeSync(partFd);
// Older apps fall back to the full installer, which brings in the recoverable patch helper.
files.sort((a, b) => (a.path < b.path ? -1 : a.path > b.path ? 1 : 0));
// on-demand-content-v1: the updater skips skins and maps this player has not downloaded.
const { groups } = groupContent(files.map(f => f.path));
for (const f of files) { delete f.groups; if (groups.has(f.path)) f.groups = groups.get(f.path); }
const manifest = { format: 2, version, electron, files };
const manifestName = contentOnly ? "openVaim-content.json" : "openVaim-manifest.json";
fs.writeFileSync(path.join(out, manifestName), JSON.stringify(manifest));
const mb = n => (n / 1048576).toFixed(1) + " MB";
console.log(`${files.length} files. New in ${tag}: ${mb(newBytes)} in ${partFd ? part - firstPart + 1 : 0} pack file(s). Reused from older releases: ${mb(reused)}.`);
console.log("Upload to the " + tag + " release: " + manifestName + (partFd ? ", " + Array.from({ length: part - firstPart + 1 }, (_, i) => packName(firstPart + i)).join(", ") : "") + " (from " + out + ")");

function readAsarPackageVersion(file) {
  const fd = fs.openSync(file, "r");
  try {
    const head = Buffer.alloc(16); fs.readSync(fd, head, 0, 16, 0);
    const jsonSize = head.readUInt32LE(12);
    const json = Buffer.alloc(jsonSize); fs.readSync(fd, json, 0, jsonSize, 16);
    const header = JSON.parse(json.toString("utf8"));
    const entry = header.files["package.json"];
    const buf = Buffer.alloc(entry.size); fs.readSync(fd, buf, 0, entry.size, 8 + head.readUInt32LE(4) + Number(entry.offset));
    return JSON.parse(buf.toString("utf8")).version;
  } finally { fs.closeSync(fd); }
}

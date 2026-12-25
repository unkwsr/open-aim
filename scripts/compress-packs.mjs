#!/usr/bin/env node
// small-packs-v1: makes smaller copies of the game files without any loss, in a folder of their own. The originals are
// only read. Every pack is unpacked again and compared before it counts.
//   node scripts/compress-packs.mjs --assets <assets-local> --tool <aimval_import.exe> --out <folder>
//        [--oxipng <exe>] [--level 19] [--only maps/] [--jobs 3]
// Engine packs (maps, agents, sights, guns): aimval_import --shrink (native/engine/assets/src/pack.cpp, squeeze.cpp). The
// colors and levels of one skin go together, because they store what they share only once. Pictures: oxipng
// (github.com/oxipng/oxipng), same pixels and pixel format.
// For a release: set AIMVAL_SMALL_ROOT to the --out folder for the build and for build-update-pack.mjs, and they use a
// copy wherever its original has not changed since (scripts/content-roots.mjs).
// --imports [--packs <folder>]: the skins this PC imported (skins.json) instead of openVaim's files. --packs: where their
//   packs are, straight from the converter, with RGBA8 pictures. These copies stay on this PC.
// --dry measures and keeps nothing. A second run only does what is new or changed.
import fs from "node:fs";
import path from "node:path";
import crypto from "node:crypto";
import { execFile } from "node:child_process";
import { promisify } from "node:util";

const option = (name, fallback = "") => { const i = process.argv.indexOf("--" + name); return i < 0 ? fallback : process.argv[i + 1] || fallback; };
const flag = (name) => process.argv.includes("--" + name);
const assets = path.resolve(option("assets") || "."), level = String(Number(option("level", "19"))), only = option("only"), jobs = Math.max(1, Number(option("jobs", "3")));
const dry = flag("dry"), imports = flag("imports"), oxipng = !imports && option("oxipng"), tool = option("tool") && path.resolve(option("tool"));
if (!option("assets") || path.basename(assets) !== "assets-local" || !option("out")) throw new Error("Use --assets <...>/assets-local --tool <aimval_import.exe> --out <folder>.");
if (!tool && !oxipng) throw new Error("Give --tool <aimval_import.exe> for the packs, --oxipng <exe> for the pictures, or both.");
const out = path.resolve(option("out")), inGame = path.relative(path.dirname(assets), out);
if (!inGame.startsWith("..") && !path.isAbsolute(inGame)) throw new Error("--out must be outside the game files.");
process.env.AIMVAL_NATIVE_ROOT = path.dirname(assets);
delete process.env.AIMVAL_SMALL_ROOT; // always from the originals
const run = promisify(execFile);

const PACKS = "native/assets-local/content/";
const isPack = (rel) => rel.startsWith(PACKS) && rel.endsWith(".pack");
async function publishedFiles() {
  const { contentFiles } = await import("./content-roots.mjs");
  const { groupContent } = await import("./content-groups.mjs");
  const files = contentFiles(), { groups } = groupContent(files.map(f => f.rel));
  return files.filter(({ rel }) => isPack(rel) ? tool : oxipng && rel.endsWith(".png"))
    // A pack that several skins use stands alone, so it never needs one of them.
    .map(f => ({ ...f, family: f.rel.startsWith(PACKS + "viewmodels/") && groups.get(f.rel)?.length === 1 ? groups.get(f.rel)[0] : f.rel }));
}
function importedPacks() {
  const folder = path.resolve(option("packs") || path.join(assets, "content", "viewmodels"));
  return JSON.parse(fs.readFileSync(path.join(assets, "skins.json"), "utf8"))
    .map(s => ({ rel: PACKS + "viewmodels/" + s.id + ".pack", full: path.join(folder, s.id + ".pack"), family: s.family || s.id }))
    .filter(f => fs.existsSync(f.full));
}

const families = new Map(), sums = new Map(), failed = [];
for (const f of imports ? importedPacks() : await publishedFiles()) {
  if (only && !f.rel.replace(PACKS, "").startsWith(only)) continue;
  f.stat = fs.statSync(f.full);
  if (!families.has(f.family)) families.set(f.family, []);
  families.get(f.family).push(f);
}
fs.mkdirSync(out, { recursive: true });
const indexFile = path.join(out, imports ? "imports.json" : "small.json");
const index = !dry && fs.existsSync(indexFile) ? JSON.parse(fs.readFileSync(indexFile, "utf8")) : {};
const saveIndex = () => { if (dry) return; fs.writeFileSync(indexFile + ".part", JSON.stringify(index)); fs.renameSync(indexFile + ".part", indexFile); };
const targetOf = (rel) => path.join(out, ...rel.split("/"));
let already = 0;
const upToDate = ({ rel, stat }) => { const k = index[rel];
  return k && k.size === stat.size && k.mtimeMs === stat.mtimeMs && (!k.small || fs.statSync(targetOf(rel), { throwIfNoEntry: false })?.size === k.small); };
const hash = async (file) => { const h = crypto.createHash("sha256"); for await (const part of fs.createReadStream(file, { highWaterMark: 1 << 20 })) h.update(part); return h.digest("hex"); };

async function count(f, small) {
  const kind = isPack(f.rel) ? f.rel.slice(PACKS.length).split("/")[0] : "pictures", sum = sums.get(kind) || [0, 0, 0];
  sums.set(kind, [sum[0] + 1, sum[1] + f.stat.size, sum[2] + Math.min(small, f.stat.size)]);
  if (dry) return;
  index[f.rel] = { size: f.stat.size, mtimeMs: f.stat.mtimeMs, sha256: await hash(f.full), small: small < f.stat.size ? small : 0 };
  saveIndex();
}

async function picture(f) {
  const target = targetOf(f.rel), part = target + ".part";
  await fs.promises.mkdir(path.dirname(target), { recursive: true });
  await fs.promises.copyFile(f.full, part);
  const head = Buffer.alloc(4), file = await fs.promises.open(part); await file.read(head, 0, 4, 0); await file.close();
  // --nx keeps bit depth, colour type and palette; metadata stays too. Only the packing of the same pixels changes.
  // Some .png files are really JPEGs: kept as they are.
  if (head.readUInt32BE(0) === 0x89504e47) await run(oxipng, ["-o", "2", "--nx", "-t", "1", "-q", part], { windowsHide: true });
  const small = fs.statSync(part).size;
  if (!dry && small < f.stat.size) await fs.promises.rename(part, target); else await fs.promises.rm(part);
  await count(f, small);
}

async function packs(files) {
  // The plain look first: the others store only what differs from it.
  files.sort((a, b) => a.rel.length - b.rel.length || (a.rel < b.rel ? -1 : 1));
  const folder = path.dirname(targetOf(files[0].rel)), into = dry ? fs.mkdtempSync(path.join(out, "dry-")) : folder;
  for (const f of files) delete index[f.rel];
  saveIndex();
  let text = "", trouble = "";
  try { text = (await run(tool, ["--shrink", into, level, ...files.map(f => f.full)], { windowsHide: true, maxBuffer: 1 << 24 })).stdout; }
  catch (error) { text = error.stdout || ""; trouble = (error.stderr || error.message).trim(); }
  const sizes = new Map(text.split(/\r?\n/).map(line => /^(.+\.pack) \d+ (\d+)$/.exec(line)).filter(Boolean).map(m => [m[1], Number(m[2])]));
  if (dry) fs.rmSync(into, { recursive: true, force: true });
  let before = 0, after = 0;
  for (const f of files) {
    const small = sizes.get(path.basename(f.full));
    if (small === undefined) { failed.push(f.rel); continue; }
    before += f.stat.size; after += small;
    await count(f, small);
  }
  console.log(`${files[0].family.replace(PACKS, "")}  ${files.length} pack${files.length === 1 ? "" : "s"}, ${(before / 1e6).toFixed(1)} -> ${(after / 1e6).toFixed(1)} MB${trouble ? "\n  " + trouble : ""}`);
}

const started = Date.now(), queue = [];
for (const files of families.values()) {
  // One changed pack of a skin means all of them again: they refer to each other.
  if (files.every(upToDate)) already += files.length;
  else queue.push({ files, bytes: files.reduce((n, f) => n + f.stat.size, 0) });
}
queue.sort((a, b) => b.bytes - a.bytes);
await Promise.all(Array.from({ length: jobs }, async () => {
  for (let next; (next = queue.shift());) {
    try { await (isPack(next.files[0].rel) ? packs(next.files) : picture(next.files[0])); }
    catch (error) { failed.push(next.files[0].rel); console.error("FAILED", next.files[0].rel, error.message); }
  }
}));
let before = 0, after = 0;
for (const [kind, [n, a, b]] of sums) { before += a; after += b; console.log(`${kind}: ${n} files, ${(a / 1e6).toFixed(0)} -> ${(b / 1e6).toFixed(0)} MB`); }
console.log(`Total ${(before / 1e6).toFixed(0)} -> ${(after / 1e6).toFixed(0)} MB, ${already} already done, ${failed.length} failed, ${((Date.now() - started) / 60000).toFixed(1)} min.`);
if (failed.length) process.exitCode = 1;

// coach-switch-v1: the AI coach is not part of the setup. Switching it on downloads one file (about 17 MB) from this
// version's release, checks its SHA-256 against coach-package.json in the app, and unpacks it into <Coach's data>/app/<id>.
// A new version of the coach gets a folder of its own: Claude can still have the old one open.
// The file: brotli of [length of the list, 4 bytes LE][list: JSON [[path, size]]][the files one after another].
"use strict";
const fs = require("node:fs"), path = require("node:path"), crypto = require("node:crypto"), zlib = require("node:zlib");
const { promisify } = require("node:util");

const MAX_SIZE = 200e6, MAX_UNPACKED = 600e6, TRIES = 3, STALL_MS = 30_000;
const DONE = "coach.json"; // written last: a folder without it is not complete

/** files: [[path, Buffer]] */
function pack(files) {
  const list = Buffer.from(JSON.stringify(files.map(([name, data]) => [name, data.length]))), head = Buffer.alloc(4);
  head.writeUInt32LE(list.length);
  const all = Buffer.concat([head, list, ...files.map(([, data]) => data)]), c = zlib.constants;
  return zlib.brotliCompressSync(all, { params: { [c.BROTLI_PARAM_QUALITY]: 7, [c.BROTLI_PARAM_LGWIN]: 24, [c.BROTLI_PARAM_SIZE_HINT]: all.length } });
}
const safe = (name) => typeof name === "string" && name.length < 200 && /^[\w@.-]+(\/[\w@.-]+)*$/.test(name) && !name.split("/").some((p) => /^\.+$/.test(p));
async function unpack(data, dir) {
  const all = await promisify(zlib.brotliDecompress)(data, { maxOutputLength: MAX_UNPACKED });
  const start = 4 + all.readUInt32LE(0), list = JSON.parse(all.toString("utf8", 4, start));
  let at = start;
  for (const [name, size] of list) {
    if (!safe(name) || !Number.isSafeInteger(size) || size < 0 || at + size > all.length) throw new Error("The download is damaged.");
    const file = path.join(dir, ...name.split("/"));
    await fs.promises.mkdir(path.dirname(file), { recursive: true });
    await fs.promises.writeFile(file, all.subarray(at, at + size));
    at += size;
  }
  if (at !== all.length) throw new Error("The download is damaged.");
}

/** What this build of the game expects; null when it was built without an AI coach (or for another system). */
function readInfo(file, platform = `${process.platform}-${process.arch}`) {
  try {
    const v = JSON.parse(fs.readFileSync(file, "utf8"));
    return v.format === 1 && v.platform === platform && /^[\w.-]+\.bin$/.test(v.file) && /^[0-9a-f]{64}$/.test(v.sha256) && v.size > 0 && v.size < MAX_SIZE
      ? { file: v.file, size: v.size, sha256: v.sha256, id: v.sha256.slice(0, 16) } : null;
  } catch { return null; }
}
const folder = (dir, info) => path.join(dir, info.id);
const installed = (dir, info) => fs.existsSync(path.join(folder(dir, info), DONE));

async function fetchOnce(url, info, { fetchImpl, signal, onProgress, stallMs }) {
  const stall = new AbortController(), both = AbortSignal.any([signal, stall.signal]);
  let timer = setTimeout(() => stall.abort(), stallMs);
  try {
    const r = await fetchImpl(url, { signal: both });
    if (!r.ok) throw Object.assign(new Error(`The download server answered ${r.status}.`), { status: r.status });
    const parts = [];
    let done = 0;
    for await (const chunk of r.body) {
      clearTimeout(timer); timer = setTimeout(() => stall.abort(), stallMs);
      done += chunk.length;
      if (done > info.size) throw new Error("The download is not the expected file.");
      parts.push(Buffer.from(chunk));
      onProgress(done, info.size);
    }
    return Buffer.concat(parts);
  } finally { clearTimeout(timer); }
}
/**
 * Downloads and unpacks the coach unless it is there. local: files on this PC to take instead (a build made here).
 * Returns the folder. Throws an Error whose message can be shown to the player.
 */
async function install({ dir, info, url, local = [], fetchImpl = globalThis.fetch, signal = new AbortController().signal, onProgress = () => {}, stallMs = STALL_MS, wait = 2000 }) {
  const to = folder(dir, info);
  if (installed(dir, info)) return to;
  const good = (data) => data.length === info.size && crypto.createHash("sha256").update(data).digest("hex") === info.sha256;
  let data = null;
  for (const file of local) {
    try { const d = await fs.promises.readFile(file); if (good(d)) { data = d; break; } } catch {}
  }
  for (let i = 1; !data; i++) {
    signal.throwIfAborted();
    try {
      const d = await fetchOnce(url, info, { fetchImpl, signal, onProgress, stallMs });
      if (!good(d)) throw new Error("The download is damaged.");
      data = d;
    } catch (e) {
      signal.throwIfAborted();
      if (e.status === 404) throw new Error("The AI coach for this version isn't online yet. Please try again later.");
      if (i >= TRIES) throw new Error(`The AI coach could not be downloaded. Check your internet connection and try again. (${e.message})`);
      await new Promise((r) => setTimeout(r, wait));
    }
  }
  signal.throwIfAborted();
  const work = `${to}.${process.pid}.tmp`;
  try {
    await fs.promises.rm(work, { recursive: true, force: true });
    await unpack(data, work);
    await fs.promises.writeFile(path.join(work, DONE), JSON.stringify({ v: 1, id: info.id }));
    await fs.promises.rm(to, { recursive: true, force: true }); // an incomplete one
    for (let i = 1; ; i++) { // a virus scanner can hold a file that was just written
      try { await fs.promises.rename(work, to); break; } catch (e) { if (i >= 8) throw e; await new Promise((r) => setTimeout(r, 250 * i)); }
    }
  } catch (e) {
    await fs.promises.rm(work, { recursive: true, force: true }).catch(() => {});
    throw new Error(e.code === "ENOSPC" ? "There is not enough space on the drive (110 MB)." : `The AI coach could not be saved. (${e.message})`);
  }
  return to;
}
/** Older versions of the coach. One that Claude still has open stays until a later start. */
async function tidy(dir, info) {
  for (const name of await fs.promises.readdir(dir).catch(() => [])) {
    if (/^[0-9a-f]{16}(\.\d+\.tmp)?$/.test(name) && name !== info.id) await fs.promises.rm(path.join(dir, name), { recursive: true, force: true }).catch(() => {});
  }
}
module.exports = { pack, unpack, readInfo, folder, installed, install, tidy };

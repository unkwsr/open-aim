// patch-updater-v1: download only the changed files of a release instead of the whole installer.
// The release has openVaim-manifest.json (every resources/ file: size, sha256, and the byte range of its
// bytes inside some release's openVaim-pack-N.bin). We hash the installed files, fetch only the ranges of
// the files that differ, check every file's sha256, and stage them next to the install. patch-apply.cjs
// swaps them in after the game closes (rolling back if anything fails) and restarts the game.
// original-fs inside Electron: the normal fs treats app.asar as a folder. (Plain Node in tests has no asar.)
const fs = (() => { try { return require("original-fs"); } catch { return require("node:fs"); } })();
const asarFs = require("node:fs"); // reads our own helper out of app.asar
const path = require("node:path");
const crypto = require("node:crypto");
const zlib = require("node:zlib");
const { STAGING, hasPendingPatch, recoverInterruptedPatch } = require("./patch-apply.cjs");

const { releaseSource } = require("./update-release-source.cjs");
const MAX_FILES = 200000;
const MERGE_GAP = 1024 * 1024;      // fetch neighbouring files in one request if the gap is small
const MAX_RANGE = 64 * 1024 * 1024; // ...but keep one request's body in memory below this

// download-no-freeze-v1 (17 Dec 2026): unzip, sha256 and write without blocking the main process. Done in one go,
// a 373 MB map pack kept the event loop busy for seconds and Windows showed the window as "Not responding".
const gunzipAsync = require("node:util").promisify(zlib.gunzip);
const yieldTurn = () => new Promise(r => setImmediate(r));
async function sha256Async(buf) {
  const hash = crypto.createHash("sha256");
  for (let i = 0; i < buf.length; i += 8 << 20) { hash.update(buf.subarray(i, i + (8 << 20))); await yieldTurn(); }
  return hash.digest("hex");
}
// The file's bytes if they unpack to the right size and sha256, else null.
async function unpackChecked(raw, f) {
  const data = f.gz ? await gunzipAsync(raw, { maxOutputLength: f.size + 1 }) : raw;
  return data.length === f.size && await sha256Async(data) === f.sha256 ? data : null;
}
async function writeAtomic(target, data) {
  await fs.promises.mkdir(path.dirname(target), { recursive: true });
  await fs.promises.writeFile(target + ".part", data);
  // write-retry-v1 (18 Dec 2026, 1.6.0 EPERM report): antivirus scanners briefly lock a just-written file, so the
  // rename fails with EPERM/EBUSY/EACCES. Wait and retry for ~10 s before giving up.
  for (let i = 0; ; i++) {
    try { await fs.promises.rename(target + ".part", target); return; }
    catch (err) {
      if (i >= 12 || !["EPERM", "EBUSY", "EACCES"].includes(err?.code)) throw err;
      await new Promise(r => setTimeout(r, Math.min(2000, 150 * (i + 1))));
    }
  }
}

class FallbackError extends Error {} // patch not possible: use the full installer instead

function safeRelative(rel) {
  return typeof rel === "string" && rel.length > 0 && rel.length < 400 && !rel.includes("\\") && !rel.includes(":") &&
    !rel.startsWith("/") && rel.split("/").every(p => p && p !== "." && p !== ".." && !/[<>"|?*\x00-\x1f]/.test(p));
}
function parseManifest(data, expectedVersion) {
  const ok = data && (data.format === 1 || data.format === 2) && data.version === expectedVersion && typeof data.electron === "string" &&
    Array.isArray(data.files) && data.files.length > 0 && data.files.length <= MAX_FILES;
  if (!ok) throw new FallbackError("Unsupported update manifest.");
  const seen = new Set();
  const entry = (f) => /^[a-f0-9]{64}$/.test(f.sha256) &&
    !(!Number.isSafeInteger(f.size) || f.size < 0 || !/^v\d+\.\d+\.\d+$/.test(f.tag) ||
        !Number.isInteger(f.part) || f.part < 1 || f.part > 50 || !Number.isSafeInteger(f.offset) || f.offset < 0 ||
        !Number.isSafeInteger(f.length) || f.length < 0 || typeof f.gz !== "boolean");
  for (const f of data.files) {
    if (!safeRelative(f.path) || seen.has(f.path.toLowerCase()) || !entry(f) || (f.small && !entry(f.small))) throw new FallbackError("Invalid update manifest entry.");
    seen.add(f.path.toLowerCase());
  }
  if (!seen.has("app.asar")) throw new FallbackError("Update manifest has no app.asar.");
  return data;
}

function walk(dir, base = dir, list = []) {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) walk(full, base, list);
    else if (entry.isFile()) list.push(path.relative(base, full).split(path.sep).join("/"));
  }
  return list;
}
async function hashFile(file, signal) {
  const hash = crypto.createHash("sha256");
  for await (const chunk of fs.createReadStream(file, { highWaterMark: 1 << 20 })) { signal?.throwIfAborted(); hash.update(chunk); }
  return hash.digest("hex");
}
// Hash the installed resources/. A cache (size + mtime) skips files already hashed on an earlier update.
async function hashInstalled(resources, cacheFile, { signal, onProgress = () => {} } = {}) {
  let cache = {};
  try { cache = JSON.parse(fs.readFileSync(cacheFile, "utf8")) || {}; } catch {}
  const next = {}, local = new Map();
  const files = walk(resources);
  let done = 0;
  for (const rel of files) {
    const stat = fs.statSync(path.join(resources, rel));
    const hit = cache[rel];
    const sha = hit && hit[0] === stat.size && hit[1] === stat.mtimeMs ? hit[2] : await hashFile(path.join(resources, rel), signal);
    next[rel] = [stat.size, stat.mtimeMs, sha]; local.set(rel, { size: stat.size, sha256: sha });
    onProgress(++done / files.length);
  }
  try { fs.writeFileSync(cacheFile, JSON.stringify(next)); } catch {}
  return local;
}

// on-demand-content-v1: a skin or map this player never downloaded is not part of their update.
// wanted: the groups that are installed; null = everything (a build without optional content).
function skipOptional(manifest, local, wanted) {
  if (!wanted) return manifest;
  return { ...manifest, files: manifest.files.filter(f => !Array.isArray(f.groups) || !f.groups.length || local.has(f.path) || f.groups.some(g => wanted.has(g))) };
}

const smallest = (f) => f.small ? { ...f.small, path: f.path } : f;
function planPatch(manifest, local) {
  const wanted = new Set(manifest.files.map(f => f.path.toLowerCase()));
  // small-packs-v1: the original and its smaller copy (f.small) are the same content. Who has either keeps it.
  const has = (f) => { const have = local.get(f.path); return have && [f, f.small].some(v => v && have.size === v.size && have.sha256 === v.sha256); };
  const download = manifest.files.filter(f => !has(f)).map(smallest);
  const remove = [...local.keys()].filter(rel => !wanted.has(rel.toLowerCase()));
  return { download, remove, bytes: download.reduce((n, f) => n + f.length, 0) };
}

// Merge files that sit close together in the same pack into one ranged request.
function groupRanges(entries) {
  const byPack = new Map();
  for (const f of entries) {
    const key = f.tag + "/" + f.part;
    if (!byPack.has(key)) byPack.set(key, []);
    byPack.get(key).push(f);
  }
  const ranges = [];
  for (const [key, list] of byPack) {
    list.sort((a, b) => a.offset - b.offset);
    let cur = null;
    for (const f of list) {
      if (cur && f.offset - cur.end <= MERGE_GAP && f.offset + f.length - cur.start <= MAX_RANGE) {
        cur.files.push(f); cur.end = Math.max(cur.end, f.offset + f.length);
      } else {
        cur = { key, tag: f.tag, part: f.part, start: f.offset, end: f.offset + f.length, files: [f] };
        ranges.push(cur);
      }
    }
  }
  return ranges;
}

// update-resume-v1 (17 Dec 2026): files already staged by an earlier try (same sha256) are kept, and a range that
// fails mid-way is fetched again a few times before giving up, so a 3 GB update does not restart from zero.
const RANGE_TRIES = 4;
async function stagedOk(filesDir, f) {
  try {
    const file = path.join(filesDir, ...f.path.split("/"));
    if (fs.statSync(file).size !== f.size) return false;
    return await sha256Async(await fs.promises.readFile(file)) === f.sha256;
  } catch { return false; }
}
// parallel-download-v1 (18 Dec 2026, first-start download at "0.2 MB/s, about 3.4 h left"): GitHub's release CDN
// caps each connection (~0.1-0.2 MB/s on some routes) while the line itself does 4+ MB/s, and both the first-start
// download and this updater sent one request at a time, so a single 373 MB map pack was also one connection.
// Ranges are now fetched as PIECE-sized requests, CONNECTIONS at once, with up to RANGES_AT_ONCE ranges in memory.
// Each piece is retried on its own; a range is still unpacked, checked and written only once all its bytes are in,
// and the first range that fails for good stops the others.
const CONNECTIONS = 8;
const PIECE = 4 * 1024 * 1024;
const RANGES_AT_ONCE = 3;

// Run at most n of the given async jobs at a time.
// n can be a function, so a download can slow down while a round is played.
function limiter(n) {
  const max = typeof n === "function" ? n : () => n;
  let active = 0; const queue = [];
  const next = () => {
    if (active >= max() || !queue.length) return;
    active++;
    const { job, resolve, reject } = queue.shift();
    Promise.resolve().then(job).then(resolve, reject).finally(() => { active--; next(); });
  };
  return (job) => new Promise((resolve, reject) => { queue.push({ job, resolve, reject }); next(); });
}

// Aborts when no bytes arrived for ms.
function stallGuard(ms) {
  const ctrl = new AbortController(); let timer = null;
  const kick = () => { clearTimeout(timer); timer = setTimeout(() => ctrl.abort(new Error("stalled")), ms); timer.unref?.(); };
  kick();
  return { signal: ctrl.signal, kick, stop: () => clearTimeout(timer) };
}

// One ranged request; resolves with exactly end - start bytes.
async function fetchPiece(url, start, end, { fetchImpl, signal, onBytes, stallMs, checkResponse, errors }) {
  const guard = stallMs ? stallGuard(stallMs) : null;
  try {
    const want = end - start;
    const response = await fetchImpl(url, { headers: { Range: `bytes=${start}-${end - 1}` },
      signal: guard ? (signal ? AbortSignal.any([signal, guard.signal]) : guard.signal) : signal });
    checkResponse(response, start, end);
    const chunks = []; let size = 0;
    for await (const chunk of response.body) {
      guard?.kick(); signal?.throwIfAborted(); size += chunk.length;
      if (size > want) throw new Error(errors.tooLarge);
      chunks.push(chunk); onBytes(chunk.length);
    }
    if (size !== want) throw new Error(errors.cutOff);
    return Buffer.concat(chunks, size);
  } finally { guard?.stop(); }
}

// Fetch every range in parallel pieces and hand each finished range to write(range, body).
// onBytes(n, range) gets bytes as they arrive, and minus the bytes of a piece try that failed.
async function downloadRanges(ranges, { fetchImpl = globalThis.fetch, signal, urlFor, write, onBytes = () => {},
  checkResponse, errors, stallMs = 0, tries = 4, retryDelay = 1500, canRetry = () => true,
  connections = CONNECTIONS }) {
  const stop = new AbortController();
  const inner = signal ? AbortSignal.any([signal, stop.signal]) : stop.signal;
  const slot = limiter(connections);
  const piece = async (url, a, b, range) => {
    for (let n = 1; ; n++) {
      inner.throwIfAborted();
      let got = 0;
      try {
        return await fetchPiece(url, a, b, { fetchImpl, signal: inner, stallMs, checkResponse, errors,
          onBytes: (k) => { got += k; onBytes(k, range); } });
      } catch (err) {
        onBytes(-got, range);
        if (inner.aborted || n >= tries || !canRetry(err)) throw err;
        await new Promise(r => setTimeout(r, retryDelay * n));
      }
    }
  };
  const queue = ranges.slice();
  let failure = null;
  const worker = async () => {
    while (queue.length && !failure) {
      const range = queue.shift();
      try {
        let body = Buffer.alloc(0);
        if (range.end > range.start) {
          const url = urlFor(range), parts = [];
          for (let a = range.start; a < range.end; a += PIECE) parts.push([a, Math.min(range.end, a + PIECE)]);
          body = Buffer.concat(await Promise.all(parts.map(([a, b]) => slot(() => piece(url, a, b, range)))), range.end - range.start);
        }
        await write(range, body);
      } catch (err) {
        if (!failure) { failure = err; stop.abort(err); }
      }
    }
  };
  await Promise.all(Array.from({ length: RANGES_AT_ONCE }, worker));
  if (failure) throw failure;
}

async function downloadFiles(entries, filesDir, { fetchImpl = globalThis.fetch, signal, repository, onProgress = () => {}, retryDelay = 1500 } = {}) {
  const prefix = releaseSource(repository).assets;
  const total = entries.reduce((n, f) => n + f.length, 0) || 1;
  let done = 0;
  const todo = [];
  for (const f of entries) { if (await stagedOk(filesDir, f)) done += f.length; else todo.push(f); }
  if (done) onProgress(done / total);
  await downloadRanges(groupRanges(todo), {
    fetchImpl, signal, retryDelay, tries: RANGE_TRIES,
    urlFor: (range) => `${prefix}${range.tag}/openVaim-pack-${range.part}.bin`,
    checkResponse: (response, start, end) => {
      if (response.status === 404) throw new FallbackError("An update pack is missing on GitHub.");
      if (response.status !== 206 || !String(response.headers.get("content-range") || "").startsWith(`bytes ${start}-${end - 1}/`)) {
        throw new FallbackError("GitHub did not return a partial download.");
      }
    },
    canRetry: (err) => !(err instanceof FallbackError),
    errors: { tooLarge: "The update download was larger than expected.", cutOff: "The update download was cut off. Please try again." },
    // progress by bytes of wanted files, approximated over the merged range (it can include small gaps)
    onBytes: (n, range) => { done += n * range.files.reduce((s, f) => s + f.length, 0) / (range.end - range.start); onProgress(done / total); },
    write: async (range, body) => {
      for (const f of range.files) {
        const raw = body.subarray(f.offset - range.start, f.offset - range.start + f.length);
        const data = await unpackChecked(raw, f).catch(() => null);
        if (!data) throw new Error("Update verification failed. Nothing was changed. Please try again.");
        await writeAtomic(path.join(filesDir, ...f.path.split("/")), data);
      }
    },
  });
}

// Remove a staging folder a crashed / abandoned update left behind (the helper deletes its own on success).
function cleanStaging(installDir, now = Date.now()) {
  const dir = path.join(installDir, STAGING);
  // update-resume-v1: kept for 3 days so a stopped update can continue (staged files are sha256-checked again);
  // never while patch-apply.cjs recovery files are there.
  try { if (!hasPendingPatch(installDir) && now - fs.statSync(dir).mtimeMs > 3 * 24 * 3600 * 1000) fs.rmSync(dir, { recursive: true, force: true }); } catch {}
}

// Hash, download and stage; returns the plan file for patch-apply.cjs. Throws FallbackError when only the
// full installer can do this update (different Electron, folder not writable, pack missing, ...).
async function preparePatch({ manifest, installDir, electronVersion, userData, fetchImpl, signal, repository, wantedGroups = null, onStage = () => {} }) {
  if (manifest.electron !== electronVersion) throw new FallbackError("This update changes the Electron runtime.");
  const resources = path.join(installDir, "resources");
  if (!fs.existsSync(path.join(resources, "app.asar"))) throw new FallbackError("No resources/app.asar in the install folder.");
  const staging = path.join(installDir, STAGING);
  if (hasPendingPatch(installDir)) throw new FallbackError("A previous update still has recovery files.");
  // update-resume-v1: files staged for this same version by an earlier try are kept (checked again before use).
  const versionFile = path.join(staging, "version.txt");
  let sameVersion = false;
  try { sameVersion = fs.readFileSync(versionFile, "utf8") === manifest.version; } catch {}
  try {
    if (!sameVersion) fs.rmSync(staging, { recursive: true, force: true });
    fs.mkdirSync(path.join(staging, "files"), { recursive: true });
    fs.writeFileSync(versionFile, manifest.version);
  }
  catch { throw new FallbackError("The install folder is not writable without the installer."); }
  try {
    onStage("checking", 0);
    const local = await hashInstalled(resources, path.join(userData, "update-hash-cache.json"),
      { signal, onProgress: p => onStage("checking", p) });
    const plan = planPatch(skipOptional(manifest, local, wantedGroups), local);
    onStage("downloading", 0, plan.bytes);
    await downloadFiles(plan.download, path.join(staging, "files"),
      { fetchImpl, signal, repository, onProgress: p => onStage("downloading", p, plan.bytes) });
    signal?.throwIfAborted();
    // The helper runs outside app.asar, so it is copied out as a plain file.
    fs.writeFileSync(path.join(staging, "patch-apply.cjs"), asarFs.readFileSync(path.join(__dirname, "patch-apply.cjs")));
    const planFile = path.join(staging, "plan.json");
    fs.writeFileSync(planFile, JSON.stringify({ version: manifest.version, installDir, staging,
      replace: plan.download.map(f => f.path), remove: plan.remove,
      resultFile: path.join(userData, "update-result.json") }, null, 1));
    return { planFile, helper: path.join(staging, "patch-apply.cjs"), bytes: plan.bytes, files: plan.download.length };
  } catch (error) {
    // update-resume-v1: keep what was downloaded unless only the full installer can do this update.
    if (error instanceof FallbackError) { try { fs.rmSync(staging, { recursive: true, force: true, maxRetries: 3, retryDelay: 100 }); } catch {} }
    throw error;
  }
}

module.exports = {
  FallbackError, parseManifest, planPatch, smallest, skipOptional, groupRanges, hashInstalled, downloadFiles, downloadRanges, preparePatch,
  cleanStaging, hasPendingPatch, recoverInterruptedPatch, safeRelative, STAGING, unpackChecked, writeAtomic, sha256Async,
};

"use strict";
const fs = require("fs");
const path = require("path");
const crypto = require("crypto");
const { snapshot } = require("./skin-github.js");
const { validateIdentity, validateThumbnail } = require("./custom-skins.js");
const { check, validID, version } = require("./skin-files.js");
const ovskin = require("./ovskin-importer.js");

const CACHE_MS = 5 * 60 * 1000;
const THUMB_LIMIT = 8 * 1024 * 1024;
const MAX_DOWNLOAD = 256 * 1024 * 1024;
const MAX_CATALOG = 4 * 1024 * 1024;
const DEFAULT_CATALOG_URL = "https://raw.githubusercontent.com/unkwsr/open-aim/main/catalog.json";
const CATALOG_ENV = "OPENVAIM_CATALOG_URL";
const DOWNLOAD_HOSTS = new Set(["github.com", "objects.githubusercontent.com"]);
const WEAPONS = new Set("classic shorty frenzy ghost bandit sheriff stinger spectre bucky judge bulldog guardian warden phantom vandal marshal outlaw operator ares odin melee".split(" "));

let githubCache = null;
let pendingGithub = null;
let catalogCache = null;
let pendingCatalog = null;

const thumbnailFile = (row) =>
  row.files.find((f) => f.rel === "ui/thumbnail.png" && f.bytes <= THUMB_LIMIT) || null;

const isLoopback = (hostname) => /^(localhost|127\.0\.0\.1|\[::1\]|::1)$/i.test(hostname);

function parseUrl(value) {
  let url;
  try { url = new URL(String(value)); }
  catch { return null; }
  if (url.username || url.password) return null;
  return url;
}

function httpsUrl(value, { allowLoopback = false } = {}) {
  const url = parseUrl(value);
  if (!url) return null;
  if (url.protocol === "https:") return !url.port || url.port === "443" ? url : null;
  if (allowLoopback && url.protocol === "http:" && isLoopback(url.hostname)) return url;
  return null;
}

function isAllowedDownloadUrl(value, options = {}) {
  const url = httpsUrl(value, options);
  if (!url) return false;
  if (url.protocol === "http:") return true;
  const host = url.hostname.toLowerCase();
  if (!DOWNLOAD_HOSTS.has(host)) return false;
  if (host === "github.com") {
    return /^\/[A-Za-z0-9_.-]+\/[A-Za-z0-9_.-]+\/releases\/download\/[^\s]+$/.test(url.pathname);
  }
  return url.pathname.length > 1;
}

function isAllowedThumbnailUrl(value, options = {}) {
  return !!httpsUrl(value, options);
}

function catalogUrl(options = {}) {
  const value = options.catalogUrl || process.env[CATALOG_ENV] || DEFAULT_CATALOG_URL;
  const url = httpsUrl(value, { allowLoopback: options.allowLoopback });
  if (!url) throw Error("Invalid Community catalog URL");
  return url.href;
}

function normalizeWeaponName(weapon, name) {
  return (String(weapon || "") + String(name || "")).toLowerCase().replace(/[^a-z0-9]+/g, "");
}

async function readVariantNames(remote, row, signal) {
  const files = row.files.filter((f) => /^variants\/[^/]+\/variant\.json$/.test(f.rel) && f.bytes <= 65536);
  const docs = await Promise.all(files.map(async (file) => {
    try { return JSON.parse((await remote.read(row.id, file, signal)).toString("utf8").replace(/^\uFEFF/, "")); }
    catch { return null; }
  }));
  return docs
    .filter((doc) => doc?.version === 1 && typeof doc.name === "string" && doc.name.trim() &&
      doc.name.length <= 48 && !/[<>&"\\\x00-\x1f]/.test(doc.name))
    .map((doc) => doc.name.trim());
}

async function readManifest(remote, row, signal) {
  const file = row.files.find((f) => f.rel === "manifest.json");
  if (!file || file.bytes > 256 * 1024) return null;
  const text = (await remote.read(row.id, file, signal)).toString("utf8").replace(/^\uFEFF/, "");
  const manifest = JSON.parse(text);
  validateIdentity(manifest, row.id);
  return manifest;
}

async function buildGithub({ appVersion, reserved, fetchImpl, repository, branch }) {
  const errors = [];
  const remote = await snapshot({
    repository, branch, fetchImpl, signal: AbortSignal.timeout(15000),
    reject: (error) => errors.push(error.message),
  });
  const signal = AbortSignal.timeout(25000);
  const queue = remote.rows.filter((row) => !reserved.has(row.id));
  const entries = [];
  let incomplete = false;
  async function worker() {
    while (queue.length) {
      const row = queue.shift();
      try {
        const manifest = await readManifest(remote, row, signal);
        if (!manifest) { incomplete = true; continue; }
        if (version(manifest.minAppVersion ?? "0.0.0") > version(appVersion)) continue;
        entries.push({
          id: row.id, weapon: manifest.weapon, name: manifest.name,
          bytes: row.bytes, tree: row.tree, source: "github",
          variants: row.files.filter((f) => /^variants\/[^/]+\/variant\.json$/.test(f.rel)).length,
          variantNames: await readVariantNames(remote, row, signal),
          hasPreview: !!thumbnailFile(row),
        });
      } catch (error) { incomplete = true; errors.push(row.id + ": " + error.message); }
    }
  }
  await Promise.all(Array.from({ length: Math.min(queue.length, 4) }, worker));
  entries.sort((a, b) => a.name.localeCompare(b.name, "en", { sensitivity: "base" }));
  if (errors.length) console.warn("Community skins:", errors);
  return { at: Date.now(), remote, rows: remote.rows, entries, incomplete,
    repo: remote.repo, branch: remote.branch, commit: remote.commit };
}

function catalogList(data) {
  if (Array.isArray(data)) return data;
  if (data && Array.isArray(data.skins)) return data.skins;
  if (data && Array.isArray(data.entries)) return data.entries;
  return null;
}

function parseCatalogEntries(data, { allowLoopback = false } = {}) {
  const list = catalogList(data);
  if (!list) throw Error("Invalid catalog.json");
  const entries = [];
  const revoked = new Set();
  const errors = [];
  for (const raw of list) {
    if (!raw || typeof raw !== "object") { errors.push("Invalid catalog entry"); continue; }
    const id = raw.id;
    if (typeof id !== "string" || !validID(id)) { errors.push("Invalid catalog skin ID"); continue; }
    if (raw.revoked === true) { revoked.add(id); continue; }
    if (raw.revoked !== undefined && typeof raw.revoked !== "boolean") {
      errors.push(id + ": invalid revoked flag"); continue;
    }
    const name = typeof raw.name === "string" ? raw.name.trim() : "";
    if (!name || name.length > 80 || /[\x00-\x1f\x7f]/.test(name)) {
      errors.push(id + ": invalid name"); continue;
    }
    if (typeof raw.weapon !== "string" || !WEAPONS.has(raw.weapon)) {
      errors.push(id + ": invalid weapon"); continue;
    }
    const variants = Number.isInteger(raw.variants) && raw.variants >= 0 && raw.variants <= 256 ? raw.variants : 0;
    if (!Number.isSafeInteger(raw.bytes) || raw.bytes <= 0 || raw.bytes > MAX_DOWNLOAD) {
      errors.push(id + ": invalid byte size"); continue;
    }
    const digest = typeof raw.sha256 === "string" ? raw.sha256.toLowerCase() : "";
    if (!/^[0-9a-f]{64}$/.test(digest)) { errors.push(id + ": invalid SHA-256"); continue; }
    const packChecksum = typeof raw.packChecksum === "string" ? raw.packChecksum.toLowerCase() : "";
    if (!/^[0-9a-f]{16}$/.test(packChecksum)) { errors.push(id + ": invalid pack checksum"); continue; }
    let author = typeof raw.author === "string" ? raw.author.trim() : "";
    if (!author) author = "Unknown";
    if (author.length > 80 || /[\x00-\x1f\x7f]/.test(author)) {
      errors.push(id + ": invalid author"); continue;
    }
    if (!isAllowedDownloadUrl(raw.downloadUrl, { allowLoopback })) {
      errors.push(id + ": download URL is not allowed"); continue;
    }
    const thumbRaw = typeof raw.thumbnailUrl === "string" ? raw.thumbnailUrl.trim() : "";
    const thumbnailUrl = thumbRaw && isAllowedThumbnailUrl(thumbRaw, { allowLoopback }) ? thumbRaw : "";
    entries.push({
      id, name, weapon: raw.weapon, variants, bytes: raw.bytes,
      sha256: digest, packChecksum, author,
      downloadUrl: raw.downloadUrl, thumbnailUrl,
      source: "catalog", tree: "catalog:" + id,
      hasPreview: !!thumbnailUrl, variantNames: [],
    });
  }
  return { entries, revoked, errors };
}

async function fetchCatalog({ fetchImpl = globalThis.fetch, catalogUrl: urlOverride,
    allowLoopback = false, signal, timeoutMs = 12000 } = {}) {
  const url = catalogUrl({ catalogUrl: urlOverride, allowLoopback });
  const combined = signal ? AbortSignal.any([signal, AbortSignal.timeout(timeoutMs)]) : AbortSignal.timeout(timeoutMs);
  const response = await fetchImpl(url, {
    signal: combined, redirect: "error", cache: "no-store", credentials: "omit",
    headers: { "User-Agent": "openVaim-skin-catalog" },
  });
  if (response.status !== 200 || response.redirected || !response.body) {
    await response.body?.cancel();
    throw Error("Unexpected catalog response (HTTP " + response.status + ")");
  }
  const chunks = [];
  let total = 0;
  for await (const chunk of response.body) {
    combined.throwIfAborted();
    total += chunk.length;
    check(total <= MAX_CATALOG, "Community catalog is too large");
    chunks.push(Buffer.from(chunk));
  }
  let data;
  try { data = JSON.parse(Buffer.concat(chunks).toString("utf8").replace(/^\uFEFF/, "")); }
  catch { throw Error("Invalid catalog.json"); }
  const parsed = parseCatalogEntries(data, { allowLoopback });
  if (parsed.errors.length) console.warn("Community catalog:", parsed.errors);
  return { ...parsed, url };
}

function catalogCacheMatches(urlOverride, allowLoopback) {
  if (!catalogCache) return false;
  let url;
  try { url = catalogUrl({ catalogUrl: urlOverride, allowLoopback }); }
  catch { return false; }
  return catalogCache.url === url;
}

async function list({ appVersion, installed = [], reserved = new Set(), retry = false,
    canDownload = false, fetchImpl = globalThis.fetch, repository, branch,
    catalogUrl: urlOverride, allowLoopback = false } = {}) {
  let githubJob;
  if (!githubCache || retry || Date.now() - githubCache.at >= CACHE_MS) {
    const job = pendingGithub ??= buildGithub({ appVersion, reserved, fetchImpl, repository, branch })
      .finally(() => { pendingGithub = null; });
    githubJob = job.then((value) => { githubCache = value; return { ok: true, value }; },
      (error) => ({ ok: false, error: String(error?.message || error) }));
  } else {
    githubJob = Promise.resolve({ ok: true, value: githubCache });
  }
  let catalogJob;
  if (!catalogCacheMatches(urlOverride, allowLoopback) || retry || Date.now() - catalogCache.at >= CACHE_MS) {
    const job = pendingCatalog ??= fetchCatalog({ fetchImpl, catalogUrl: urlOverride, allowLoopback })
      .then((value) => {
        catalogCache = { at: Date.now(), ...value };
        return catalogCache;
      })
      .finally(() => { pendingCatalog = null; });
    catalogJob = job.then((value) => ({ ok: true, value }),
      (error) => ({ ok: false, error: String(error?.message || error) }));
  } else {
    catalogJob = Promise.resolve({ ok: true, value: catalogCache });
  }
  const [github, catalog] = await Promise.all([githubJob, catalogJob]);

  const githubEntries = github.ok ? github.value.entries : [];
  const catalogEntries = catalog.ok ? catalog.value.entries : [];
  const revoked = catalog.ok ? catalog.value.revoked : new Set();
  const merged = new Map();
  for (const entry of githubEntries) {
    if (revoked.has(entry.id) || reserved.has(entry.id)) continue;
    merged.set(entry.id, { ...entry, source: "github" });
  }
  for (const entry of catalogEntries) {
    if (reserved.has(entry.id)) continue;
    merged.set(entry.id, entry);
  }
  const have = new Set(installed);
  const skins = [...merged.values()]
    .sort((a, b) => a.name.localeCompare(b.name, "en", { sensitivity: "base" }) || a.id.localeCompare(b.id))
    .map((entry) => ({ ...entry, installed: have.has(entry.id) }));
  const offline = !github.ok && !catalog.ok;
  return {
    repo: github.ok ? github.value.repo : undefined,
    branch: github.ok ? github.value.branch : undefined,
    commit: github.ok ? github.value.commit : undefined,
    skins,
    offline, githubOffline: !github.ok, catalogOffline: !catalog.ok,
    incomplete: github.ok ? github.value.incomplete : false,
    catalogUrl: catalog.ok ? catalog.value.url : null,
    canDownload,
  };
}

async function preview(id, { allowLoopback = false, fetchImpl = globalThis.fetch } = {}) {
  if (typeof id !== "string") return null;
  const entry = catalogCache?.entries.find((item) => item.id === id);
  if (entry?.thumbnailUrl) {
    const url = httpsUrl(entry.thumbnailUrl, { allowLoopback });
    if (!url) return null;
    const response = await fetchImpl(url.href, {
      signal: AbortSignal.timeout(12000), redirect: "error", cache: "no-store", credentials: "omit",
      headers: { "User-Agent": "openVaim-skin-catalog" },
    });
    if (response.status !== 200 || response.redirected || !response.body) {
      await response.body?.cancel();
      return null;
    }
    const chunks = [];
    let total = 0;
    for await (const chunk of response.body) {
      total += chunk.length;
      if (total > THUMB_LIMIT) { await response.body.cancel?.(); return null; }
      chunks.push(Buffer.from(chunk));
    }
    const data = Buffer.concat(chunks);
    validateThumbnail(data);
    return data;
  }
  if (!githubCache) return null;
  const row = githubCache.rows.find((r) => r.id === id);
  const file = row && thumbnailFile(row);
  if (!file) return null;
  const data = await githubCache.remote.read(id, file, AbortSignal.timeout(12000));
  validateThumbnail(data);
  return data;
}

async function openDownloadResponse(value, { fetchImpl, signal, allowLoopback, validate, userAgent }) {
  let current = value;
  for (let i = 0; i <= 5; i++) {
    check(validate(current, { allowLoopback }), "Download URL is not allowed");
    const response = await fetchImpl(current, {
      signal, redirect: "manual", cache: "no-store", credentials: "omit",
      headers: { "User-Agent": userAgent },
    });
    if ([301, 302, 303, 307, 308].includes(response.status)) {
      const location = response.headers.get("location");
      await response.body?.cancel();
      check(location, "Invalid download redirect");
      current = new URL(location, current).href;
      check(i < 5, "Too many download redirects");
      continue;
    }
    return response;
  }
  throw Error("Too many download redirects");
}

async function downloadCatalogFile(entry, dest, { fetchImpl, signal, allowLoopback, onProgress }) {
  const response = await openDownloadResponse(entry.downloadUrl, {
    fetchImpl, signal, allowLoopback, validate: isAllowedDownloadUrl, userAgent: "openVaim-skin-catalog",
  });
  if (response.status !== 200 || response.redirected || !response.body) {
    await response.body?.cancel();
    throw Error("Unexpected skin response (HTTP " + response.status + ")");
  }
  const encoding = response.headers.get("content-encoding");
  const declared = Number(response.headers.get("content-length"));
  if (!encoding && Number.isFinite(declared) && declared > MAX_DOWNLOAD) {
    await response.body.cancel();
    throw Error("Skin package is too large (limit 256 MiB).");
  }
  const total = entry.bytes > 0 ? entry.bytes
    : (Number.isFinite(declared) && declared > 0 ? declared : MAX_DOWNLOAD);
  const fd = fs.openSync(dest, "wx");
  const hash = crypto.createHash("sha256");
  let done = 0;
  try {
    onProgress?.(0, total);
    for await (const chunk of response.body) {
      signal?.throwIfAborted();
      done += chunk.length;
      check(done <= MAX_DOWNLOAD, "Skin package is too large (limit 256 MiB).");
      hash.update(chunk);
      fs.writeSync(fd, chunk);
      onProgress?.(done, total);
    }
  } finally { fs.closeSync(fd); }
  return { bytes: done, sha256: hash.digest("hex") };
}

async function installCatalog(id, { root, stagingBase, reserved = new Set(), fetchImpl = globalThis.fetch,
    catalogUrl: urlOverride, allowLoopback = false, signal, onProgress,
    appVersion, repository, branch } = {}) {
  check(typeof id === "string" && validID(id), "Invalid skin ID");
  let cacheUrl = null;
  try { cacheUrl = catalogUrl({ catalogUrl: urlOverride, allowLoopback }); } catch {}
  if (!catalogCache || catalogCache.url !== cacheUrl) {
    const fetched = await fetchCatalog({ fetchImpl, catalogUrl: urlOverride, allowLoopback, signal });
    catalogCache = { at: Date.now(), ...fetched };
  }
  const entry = catalogCache.entries.find((item) => item.id === id);
  check(entry, "Skin is not available in the Community catalog.");
  check(!catalogCache.revoked?.has(id), "Skin is not available in the Community catalog.");
  check(!reserved.has(entry.id), "Skin ID is already installed or reserved: " + entry.id);
  check(root, "Skins folder is required");
  const target = path.join(root, entry.id);
  check(!fs.existsSync(target), "A skin with this ID already exists: " + entry.id);
  check(stagingBase, "Staging folder is required");
  const work = path.join(stagingBase, crypto.randomBytes(8).toString("hex"));
  const file = path.join(work, "package.ovskin");
  const unpackRoot = path.join(work, "unpacked");
  try {
    fs.mkdirSync(work, { recursive: true });
    const streamed = await downloadCatalogFile(entry, file, {
      fetchImpl, signal, allowLoopback, onProgress,
    });
    check(streamed.sha256 === entry.sha256, "SHA-256 mismatch");
    signal?.throwIfAborted();
    const buffer = fs.readFileSync(file);
    const meta = ovskin.validateArchive(buffer, {
      allowShaders: false, expectedSha256: entry.sha256, reserved,
      stageRoot: unpackRoot, marker: true, origin: "community", author: entry.author,
    });
    check(meta.id === entry.id, "Skin ID does not match the Community catalog entry.");
    check(meta.packChecksum === entry.packChecksum, "Skin pack checksum does not match the Community catalog entry.");
    signal?.throwIfAborted();
    ovskin.installStaged(unpackRoot, root, meta.id);
    return {
      id: meta.id, name: meta.name, weapon: meta.weapon,
      variants: meta.variants, variantNames: meta.variantNames,
      bytes: meta.archiveBytes, rawBytes: meta.rawBytes,
      sha256: meta.sha256, packChecksum: meta.packChecksum,
      author: entry.author, origin: "community", hasPreview: meta.hasPreview,
    };
  } finally {
    try { fs.rmSync(work, { recursive: true, force: true }); }
    catch (error) { console.warn("Community skin staging:", error.message); }
  }
}

module.exports = {
  list, preview, installCatalog, fetchCatalog, parseCatalogEntries,
  isAllowedDownloadUrl, isAllowedThumbnailUrl, normalizeWeaponName,
  catalogUrl, DEFAULT_CATALOG_URL, CATALOG_ENV, MAX_DOWNLOAD,
};

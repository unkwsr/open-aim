#!/usr/bin/env node
"use strict";
const fs = require("fs");
const os = require("os");
const path = require("path");
const crypto = require("crypto");
const ROOT = path.resolve(__dirname, "..", "..");
const APP = path.join(ROOT, "app");
const ovskin = require(path.join(APP, "ovskin-importer.js"));
const { reservedIds } = require(path.join(APP, "custom-skins.js"));
const {
  isAllowedDownloadUrl, isAllowedThumbnailUrl, normalizeWeaponName, MAX_DOWNLOAD,
} = require(path.join(APP, "community-skins.js"));

const sha256 = (data) => crypto.createHash("sha256").update(data).digest("hex");
const isLoopback = (hostname) => /^(localhost|127\.0\.0\.1|\[::1\]|::1)$/i.test(hostname);

function usage(message) {
  if (message) console.error("add-to-catalog: " + message);
  console.error("Usage: node tools/skin-catalog/add-to-catalog.cjs <url-or-file> <author> <catalog.json> [--download-url <url>] [--thumbnail-url <url>]");
  process.exitCode = 2;
}

function parseArgs(argv) {
  const positional = [];
  let downloadUrl = null, thumbnailUrl = null;
  for (let i = 0; i < argv.length; i++) {
    const arg = argv[i];
    if (arg === "--download-url") {
      downloadUrl = argv[++i];
      if (!downloadUrl) throw Error("--download-url needs a value");
    } else if (arg === "--thumbnail-url") {
      thumbnailUrl = argv[++i];
      if (!thumbnailUrl) throw Error("--thumbnail-url needs a value");
    } else if (arg === "--help" || arg === "-h") {
      usage();
      process.exit(0);
    } else if (arg.startsWith("--")) {
      throw Error("Unknown option: " + arg);
    } else {
      positional.push(arg);
    }
  }
  if (positional.length !== 3) throw Error("Expected <url-or-file> <author> <catalog.json>");
  return { source: positional[0], author: positional[1], catalogPath: positional[2], downloadUrl, thumbnailUrl };
}

function validateAuthor(value) {
  const author = String(value || "").trim();
  if (!author || author.length > 80 || /[\x00-\x1f\x7f]/.test(author)) {
    throw Error("Author name must be 1 to 80 plain-text characters");
  }
  return author;
}

async function fetchRemote(url) {
  let current = url;
  for (let i = 0; i <= 5; i++) {
    const parsed = new URL(current);
    const allowed = isAllowedDownloadUrl(current, { allowLoopback: true });
    if (!allowed) {
      const local = parsed.protocol === "http:" && isLoopback(parsed.hostname);
      if (!local) throw Error("URL must be an HTTPS GitHub release download");
    }
    const response = await fetch(current, {
      redirect: "manual", credentials: "omit", cache: "no-store",
      headers: { "User-Agent": "openVaim-skin-catalog" },
      signal: AbortSignal.timeout(120000),
    });
    if ([301, 302, 303, 307, 308].includes(response.status)) {
      const location = response.headers.get("location");
      await response.body?.cancel();
      if (!location) throw Error("Invalid download redirect");
      current = new URL(location, current).href;
      if (i === 5) throw Error("Too many download redirects");
      continue;
    }
    if (response.status !== 200 || !response.body) {
      await response.body?.cancel();
      throw Error("Unexpected download response (HTTP " + response.status + ")");
    }
    const encoding = response.headers.get("content-encoding");
    const declared = Number(response.headers.get("content-length"));
    if (!encoding && Number.isFinite(declared) && declared > MAX_DOWNLOAD) {
      await response.body.cancel();
      throw Error("Skin package is too large (limit 256 MiB).");
    }
    const chunks = [];
    let total = 0;
    for await (const chunk of response.body) {
      total += chunk.length;
      if (total > MAX_DOWNLOAD) throw Error("Skin package is too large (limit 256 MiB).");
      chunks.push(Buffer.from(chunk));
    }
    return { buffer: Buffer.concat(chunks), downloadUrl: current };
  }
  throw Error("Too many download redirects");
}

function readLocalFile(file) {
  const target = path.resolve(file);
  const stat = fs.lstatSync(target, { throwIfNoEntry: false });
  if (!stat?.isFile() || stat.isSymbolicLink()) throw Error("Not a .ovskin file: " + file);
  if (!/\.ovskin$/i.test(target)) throw Error("Not a .ovskin file: " + file);
  if (stat.size <= 0 || stat.size > MAX_DOWNLOAD) {
    throw Error("Skin package is empty or too large (limit 256 MiB).");
  }
  return fs.readFileSync(target);
}

function loadCatalog(file) {
  const target = path.resolve(file);
  if (!fs.existsSync(target)) return { target, doc: { version: 1, skins: [] }, list: null };
  let doc;
  try { doc = JSON.parse(fs.readFileSync(target, "utf8").replace(/^\uFEFF/, "")); }
  catch { throw Error("Invalid catalog.json"); }
  let list;
  if (Array.isArray(doc)) list = doc;
  else if (doc && Array.isArray(doc.skins)) list = doc.skins;
  else if (doc && Array.isArray(doc.entries)) list = doc.entries;
  else if (doc && typeof doc === "object") list = [];
  else throw Error("Invalid catalog.json");
  return { target, doc, list, key: Array.isArray(doc) ? null : (Array.isArray(doc.skins) ? "skins" : (Array.isArray(doc.entries) ? "entries" : "skins")) };
}

function rejectDuplicates(list, meta) {
  const key = normalizeWeaponName(meta.weapon, meta.name);
  for (const entry of list || []) {
    if (!entry || typeof entry !== "object") continue;
    const label = entry.id || "unknown";
    if (typeof entry.sha256 === "string" && entry.sha256.toLowerCase() === meta.sha256) {
      throw Error("Duplicate SHA-256: already in catalog as " + label);
    }
  }
  for (const entry of list || []) {
    if (!entry || typeof entry !== "object") continue;
    const label = entry.id || "unknown";
    if (typeof entry.packChecksum === "string" && entry.packChecksum.toLowerCase() === meta.packChecksum) {
      throw Error("Duplicate pack checksum: already in catalog as " + label);
    }
  }
  for (const entry of list || []) {
    if (!entry || typeof entry !== "object") continue;
    const label = entry.id || "unknown";
    if (key && normalizeWeaponName(entry.weapon, entry.name) === key) {
      throw Error("Duplicate weapon and name: already in catalog as " + label);
    }
  }
}

async function main(argv) {
  const options = parseArgs(argv);
  const author = validateAuthor(options.author);
  const remote = /^https?:\/\//i.test(options.source);
  let buffer, downloadUrl;
  if (remote) {
    const fetched = await fetchRemote(options.source);
    buffer = fetched.buffer;
    downloadUrl = options.downloadUrl || fetched.downloadUrl;
  } else {
    buffer = readLocalFile(options.source);
    const repo = /^[\w.-]+\/[\w.-]+$/.test(process.env.GITHUB_REPOSITORY || "")
      ? process.env.GITHUB_REPOSITORY : "unkwsr/open-aim";
    downloadUrl = options.downloadUrl ||
      "https://github.com/" + repo + "/releases/download/catalog/" + encodeURIComponent(path.basename(options.source));
  }
  if (!isAllowedDownloadUrl(downloadUrl, { allowLoopback: true })) {
    throw Error("downloadUrl must be an HTTPS GitHub release download URL");
  }
  const thumbnailUrl = options.thumbnailUrl || "";
  if (thumbnailUrl && !isAllowedThumbnailUrl(thumbnailUrl, { allowLoopback: true })) {
    throw Error("thumbnailUrl is not an allowed HTTPS image URL");
  }

  let reserved = new Set();
  try { reserved = reservedIds(APP, path.join(ROOT, "native")); } catch {}
  const stage = fs.mkdtempSync(path.join(os.tmpdir(), "ovskin-catalog-"));
  let meta;
  try {
    meta = ovskin.validateArchive(buffer, {
      allowShaders: false, expectedSha256: sha256(buffer), reserved, stageRoot: stage,
    });
  } finally {
    fs.rmSync(stage, { recursive: true, force: true });
  }

  const catalog = loadCatalog(options.catalogPath);
  rejectDuplicates(catalog.list, meta);
  const entry = {
    id: meta.id, name: meta.name, weapon: meta.weapon, variants: meta.variants,
    bytes: meta.archiveBytes, sha256: meta.sha256, packChecksum: meta.packChecksum,
    author, downloadUrl, thumbnailUrl,
  };
  if (Array.isArray(catalog.doc)) {
    catalog.doc.push(entry);
  } else {
    const key = catalog.key || "skins";
    if (!Array.isArray(catalog.doc[key])) catalog.doc[key] = [];
    if (catalog.doc.version === undefined) catalog.doc.version = 1;
    catalog.doc[key].push(entry);
  }
  fs.mkdirSync(path.dirname(catalog.target), { recursive: true });
  const tmp = catalog.target + ".tmp-" + process.pid;
  fs.writeFileSync(tmp, JSON.stringify(catalog.doc, null, 2) + "\n");
  fs.renameSync(tmp, catalog.target);
  console.log("Added " + meta.id + " (" + meta.name + ", " + meta.weapon + ") to " + catalog.target);
  console.log("SHA-256 " + meta.sha256);
  console.log("Pack checksum " + meta.packChecksum);
}

if (require.main === module) {
  main(process.argv.slice(2)).catch((error) => {
    if (error?.code === "ERR_INVALID_ARG_TYPE") usage(error.message);
    else {
      console.error("add-to-catalog: " + (error && error.message ? error.message : error));
      process.exitCode = 1;
    }
  });
}

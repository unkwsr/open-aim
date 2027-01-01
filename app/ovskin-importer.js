"use strict";
const fs = require("fs");
const path = require("path");
const zlib = require("zlib");
const crypto = require("crypto");
const { scan, validateIdentity, validateThumbnail } = require("./custom-skins.js");
const { check, safePath, validID } = require("./skin-files.js");

const MAX_FILES = 2048;
const MAX_TOTAL = 256 * 1024 * 1024;
const MAX_RATIO = 100;
const MAX_ARCHIVE = MAX_TOTAL + 16 * 1024 * 1024;
const MAX_PACK_RAW = 512 * 1024 * 1024;
const ZSTD_MAGIC = 0xfd2fb528;
const LOCAL_MARKER = ".openvaim-local.json";
const DOS_DATE = ((2026 - 1980) << 9) | (1 << 5) | 1;

const CRC_TABLE = new Uint32Array(256);
for (let n = 0; n < 256; n++) {
  let c = n;
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
  CRC_TABLE[n] = c >>> 0;
}
function crc32(buf) {
  let c = 0xffffffff;
  for (let i = 0; i < buf.length; i++) c = CRC_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}
const sha256 = (buf) => crypto.createHash("sha256").update(buf).digest("hex");
const isHlsl = (name) => /\.hlsl$/i.test(name);

function makeZip(entries, { storeHighRatio = false } = {}) {
  const parts = [], central = [];
  let offset = 0;
  for (const { name, data } of entries) {
    const nameBuf = Buffer.from(name, "utf8");
    const deflated = zlib.deflateRawSync(data, { level: 9 });
    const ratioOk = !storeHighRatio || data.length <= MAX_RATIO * Math.max(deflated.length, 1);
    const method = deflated.length < data.length && ratioOk ? 8 : 0;
    const body = method === 8 ? deflated : data;
    const crc = crc32(data);
    const local = Buffer.alloc(30);
    local.writeUInt32LE(0x04034b50, 0);
    local.writeUInt16LE(20, 4);
    local.writeUInt16LE(0x0800, 6);
    local.writeUInt16LE(method, 8);
    local.writeUInt16LE(DOS_DATE, 12);
    local.writeUInt32LE(crc, 14);
    local.writeUInt32LE(body.length, 18);
    local.writeUInt32LE(data.length, 22);
    local.writeUInt16LE(nameBuf.length, 26);
    const cd = Buffer.alloc(46);
    cd.writeUInt32LE(0x02014b50, 0);
    cd.writeUInt16LE(20, 4);
    cd.writeUInt16LE(20, 6);
    cd.writeUInt16LE(0x0800, 8);
    cd.writeUInt16LE(method, 10);
    cd.writeUInt16LE(DOS_DATE, 14);
    cd.writeUInt32LE(crc, 16);
    cd.writeUInt32LE(body.length, 20);
    cd.writeUInt32LE(data.length, 24);
    cd.writeUInt16LE(nameBuf.length, 28);
    cd.writeUInt32LE(offset, 42);
    parts.push(local, nameBuf, body);
    central.push(cd, nameBuf);
    offset += 30 + nameBuf.length + body.length;
  }
  const centralBuf = Buffer.concat(central);
  const eocd = Buffer.alloc(22);
  eocd.writeUInt32LE(0x06054b50, 0);
  eocd.writeUInt16LE(entries.length, 8);
  eocd.writeUInt16LE(entries.length, 10);
  eocd.writeUInt32LE(centralBuf.length, 12);
  eocd.writeUInt32LE(offset, 16);
  return Buffer.concat([...parts, centralBuf, eocd]);
}

function readZip(buf, { allowShaders = true } = {}) {
  check(Buffer.isBuffer(buf) && buf.length >= 22, "Not a zip archive (too short)");
  check(buf.length <= MAX_ARCHIVE, "Archive is too large");
  let eocd = -1;
  for (let i = buf.length - 22; i >= Math.max(0, buf.length - 22 - 65535); i--) {
    if (buf.readUInt32LE(i) === 0x06054b50) { eocd = i; break; }
  }
  check(eocd >= 0, "Not a zip archive (no end record)");
  const commentLen = buf.readUInt16LE(eocd + 20);
  check(eocd + 22 + commentLen === buf.length, "Trailing data after the archive");
  const count = buf.readUInt16LE(eocd + 10);
  const cdSize = buf.readUInt32LE(eocd + 12);
  const cdOffset = buf.readUInt32LE(eocd + 16);
  check(count > 0 && count <= MAX_FILES, "Invalid file count");
  check(cdOffset + cdSize <= buf.length, "Truncated central directory");
  const entries = [];
  let pos = cdOffset, total = 0;
  const seen = new Set();
  for (let i = 0; i < count; i++) {
    check(pos + 46 <= buf.length && buf.readUInt32LE(pos) === 0x02014b50, "Bad central directory entry");
    const flags = buf.readUInt16LE(pos + 8);
    const method = buf.readUInt16LE(pos + 10);
    const crc = buf.readUInt32LE(pos + 16);
    const csize = buf.readUInt32LE(pos + 20);
    const usize = buf.readUInt32LE(pos + 24);
    const nameLen = buf.readUInt16LE(pos + 28);
    const extraLen = buf.readUInt16LE(pos + 30);
    const entryCommentLen = buf.readUInt16LE(pos + 32);
    const localOffset = buf.readUInt32LE(pos + 42);
    check(pos + 46 + nameLen + extraLen + entryCommentLen <= buf.length, "Truncated entry name");
    check((flags & ~0x0800) === 0, "Unsupported zip flags (encrypted or data descriptor)");
    check(method === 0 || method === 8, "Unsupported compression method");
    const name = buf.toString("utf8", pos + 46, pos + 46 + nameLen);
    check(!seen.has(name.toLowerCase()) && safePath(name), "Bad or duplicate path: " + name);
    check(allowShaders || !isHlsl(name), "Shader files are not allowed: " + name);
    seen.add(name.toLowerCase());
    check(localOffset + 30 <= buf.length && buf.readUInt32LE(localOffset) === 0x04034b50, "Bad local header: " + name);
    check(buf.readUInt16LE(localOffset + 6) === flags, "Flags mismatch in local header: " + name);
    check(buf.readUInt16LE(localOffset + 8) === method, "Method mismatch in local header: " + name);
    check(buf.readUInt32LE(localOffset + 14) === crc && buf.readUInt32LE(localOffset + 18) === csize &&
      buf.readUInt32LE(localOffset + 22) === usize, "Size or CRC mismatch in local header: " + name);
    const localNameLen = buf.readUInt16LE(localOffset + 26);
    check(localOffset + 30 + localNameLen <= buf.length &&
      buf.toString("utf8", localOffset + 30, localOffset + 30 + localNameLen) === name,
      "Name mismatch in local header: " + name);
    const dataStart = localOffset + 30 + localNameLen + buf.readUInt16LE(localOffset + 28);
    check(dataStart + csize <= buf.length, "Truncated data: " + name);
    check(usize <= MAX_TOTAL - total, "Archive is too large: " + name);
    check(usize === 0 || usize <= MAX_RATIO * Math.max(csize, 1), "Compression ratio too high: " + name);
    let data;
    if (method === 0) data = buf.subarray(dataStart, dataStart + csize);
    else {
      try { data = zlib.inflateRawSync(buf.subarray(dataStart, dataStart + csize), { maxOutputLength: usize }); }
      catch (error) { throw Error("Bad compressed data in " + name + ": " + error.message); }
    }
    check(data.length === usize && crc32(data) === crc, "Checksum mismatch: " + name);
    total += data.length;
    entries.push({ name, data });
    pos += 46 + nameLen + extraLen + entryCommentLen;
  }
  return entries;
}

function inspectPack(buffer) {
  check(Buffer.isBuffer(buffer) && buffer.length >= 36, "Viewmodel pack is too short");
  let inner = buffer;
  let compressed = false;
  if (buffer.subarray(0, 8).toString("latin1") === "AIMVALZ1") {
    compressed = true;
    check(buffer.length >= 20, "Invalid compressed viewmodel header");
    const raw = buffer.readUInt32LE(8);
    const indexSize = buffer.readUInt32LE(12);
    check(raw >= 36 && raw <= MAX_PACK_RAW, "Invalid compressed viewmodel size");
    check(indexSize >= 2 && indexSize <= 65536 && buffer.length > 16 + indexSize,
      "Invalid compressed viewmodel index");
    let names;
    try { names = JSON.parse(buffer.toString("utf8", 16, 16 + indexSize)); }
    catch { throw Error("Invalid compressed viewmodel index"); }
    check(Array.isArray(names) && names.every((name) =>
      typeof name === "string" && name.length > 0 && Buffer.byteLength(name) <= 8192),
      "Invalid compressed viewmodel index");
    const frame = buffer.subarray(16 + indexSize);
    check(frame.length >= 4 && frame.readUInt32LE(0) === ZSTD_MAGIC,
      "Missing Zstandard frame in compressed viewmodel");
    try { inner = zlib.zstdDecompressSync(frame, { maxOutputLength: raw }); }
    catch (error) { throw Error("Bad compressed viewmodel data: " + error.message); }
    check(inner.length === raw, "Compressed viewmodel size mismatch");
  }
  check(inner.length >= 36 && inner.subarray(0, 8).toString("latin1") === "AIMVALPK",
    "Expected native viewmodel pack v1");
  check(inner.readUInt32LE(8) === 1, "Unsupported viewmodel pack version");
  check(inner.readBigUInt64LE(20) === BigInt(inner.length - 36), "Viewmodel pack payload size mismatch");
  const packChecksum = inner.readBigUInt64LE(28).toString(16).padStart(16, "0");
  return { packChecksum, compressed };
}

function packChecksumOf(buffer) {
  return inspectPack(buffer).packChecksum;
}

function variantNamesOf(entries) {
  return entries
    .filter((entry) => /^variants\/[^/]+\/variant\.json$/.test(entry.name))
    .map((entry) => {
      try {
        const doc = JSON.parse(entry.data.toString("utf8").replace(/^\uFEFF/, ""));
        return doc?.version === 1 && typeof doc.name === "string" && doc.name.trim() && doc.name.length <= 48 &&
          !/[<>&"\\\x00-\x1f]/.test(doc.name) ? doc.name.trim() : null;
      } catch { return null; }
    })
    .filter(Boolean);
}

function checkDeclaredFiles(map, declared, prefix, label) {
  for (const [local, spec] of Object.entries(declared || {})) {
    check(safePath(local), "Invalid manifest path: " + label + local);
    const data = map.get(prefix + local) || (prefix ? map.get(local) : null);
    check(data, "Manifest lists a missing file: " + label + local);
    check(data.length === spec?.bytes, "Manifest size mismatch: " + label + local);
    if (spec?.sha256 !== undefined) {
      check(sha256(data) === spec.sha256, "Manifest checksum mismatch: " + label + local);
    }
  }
}

function validateEntries(entries, { reserved = new Set() } = {}) {
  const map = new Map(entries.map((entry) => [entry.name, entry.data]));
  const manifestData = map.get("manifest.json");
  check(manifestData && manifestData.length <= 256 * 1024, "Missing manifest.json");
  const manifest = JSON.parse(manifestData.toString("utf8").replace(/^\uFEFF/, ""));
  check(typeof manifest.id === "string" && validID(manifest.id), "Invalid skin ID");
  validateIdentity(manifest, manifest.id);
  check(!reserved.has(manifest.id), "Skin ID is already installed or reserved: " + manifest.id);
  const packData = map.get("viewmodel/" + manifest.id + ".pack");
  check(packData, "Missing viewmodel/" + manifest.id + ".pack");
  const pack = inspectPack(packData);
  checkDeclaredFiles(map, manifest.files, "", "");
  const variantDirs = new Set();
  for (const name of map.keys()) {
    const m = /^variants\/([^/]+)\//.exec(name);
    if (m) variantDirs.add(m[1]);
  }
  for (const key of [...variantDirs].sort()) {
    const vpath = "variants/" + key + "/variant.json";
    const raw = map.get(vpath);
    check(raw && raw.length <= 65536, "Missing or oversized " + vpath);
    const doc = JSON.parse(raw.toString("utf8").replace(/^\uFEFF/, ""));
    check(doc?.version === 1 && typeof doc.name === "string" && doc.name.trim() && doc.name.length <= 48 &&
      !/[<>&"\\\x00-\x1f]/.test(doc.name), "Invalid variant label: " + vpath);
    check(doc.swatch === undefined ||
      (typeof doc.swatch === "string" && /^#[0-9a-f]{6}$/i.test(doc.swatch)), "Invalid swatch: " + vpath);
    checkDeclaredFiles(map, doc.files, "variants/" + key + "/", "variants/" + key + "/");
  }
  const thumb = map.get("ui/thumbnail.png");
  if (thumb) validateThumbnail(thumb);
  return { manifest, packChecksum: pack.packChecksum };
}

function readLocalMarker(dir) {
  try {
    const stat = fs.lstatSync(dir, { throwIfNoEntry: false });
    if (!stat?.isDirectory() || stat.isSymbolicLink()) return null;
    const p = path.join(dir, LOCAL_MARKER);
    const mstat = fs.lstatSync(p, { throwIfNoEntry: false });
    if (!mstat?.isFile() || mstat.isSymbolicLink() || mstat.size > 4096) return null;
    const doc = JSON.parse(fs.readFileSync(p, "utf8").replace(/^\uFEFF/, ""));
    return doc && doc.version === 1 && typeof doc.id === "string" && validID(doc.id) &&
      /^[0-9a-f]{64}$/.test(doc.sha256 || "") &&
      (doc.origin === undefined || doc.origin === "local" || doc.origin === "community") &&
      (doc.packChecksum === undefined || /^[0-9a-f]{16}$/.test(doc.packChecksum)) &&
      (doc.author === undefined || (typeof doc.author === "string" && doc.author.length <= 80)) ? doc : null;
  } catch { return null; }
}

function writeLocalMarker(dir, marker) {
  fs.writeFileSync(path.join(dir, LOCAL_MARKER),
    JSON.stringify({ version: 1, ...marker }, null, 2) + "\n", { flag: "wx" });
}

function isLocalSkin(root, id) {
  return typeof id === "string" && validID(id) && !!readLocalMarker(path.join(root, id));
}

function listLocalSkins(root) {
  const out = [];
  let names = [];
  try { names = fs.readdirSync(root, { withFileTypes: true }).filter((d) => d.isDirectory()).map((d) => d.name).sort(); }
  catch { return out; }
  for (const id of names) {
    const dir = path.join(root, id);
    const marker = readLocalMarker(dir);
    if (!marker || marker.id !== id) continue;
    try {
      const manifest = JSON.parse(fs.readFileSync(path.join(dir, "manifest.json"), "utf8").replace(/^\uFEFF/, ""));
      validateIdentity(manifest, id);
      const folders = fs.existsSync(path.join(dir, "variants"))
        ? fs.readdirSync(path.join(dir, "variants"), { withFileTypes: true }).filter((d) => d.isDirectory()).map((d) => d.name)
        : [];
      const variantEntries = folders
        .map((key) => {
          try {
            return { name: "variants/" + key + "/variant.json", data: fs.readFileSync(path.join(dir, "variants", key, "variant.json")) };
          } catch { return null; }
        }).filter(Boolean);
      let bytes = 0;
      const walk = (folder) => {
        for (const d of fs.readdirSync(folder, { withFileTypes: true })) {
          const p = path.join(folder, d.name);
          if (d.isDirectory()) walk(p);
          else if (d.isFile() && d.name !== LOCAL_MARKER) bytes += fs.statSync(p).size;
        }
      };
      try { walk(dir); } catch {}
      out.push({
        id, name: manifest.name, weapon: manifest.weapon, bytes,
        variants: variantEntries.length, variantNames: variantNamesOf(variantEntries),
        hasPreview: fs.existsSync(path.join(dir, "ui", "thumbnail.png")),
        local: true, installed: true, origin: marker.origin || "local",
        sha256: marker.sha256, packChecksum: marker.packChecksum || null,
        author: marker.author || null, installedAt: marker.installedAt || null,
      });
    } catch {}
  }
  return out;
}

function localPreview(root, id) {
  if (typeof id !== "string" || !validID(id)) return null;
  const dir = path.join(root, id);
  if (!readLocalMarker(dir)) return null;
  const p = path.join(dir, "ui", "thumbnail.png");
  const stat = fs.lstatSync(p, { throwIfNoEntry: false });
  if (!stat?.isFile() || stat.isSymbolicLink() || stat.size > 8 * 1024 * 1024) return null;
  const data = fs.readFileSync(p);
  validateThumbnail(data);
  return data;
}

function validateArchive(buffer, { allowShaders = false, expectedSha256 = null, reserved = new Set(),
    stageRoot, marker = true, origin = "local", author = null } = {}) {
  check(Buffer.isBuffer(buffer) && buffer.length > 0, "Empty archive");
  const digest = sha256(buffer);
  if (expectedSha256 !== null && expectedSha256 !== undefined) {
    check(typeof expectedSha256 === "string" && /^[0-9a-f]{64}$/i.test(expectedSha256), "Invalid expected SHA-256");
    check(digest === expectedSha256.toLowerCase(), "SHA-256 mismatch");
  }
  const entries = readZip(buffer, { allowShaders });
  const { manifest, packChecksum } = validateEntries(entries, { reserved });
  check(stageRoot, "A staging folder is required");
  const skinDir = path.join(stageRoot, manifest.id);
  check(!fs.existsSync(stageRoot) || !fs.existsSync(skinDir), "Staging folder is not empty");
  fs.mkdirSync(skinDir, { recursive: true });
  for (const { name, data } of entries) {
    const out = path.join(skinDir, ...name.split("/"));
    const rel = path.relative(skinDir, out);
    check(rel && !rel.startsWith("..") && !path.isAbsolute(rel), "Unsafe path: " + name);
    fs.mkdirSync(path.dirname(out), { recursive: true });
    fs.writeFileSync(out, data, { flag: "wx" });
  }
  const variantNames = variantNamesOf(entries);
  if (marker) {
    const data = { id: manifest.id, sha256: digest, origin: origin === "community" ? "community" : "local",
      packChecksum, installedAt: new Date().toISOString() };
    if (author) data.author = author;
    writeLocalMarker(skinDir, data);
  }
  const report = scan(stageRoot, reserved);
  check(!report.errors.length, "Skin validation failed: " + (report.errors[0] || manifest.id));
  check(!report.warnings.length, "Skin warning: " + (report.warnings[0]?.reason || manifest.id));
  check(report.list[0]?.id === manifest.id, "Skin validation failed: " + manifest.id);
  return {
    id: manifest.id, name: manifest.name, weapon: manifest.weapon,
    variants: variantNames.length, variantNames,
    files: entries.length, archiveBytes: buffer.length,
    rawBytes: entries.reduce((sum, entry) => sum + entry.data.length, 0),
    hasPreview: entries.some((entry) => entry.name === "ui/thumbnail.png"),
    sha256: digest, packChecksum, stagedDir: skinDir,
  };
}

function installStaged(stagedRoot, targetRoot, id) {
  check(typeof id === "string" && validID(id), "Invalid skin ID");
  const src = path.join(stagedRoot, id);
  const marker = readLocalMarker(src);
  check(marker && marker.id === id, "Staged skin is missing its local marker");
  const rootStat = fs.lstatSync(targetRoot, { throwIfNoEntry: false });
  check(rootStat?.isDirectory() && !rootStat.isSymbolicLink(), "Skins folder is unsafe");
  const dst = path.join(targetRoot, id);
  check(!fs.existsSync(dst), "A skin with this ID already exists: " + id);
  fs.renameSync(src, dst);
  return dst;
}

function uninstallLocal(targetRoot, id, trashRoot) {
  check(typeof id === "string" && validID(id), "Invalid skin ID");
  const dir = path.join(targetRoot, id);
  const stat = fs.lstatSync(dir, { throwIfNoEntry: false });
  check(stat?.isDirectory() && !stat.isSymbolicLink(), "Skin is not installed");
  const marker = readLocalMarker(dir);
  check(marker && marker.id === id, "Only local .ovskin skins can be uninstalled here.");
  fs.mkdirSync(trashRoot, { recursive: true });
  const trash = path.join(trashRoot, id + "-" + crypto.randomBytes(6).toString("hex"));
  fs.renameSync(dir, trash);
  try { fs.rmSync(trash, { recursive: true, force: true }); }
  catch (error) { console.warn("Local skin trash:", error.message); }
  return true;
}

module.exports = {
  MAX_FILES, MAX_TOTAL, MAX_RATIO, LOCAL_MARKER,
  makeZip, readZip, validateEntries, validateArchive, sha256, crc32,
  inspectPack, packChecksumOf, packChecksum: packChecksumOf,
  readLocalMarker, writeLocalMarker, isLocalSkin, listLocalSkins, localPreview,
  installStaged, uninstallLocal,
};

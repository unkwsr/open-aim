// Inventory and validation shared by direct GitHub sync and the local preflight.
"use strict";
const fs = require("node:fs");
const path = require("node:path");
const crypto = require("node:crypto");
const MAX_SKIN = 256 * 1024 * 1024;
const MAX_INDEX = 256 * 1024;
const receipt = ".openvaim-managed.json";
const device = /^(con|prn|aux|nul|com\d|lpt\d)(\.|$)/i;
function check(ok, message) {
  if (!ok) throw new Error(message);
}
function validID(id) {
  return typeof id === "string" && /^[a-z0-9][a-z0-9_-]{0,63}$/.test(id) &&
    !id.includes("--") && !id.startsWith("default-") && !device.test(id);
}
function safeDir(rel) {
  return typeof rel === "string" && rel.length < 180 && safePath(rel + "/a.json");
}
function safePath(rel) {
  return typeof rel === "string" && rel.length <= 180 &&
    /^(manifest\.json|vfx\.json|(?:audio|effects|ui|viewmodel|sight|variants)\/.+\.(?:json|png|bin|hlsl|wav|pack))$/.test(rel) &&
    rel.split("/").every(part => /^[a-z0-9_-][a-z0-9._-]*$/i.test(part) && !part.endsWith(".") && !device.test(part));
}
// Keep the original length-prefixed digest for existing ownership receipts.
function header(files) {
  check(Array.isArray(files) && files.length > 0 && files.length <= 2048, "Invalid file count");
  let total = 0;
  const seen = new Set();
  for (const pair of files) {
    check(Array.isArray(pair) && pair.length === 2, "Invalid file entry");
    const [rel, size] = pair;
    check(safePath(rel) && !seen.has(rel.toLowerCase()), "Invalid or duplicate skin path");
    seen.add(rel.toLowerCase());
    check(Number.isSafeInteger(size) && size > 0 && (total += size) <= MAX_SKIN, "Invalid file size");
  }
  check(seen.has("manifest.json"), "Missing skin manifest");
  const index = Buffer.from(JSON.stringify(files));
  check(index.length <= MAX_INDEX && total + 4 + index.length <= MAX_SKIN, "Skin too large");
  const prefix = Buffer.alloc(4);
  prefix.writeUInt32LE(index.length);
  return Buffer.concat([prefix, index]);
}
function entries(dir) {
  const files = [];
  function visit(base, prefix) {
    const stat = fs.lstatSync(base);
    check(stat.isDirectory() && !stat.isSymbolicLink() && prefix.length <= 180, "Invalid skin directory");
    const names = fs.readdirSync(base);
    check(names.length, "Empty skin subfolder");
    for (const name of names) {
      const rel = prefix + name;
      if (rel === receipt) {
        check(fs.lstatSync(path.join(dir,name)).isFile(), "Invalid receipt");
        continue;
      }
      const file = path.join(base, name);
      const st = fs.lstatSync(file);
      check(!st.isSymbolicLink(), "Links cannot be published");
      if (st.isDirectory()) {
        check(safeDir(rel), "Unsupported skin directory: " + rel);
        visit(file, rel + "/");
      }
      else {
        check(st.isFile() && safePath(rel), "Unsupported skin file: " + rel);
        files.push([rel, st.size]);
      }
    }
  }
  visit(dir, "");
  return files.sort(([a], [b]) => a < b ? -1 : a > b ? 1 : 0);
}

function blobHash(size) {
  // Git blob IDs allow file-level comparisons without a separate published index.
  return crypto.createHash("sha1").update("blob " + size + "\0");
}
async function readTree(dir) {
  const files = entries(dir);
  const h = crypto.createHash("sha256").update(header(files));
  const blobs = new Map();
  for (const [rel, size] of files) {
    let bytes = 0;
    const git = blobHash(size), sha = crypto.createHash("sha256");
    for await (const chunk of fs.createReadStream(path.join(dir, rel), { highWaterMark: 1024 * 1024 })) {
      bytes += chunk.length;
      check(bytes <= size, "Skin changed during read");
      h.update(chunk);
      git.update(chunk);
      sha.update(chunk);
    }
    check(bytes === size, "Short skin file");
    blobs.set(rel, { bytes, sha256:sha.digest("hex"), oid:git.digest("hex") });
  }
  return { sha256:h.digest("hex"), blobs };
}
function version(s) {
  check(typeof s === "string" && /^\d{1,6}\.\d{1,6}\.\d{1,6}$/.test(s), "Invalid game version");
  return s.split(".").reduce((v, n) => v * 1000000n + BigInt(n), 0n);
}
function validateManifests(dir, tree) {
  // Some early skins omit optional files from these maps. Verify every declared hash.
  for (const [rel, info] of tree.blobs) {
    if (rel !== "manifest.json" && !/^variants\/[^/]+\/variant\.json$/.test(rel)) continue;
    check(info.bytes <= 256 * 1024, "Oversized manifest");
    const prefix = rel.slice(0, rel.lastIndexOf("/") + 1);
    const doc = JSON.parse(fs.readFileSync(path.join(dir, rel), "utf8").replace(/^\uFEFF/,""));
    if (doc.minAppVersion !== undefined) version(doc.minAppVersion);
    for (const [local, spec] of Object.entries(doc.files || {})) {
      const file = tree.blobs.get(prefix + local);
      check(file && file.bytes === spec?.bytes && file.sha256 === spec?.sha256,
        "Manifest checksum mismatch: " + prefix + local);
    }
  }
}
module.exports = { check, validID, safePath, safeDir, version, blobHash, header, readTree, validateManifests, receipt };

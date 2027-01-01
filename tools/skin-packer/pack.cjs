#!/usr/bin/env node
"use strict";
const fs = require("fs");
const os = require("os");
const path = require("path");
const APP = path.join(__dirname, "..", "..", "app");
const { check, readTree, validateManifests, validID } = require(path.join(APP, "skin-files.js"));
const { validateIdentity, validateThumbnail, reservedIds } = require(path.join(APP, "custom-skins.js"));
const { makeZip, validateArchive, sha256, MAX_FILES } = require(path.join(APP, "ovskin-importer.js"));

async function pack(folder, out) {
  const dir = path.resolve(folder);
  const id = path.basename(dir);
  check(validID(id), "Folder name is not a valid skin ID: " + id);
  const tree = await readTree(dir);
  validateManifests(dir, tree);
  check(tree.blobs.size <= MAX_FILES, "Too many files");
  const manifest = JSON.parse(fs.readFileSync(path.join(dir, "manifest.json"), "utf8").replace(/^\uFEFF/, ""));
  validateIdentity(manifest, id);
  check(tree.blobs.has("viewmodel/" + id + ".pack"), "Missing viewmodel/" + id + ".pack");
  if (tree.blobs.has("ui/thumbnail.png")) validateThumbnail(fs.readFileSync(path.join(dir, "ui", "thumbnail.png")));
  const names = [...tree.blobs.keys()].sort((a, b) => (a === "manifest.json" ? -1 : b === "manifest.json" ? 1 : a < b ? -1 : a > b ? 1 : 0));
  const entries = names.map((name) => ({ name, data: fs.readFileSync(path.join(dir, name)) }));
  const archive = makeZip(entries, { storeHighRatio: true });
  const target = path.resolve(out || id + ".ovskin");
  fs.writeFileSync(target, archive);
  const digest = sha256(archive);
  fs.writeFileSync(target + ".sha256", digest + "  " + path.basename(target) + "\n");
  return { id, name: manifest.name, weapon: manifest.weapon, files: entries.length,
    raw: entries.reduce((sum, entry) => sum + entry.data.length, 0), archive: archive.length,
    sha256: digest, target, sidecar: target + ".sha256" };
}

function expectedSha(file, explicit) {
  if (explicit !== undefined) {
    check(typeof explicit === "string" && /^[0-9a-f]{64}$/i.test(explicit), "Invalid --sha256 value");
    return explicit.toLowerCase();
  }
  const sidecar = file + ".sha256";
  if (!fs.existsSync(sidecar)) return null;
  const first = (fs.readFileSync(sidecar, "utf8").trim().split(/\s+/)[0]) || "";
  check(/^[0-9a-f]{64}$/i.test(first), "Invalid sidecar SHA-256: " + sidecar);
  return first.toLowerCase();
}

function inspect(file, explicit) {
  const target = path.resolve(file);
  const buffer = fs.readFileSync(target);
  const expected = expectedSha(target, explicit);
  const staged = fs.mkdtempSync(path.join(os.tmpdir(), "ovskin-check-"));
  try {
    const root = path.resolve(__dirname, "..", "..");
    let reserved;
    try { reserved = reservedIds(path.join(root, "app"), path.join(root, "native")); } catch { reserved = new Set(); }
    const info = validateArchive(buffer, { allowShaders: true, expectedSha256: expected, reserved, stageRoot: staged });
    return { ...info, sha256Verified: expected !== null };
  } finally {
    fs.rmSync(staged, { recursive: true, force: true });
  }
}

const args = process.argv.slice(2);
const mb = (bytes) => (bytes / 1048576).toFixed(2) + " MiB";
(async () => {
  try {
    if (args[0] === "--check") {
      check(args[1], "Usage: pack.cjs --check <file.ovskin> [--sha256 <hex>]");
      const shaIndex = args.indexOf("--sha256");
      const explicit = shaIndex >= 0 ? args[shaIndex + 1] : undefined;
      check(shaIndex < 0 || explicit, "--sha256 needs a hex value");
      const info = inspect(args[1], explicit);
      console.log(`OK ${args[1]}: ${info.id} (${info.name}, ${info.weapon}), ${info.files} files, ${mb(info.rawBytes)} raw`);
      console.log(`SHA-256 ${info.sha256}${info.sha256Verified ? " (matches expected)" : " (no sidecar or --sha256 given)"}`);
    } else {
      check(args[0], "Usage: pack.cjs <skin-folder> [--out <file.ovskin>] | --check <file.ovskin> [--sha256 <hex>]");
      const outIndex = args.indexOf("--out");
      const out = outIndex >= 0 ? args[outIndex + 1] : undefined;
      check(outIndex < 0 || out, "--out needs a file path");
      const info = await pack(args[0], out);
      console.log(`Packed ${info.id} (${info.name}, ${info.weapon}): ${info.files} files, ${mb(info.raw)} raw -> ${mb(info.archive)}`);
      console.log(`Written ${info.target}`);
      console.log(`SHA-256 ${info.sha256}`);
      console.log(`Sidecar ${info.sidecar}`);
    }
  } catch (error) {
    console.error("pack: " + (error && error.message ? error.message : error));
    process.exitCode = 1;
  }
})();

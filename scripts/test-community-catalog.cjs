const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const http = require("node:http");
const zlib = require("node:zlib");
const crypto = require("node:crypto");
const { execFile } = require("node:child_process");
const { promisify } = require("node:util");
const importer = require("../app/ovskin-importer.js");
const catalog = require("../app/community-skins.js");
const { scan } = require("../app/custom-skins.js");
const runExecFile = promisify(execFile);
const CLI = path.join(__dirname, "..", "tools", "skin-catalog", "add-to-catalog.cjs");

const sha256 = (data) => crypto.createHash("sha256").update(data).digest("hex");
const json = (obj) => Buffer.from(JSON.stringify(obj));

function tempDir(t, prefix = "openvaim-catalog-") {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), prefix));
  t.after(() => {
    assert.equal(path.dirname(root), path.resolve(os.tmpdir()));
    assert.ok(path.basename(root).startsWith(prefix));
    fs.rmSync(root, { recursive: true, force: true });
  });
  return root;
}

function pngBytes() {
  const png = Buffer.alloc(32);
  Buffer.from("89504e470d0a1a0a", "hex").copy(png, 0);
  png.writeUInt32BE(13, 8);
  png.write("IHDR", 12, "ascii");
  png.writeUInt32BE(64, 16);
  png.writeUInt32BE(64, 20);
  return png;
}

function packBytes(id, checksumHex) {
  const inner = Buffer.alloc(92);
  inner.write("AIMVALPK", 0, "latin1");
  inner.writeUInt32LE(1, 8);
  inner.writeBigUInt64LE(0x0102030405060708n, 12);
  inner.writeBigUInt64LE(BigInt(inner.length - 36), 20);
  inner.writeBigUInt64LE(BigInt("0x" + checksumHex), 28);
  const frame = zlib.zstdCompressSync(inner);
  const names = Buffer.from(JSON.stringify(["aim-viewmodel/" + id + ".bin", "aim-viewmodel/" + id + ".json"]));
  const pack = Buffer.alloc(16 + names.length + frame.length);
  pack.write("AIMVALZ1", 0, "ascii");
  pack.writeUInt32LE(inner.length, 8);
  pack.writeUInt32LE(names.length, 12);
  names.copy(pack, 16);
  frame.copy(pack, 16 + names.length);
  return pack;
}

function skinSpec({ id, name, weapon = "vandal", checksum = "a1b2c3d4e5f60718", variants = 1 } = {}) {
  id = id || "remote-demo-vandal";
  name = name || "Remote Demo";
  const pack = packBytes(id, checksum);
  const manifest = {
    id, version: 1, weapon, name,
    files: { ["viewmodel/" + id + ".pack"]: { bytes: pack.length, sha256: sha256(pack) } },
  };
  const files = {
    "manifest.json": json(manifest),
    ["viewmodel/" + id + ".pack"]: pack,
    "ui/thumbnail.png": pngBytes(),
  };
  if (variants > 0) files["variants/blue/variant.json"] = json({ version: 1, name: "Blue" });
  const buffer = importer.makeZip(Object.entries(files).map(([entryName, data]) => ({ name: entryName, data })));
  return { id, name, weapon, checksum, variants, files, buffer, bytes: buffer.length,
    sha256: sha256(buffer), packChecksum: checksum };
}

function catalogEntry(skin, base, overrides = {}) {
  return {
    id: skin.id, name: skin.name, weapon: skin.weapon, variants: skin.variants,
    bytes: skin.bytes, sha256: skin.sha256, packChecksum: skin.packChecksum,
    author: "Tester", downloadUrl: base + "/skins/" + encodeURIComponent(skin.id + ".ovskin"),
    thumbnailUrl: "", ...overrides,
  };
}

async function withServer(t, handler) {
  const server = http.createServer(handler);
  await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
  const { port } = server.address();
  t.after(() => new Promise((resolve) => server.close(resolve)));
  return "http://127.0.0.1:" + port;
}

function localFetch(base) {
  return (url, init) => {
    const parsed = new URL(String(url));
    if (parsed.origin !== base) return Promise.reject(new Error("offline test"));
    return fetch(url, init);
  };
}

function sendJson(res, value) {
  res.writeHead(200, { "content-type": "application/json" });
  res.end(JSON.stringify(value));
}

async function runCli(args) {
  try {
    const { stdout, stderr } = await runExecFile(process.execPath, [CLI, ...args], { encoding: "utf8" });
    return { ok: true, stdout, stderr };
  } catch (error) {
    return { ok: false, stdout: String(error.stdout || ""), stderr: String(error.stderr || ""), status: error.code };
  }
}

test("download URL allowlist accepts only HTTPS GitHub release downloads", () => {
  assert.equal(catalog.isAllowedDownloadUrl("https://github.com/unkwsr/open-aim/releases/download/v1/skin.ovskin"), true);
  assert.equal(catalog.isAllowedDownloadUrl("https://objects.githubusercontent.com/github-production-release-asset/x?download=1"), true);
  assert.equal(catalog.isAllowedDownloadUrl("http://github.com/unkwsr/open-aim/releases/download/v1/skin.ovskin"), false);
  assert.equal(catalog.isAllowedDownloadUrl("https://evil.example/skin.ovskin"), false);
  assert.equal(catalog.isAllowedDownloadUrl("https://github.com/unkwsr/open-aim/raw/main/skin.ovskin"), false);
  assert.equal(catalog.isAllowedDownloadUrl("http://127.0.0.1:1234/skin.ovskin", { allowLoopback: true }), true);
  assert.equal(catalog.normalizeWeaponName("Vandal", "Primordium Vandal"), "vandalprimordiumvandal");
});

test("downloads and installs a valid remote .ovskin from catalog.json", async (t) => {
  const root = tempDir(t);
  const skin = skinSpec({ id: "remote-demo-vandal", name: "Remote Demo" });
  let base = "";
  base = await withServer(t, (req, res) => {
    const pathname = new URL(req.url, "http://127.0.0.1").pathname;
    if (pathname === "/catalog.json") return sendJson(res, { version: 1, skins: [catalogEntry(skin, base)] });
    if (pathname === "/skins/" + skin.id + ".ovskin") {
      res.writeHead(200, { "content-type": "application/octet-stream" });
      res.end(skin.buffer);
      return;
    }
    res.writeHead(404);
    res.end();
  });
  const fetchImpl = localFetch(base);
  const catalogUrl = base + "/catalog.json";
  const list = await catalog.list({
    appVersion: "1.6.2", installed: [], reserved: new Set(), retry: true, canDownload: true,
    fetchImpl, catalogUrl, allowLoopback: true,
  });
  assert.equal(list.offline, false);
  assert.equal(list.catalogOffline, false);
  const entry = list.skins.find((item) => item.id === skin.id);
  assert.ok(entry, "catalog entry should be listed");
  assert.equal(entry.source, "catalog");
  assert.equal(entry.author, "Tester");
  assert.equal(entry.sha256, skin.sha256);
  assert.equal(entry.packChecksum, skin.packChecksum);
  assert.equal(entry.variants, 1);

  const targetRoot = path.join(root, "CustomSkins");
  fs.mkdirSync(targetRoot);
  const stagingBase = path.join(root, ".ovskin-staging");
  const progress = [];
  const result = await catalog.installCatalog(skin.id, {
    root: targetRoot, stagingBase, reserved: new Set(), fetchImpl, catalogUrl, allowLoopback: true,
    onProgress: (done, total) => progress.push([done, total]),
  });
  assert.equal(result.id, skin.id);
  assert.equal(result.origin, "community");
  assert.equal(result.packChecksum, skin.packChecksum);
  assert.equal(result.sha256, skin.sha256);
  assert.ok(progress.length >= 2);
  assert.equal(progress.at(-1)[0], skin.bytes);
  const installed = path.join(targetRoot, skin.id);
  assert.ok(fs.existsSync(path.join(installed, "manifest.json")));
  const marker = importer.readLocalMarker(installed);
  assert.equal(marker.origin, "community");
  assert.equal(marker.author, "Tester");
  assert.equal(marker.packChecksum, skin.packChecksum);
  assert.equal(importer.isLocalSkin(targetRoot, skin.id), true);
  const localList = importer.listLocalSkins(targetRoot);
  assert.equal(localList.length, 1);
  assert.equal(localList[0].origin, "community");
  const report = scan(targetRoot, new Set());
  assert.deepEqual(report.errors, []);
  assert.deepEqual(report.warnings, []);
  assert.deepEqual(fs.existsSync(stagingBase) ? fs.readdirSync(stagingBase) : [], []);
  importer.uninstallLocal(targetRoot, skin.id, path.join(root, ".ovskin-trash"));
  assert.equal(fs.existsSync(installed), false);
});

test("rejects a tampered .ovskin whose SHA-256 does not match the catalog pin", async (t) => {
  const root = tempDir(t);
  const skin = skinSpec({ id: "tamper-demo-vandal", name: "Tamper Demo" });
  const tampered = Buffer.from(skin.buffer);
  tampered[Math.floor(tampered.length / 2)] ^= 0xff;
  let base = "";
  base = await withServer(t, (req, res) => {
    const pathname = new URL(req.url, "http://127.0.0.1").pathname;
    if (pathname === "/catalog.json") return sendJson(res, { version: 1, skins: [catalogEntry(skin, base)] });
    if (pathname === "/skins/" + skin.id + ".ovskin") {
      res.writeHead(200, { "content-type": "application/octet-stream" });
      res.end(tampered);
      return;
    }
    res.writeHead(404);
    res.end();
  });
  const fetchImpl = localFetch(base);
  const catalogUrl = base + "/catalog.json";
  const targetRoot = path.join(root, "CustomSkins");
  fs.mkdirSync(targetRoot);
  const stagingBase = path.join(root, ".ovskin-staging");
  const list = await catalog.list({
    appVersion: "1.6.2", installed: [], reserved: new Set(), retry: true, canDownload: true,
    fetchImpl, catalogUrl, allowLoopback: true,
  });
  assert.ok(list.skins.some((item) => item.id === skin.id));
  await assert.rejects(() => catalog.installCatalog(skin.id, {
    root: targetRoot, stagingBase, reserved: new Set(), fetchImpl, catalogUrl, allowLoopback: true,
  }), /SHA-256 mismatch/);
  assert.equal(fs.existsSync(path.join(targetRoot, skin.id)), false);
  assert.deepEqual(fs.readdirSync(targetRoot), []);
  assert.deepEqual(fs.existsSync(stagingBase) ? fs.readdirSync(stagingBase) : [], []);
});

test("hides revoked catalog entries and disallowed download URLs", async (t) => {
  const visible = skinSpec({ id: "visible-demo-vandal", name: "Visible" });
  const revoked = skinSpec({ id: "revoked-demo-vandal", name: "Revoked", checksum: "b1b2c3d4e5f60718" });
  const badUrl = skinSpec({ id: "bad-url-demo-vandal", name: "Bad URL", checksum: "c1c2c3d4e5f60718" });
  let base = "";
  base = await withServer(t, (req, res) => {
    const pathname = new URL(req.url, "http://127.0.0.1").pathname;
    if (pathname === "/catalog.json") {
      return sendJson(res, { version: 1, skins: [
        catalogEntry(visible, base),
        catalogEntry(revoked, base, { revoked: true }),
        catalogEntry(badUrl, base, { downloadUrl: "http://example.com/" + badUrl.id + ".ovskin" }),
      ] });
    }
    res.writeHead(404);
    res.end();
  });
  const fetchImpl = localFetch(base);
  const catalogUrl = base + "/catalog.json";
  const list = await catalog.list({
    appVersion: "1.6.2", installed: [], reserved: new Set(), retry: true, canDownload: true,
    fetchImpl, catalogUrl, allowLoopback: true,
  });
  assert.deepEqual(list.skins.map((item) => item.id), [visible.id]);
  assert.equal(list.offline, false);
  const root = tempDir(t);
  const targetRoot = path.join(root, "CustomSkins");
  fs.mkdirSync(targetRoot);
  await assert.rejects(() => catalog.installCatalog(revoked.id, {
    root: targetRoot, stagingBase: path.join(root, ".ovskin-staging"), reserved: new Set(),
    fetchImpl, catalogUrl, allowLoopback: true,
  }), /not available/);
  await assert.rejects(() => catalog.installCatalog(badUrl.id, {
    root: targetRoot, stagingBase: path.join(root, ".ovskin-staging"), reserved: new Set(),
    fetchImpl, catalogUrl, allowLoopback: true,
  }), /not available/);
});

test("catalog offline fails gracefully", async () => {
  const offlineFetch = () => Promise.reject(new Error("offline"));
  const list = await catalog.list({
    appVersion: "1.6.2", installed: [], reserved: new Set(), retry: true, canDownload: true,
    fetchImpl: offlineFetch, catalogUrl: "http://127.0.0.1:9/catalog.json", allowLoopback: true,
  });
  assert.equal(list.offline, true);
  assert.equal(list.catalogOffline, true);
  assert.deepEqual(list.skins, []);
});

test("CLI adds a valid remote package from a local HTTP URL", async (t) => {
  const root = tempDir(t);
  const skin = skinSpec({ id: "http-demo-sheriff", name: "HTTP Demo", weapon: "sheriff", checksum: "0102030405060708" });
  let base = "";
  base = await withServer(t, (req, res) => {
    const pathname = new URL(req.url, "http://127.0.0.1").pathname;
    if (pathname === "/skins/" + skin.id + ".ovskin") {
      res.writeHead(200, { "content-type": "application/octet-stream" });
      res.end(skin.buffer);
      return;
    }
    res.writeHead(404);
    res.end();
  });
  const url = base + "/skins/" + skin.id + ".ovskin";
  const catalogPath = path.join(root, "catalog.json");
  const result = await runCli([url, "URL Author", catalogPath]);
  assert.equal(result.ok, true, result.stderr);
  const doc = JSON.parse(fs.readFileSync(catalogPath, "utf8"));
  assert.equal(doc.skins.length, 1);
  assert.equal(doc.skins[0].id, skin.id);
  assert.equal(doc.skins[0].author, "URL Author");
  assert.equal(doc.skins[0].downloadUrl, url);
  assert.equal(doc.skins[0].sha256, skin.sha256);
  assert.equal(doc.skins[0].packChecksum, skin.packChecksum);
});

test("CLI blocks duplicate sha256, packChecksum and normalized weapon+name", async (t) => {
  const root = tempDir(t);
  const catalogPath = path.join(root, "catalog.json");
  const original = skinSpec({ id: "primordium-demo-vandal", name: "Primordium Demo", weapon: "vandal", checksum: "1111222233334444" });
  const fileOriginal = path.join(root, original.id + ".ovskin");
  fs.writeFileSync(fileOriginal, original.buffer);

  const first = await runCli([fileOriginal, "Author One", catalogPath]);
  assert.equal(first.ok, true, first.stderr);
  const doc = JSON.parse(fs.readFileSync(catalogPath, "utf8"));
  assert.equal(doc.skins.length, 1);
  const entry = doc.skins[0];
  assert.equal(entry.id, original.id);
  assert.equal(entry.name, original.name);
  assert.equal(entry.weapon, original.weapon);
  assert.equal(entry.variants, 1);
  assert.equal(entry.bytes, original.bytes);
  assert.equal(entry.sha256, original.sha256);
  assert.equal(entry.packChecksum, original.packChecksum);
  assert.equal(entry.author, "Author One");
  assert.match(entry.downloadUrl, /^https:\/\/github\.com\/.+\/releases\/download\//);

  const dupSha = await runCli([fileOriginal, "Author Two", catalogPath]);
  assert.equal(dupSha.ok, false);
  assert.match(dupSha.stderr, /Duplicate SHA-256/);

  const clone = skinSpec({ id: "renamed-clone-phantom", name: "Different Name", weapon: "phantom", checksum: original.checksum });
  const fileClone = path.join(root, "clone.ovskin");
  fs.writeFileSync(fileClone, clone.buffer);
  assert.notEqual(clone.sha256, original.sha256);
  const dupPack = await runCli([fileClone, "Author Two", catalogPath]);
  assert.equal(dupPack.ok, false);
  assert.match(dupPack.stderr, /Duplicate pack checksum/);

  const reExport = skinSpec({ id: "re-export-vandal", name: "primordium-demo!", weapon: "vandal", checksum: "9999aaaabbbbcccc" });
  const fileReExport = path.join(root, "re-export.ovskin");
  fs.writeFileSync(fileReExport, reExport.buffer);
  assert.notEqual(reExport.sha256, original.sha256);
  assert.notEqual(reExport.packChecksum, original.packChecksum);
  const dupName = await runCli([fileReExport, "Author Two", catalogPath]);
  assert.equal(dupName.ok, false);
  assert.match(dupName.stderr, /Duplicate weapon and name/);

  const after = JSON.parse(fs.readFileSync(catalogPath, "utf8"));
  assert.equal(after.skins.length, 1);
});

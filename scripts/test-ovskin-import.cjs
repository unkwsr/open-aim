const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { createHash } = require("node:crypto");
const { execFileSync } = require("node:child_process");
const zlib = require("node:zlib");
const importer = require("../app/ovskin-importer.js");
const { scan, discover } = require("../app/custom-skins.js");
const { createLibrary } = require("../app/skin-updates.js");

const sha256 = (data) => createHash("sha256").update(data).digest("hex");
const json = (obj) => Buffer.from(JSON.stringify(obj));

function tempDir(t, prefix = "openvaim-ovskin-") {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), prefix));
  t.after(() => {
    assert.equal(path.dirname(root), path.resolve(os.tmpdir()));
    assert.ok(path.basename(root).startsWith(prefix));
    fs.rmSync(root, { recursive: true, force: true });
  });
  return root;
}

function innerPack(checksum = 0x1122334455667788n) {
  const inner = Buffer.alloc(92);
  inner.write("AIMVALPK", 0, "latin1");
  inner.writeUInt32LE(1, 8);
  inner.writeBigUInt64LE(0x0102030405060708n, 12);
  inner.writeBigUInt64LE(BigInt(inner.length - 36), 20);
  inner.writeBigUInt64LE(checksum, 28);
  return inner;
}

function packBytes(id, { compressed = true, checksum = 0x1122334455667788n } = {}) {
  const inner = innerPack(checksum);
  if (!compressed) {
    const number = (n) => { const b = Buffer.alloc(8); b.writeBigUInt64LE(BigInt(n)); return b; };
    const records = ["json", "bin"].map((ext) => {
      const name = Buffer.from("aim-viewmodel/" + id + "." + ext);
      return Buffer.concat([number(name.length), name, number(1), Buffer.alloc(1)]);
    });
    const header = inner.subarray(0, 36);
    const data = Buffer.concat([header, Buffer.alloc(40), number(records.length), ...records, number(0)]);
    data.writeBigUInt64LE(BigInt(data.length - 36), 20);
    data.writeBigUInt64LE(checksum, 28);
    return data;
  }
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

function pngBytes() {
  const png = Buffer.alloc(32);
  Buffer.from("89504e470d0a1a0a", "hex").copy(png, 0);
  png.writeUInt32BE(13, 8);
  png.write("IHDR", 12, "ascii");
  png.writeUInt32BE(64, 16);
  png.writeUInt32BE(64, 20);
  return png;
}

function skinFiles({ id = "local-demo-vandal", name = "Local Demo", weapon = "vandal", variants = false, extra = {}, filesExtra = {} } = {}) {
  const pack = packBytes(id);
  const thumb = pngBytes();
  const extraData = {};
  for (const [rel, data] of Object.entries(extra)) extraData[rel] = Buffer.from(data);
  const manifest = {
    id, version: 1, weapon, name,
    files: {
      ["viewmodel/" + id + ".pack"]: { bytes: pack.length, sha256: sha256(pack) },
      ...Object.fromEntries(Object.entries(extraData).map(([rel, data]) => [rel, { bytes: data.length, sha256: sha256(data) }])),
    },
  };
  const files = {
    "manifest.json": json(manifest),
    ["viewmodel/" + id + ".pack"]: pack,
    "ui/thumbnail.png": thumb,
    ...extraData,
  };
  if (variants) {
    files["variants/blue/variant.json"] = json({ version: 1, name: "Blue" });
  }
  return Object.assign(files, filesExtra);
}

function zipOf(files) {
  return importer.makeZip(Object.entries(files).map(([name, data]) => ({ name, data })));
}

test("extracts packChecksum from raw AIMVALPK and compressed AIMVALZ1 packs", (t) => {
  const root = tempDir(t);
  assert.equal(importer.inspectPack(innerPack()).packChecksum, "1122334455667788");
  assert.deepEqual(importer.inspectPack(innerPack()), { packChecksum: "1122334455667788", compressed: false });
  const packed = importer.inspectPack(packBytes("local-demo-vandal"));
  assert.deepEqual(packed, { packChecksum: "1122334455667788", compressed: true });
  const rawFiles = skinFiles({ id: "raw-demo-vandal" });
  rawFiles["viewmodel/raw-demo-vandal.pack"] = packBytes("raw-demo-vandal", { compressed: false, checksum: 0xabcdef0123456789n });
  const rawManifest = JSON.parse(rawFiles["manifest.json"].toString());
  const rawPack = rawFiles["viewmodel/raw-demo-vandal.pack"];
  rawManifest.files["viewmodel/raw-demo-vandal.pack"] = { bytes: rawPack.length, sha256: sha256(rawPack) };
  rawFiles["manifest.json"] = json(rawManifest);
  const meta = importer.validateArchive(zipOf(rawFiles), { stageRoot: path.join(root, "raw-stage") });
  assert.equal(meta.packChecksum, "abcdef0123456789");
});

test("valid local .ovskin validates, installs atomically, lists and uninstalls", (t) => {
  const root = tempDir(t);
  const files = skinFiles({ variants: true });
  const buffer = zipOf(files);
  const stagedRoot = path.join(root, ".ovskin-staging", "token1");
  const meta = importer.validateArchive(buffer, { reserved: new Set(), stageRoot: stagedRoot });
  assert.equal(meta.id, "local-demo-vandal");
  assert.equal(meta.name, "Local Demo");
  assert.equal(meta.weapon, "vandal");
  assert.equal(meta.variants, 1);
  assert.deepEqual(meta.variantNames, ["Blue"]);
  assert.equal(meta.files, 4);
  assert.equal(meta.hasPreview, true);
  assert.equal(meta.sha256, sha256(buffer));
  assert.equal(meta.packChecksum, "1122334455667788");
  const marker = importer.readLocalMarker(meta.stagedDir);
  assert.equal(marker.id, meta.id);
  assert.equal(marker.sha256, meta.sha256);
  assert.equal(marker.packChecksum, meta.packChecksum);
  assert.equal(marker.origin, "local");

  const targetRoot = path.join(root, "CustomSkins");
  fs.mkdirSync(targetRoot);
  const dst = importer.installStaged(stagedRoot, targetRoot, meta.id);
  assert.ok(fs.existsSync(path.join(dst, "manifest.json")));
  assert.ok(fs.existsSync(path.join(dst, ".openvaim-local.json")));
  assert.ok(!fs.existsSync(path.join(stagedRoot, meta.id)));
  assert.equal(importer.isLocalSkin(targetRoot, meta.id), true);

  const list = importer.listLocalSkins(targetRoot);
  assert.equal(list.length, 1);
  assert.equal(list[0].id, meta.id);
  assert.equal(list[0].local, true);
  assert.equal(list[0].installed, true);
  assert.equal(list[0].sha256, meta.sha256);
  assert.deepEqual(list[0].variantNames, ["Blue"]);
  assert.ok(importer.localPreview(targetRoot, meta.id)?.length > 0);

  const report = scan(targetRoot, new Set());
  assert.deepEqual(report.errors, []);
  assert.deepEqual(report.warnings, []);
  assert.equal(report.list[0].id, meta.id);

  importer.uninstallLocal(targetRoot, meta.id, path.join(root, ".ovskin-trash"));
  assert.equal(fs.existsSync(path.join(targetRoot, meta.id)), false);
  assert.equal(importer.listLocalSkins(targetRoot).length, 0);
  assert.equal(importer.isLocalSkin(targetRoot, meta.id), false);
});

test("rejects evil.js and unsafe archive paths", (t) => {
  const root = tempDir(t);
  const stage = path.join(root, "stage");
  const withEvil = zipOf({ ...skinFiles(), "evil.js": Buffer.from("alert(1)") });
  assert.throws(() => importer.validateArchive(withEvil, { stageRoot: stage }), /Bad or duplicate path|Shader/);
  for (const bad of ["../escape.png", "/absolute.png", "ui\\evil.png", "ui/../../evil.png"]) {
    const bytes = importer.makeZip([{ name: "manifest.json", data: json({}) }, { name: bad, data: Buffer.from("x") }]);
    assert.throws(() => importer.readZip(bytes), /Bad or duplicate path/, bad);
  }
  assert.equal(fs.existsSync(stage), false);
});

test("rejects .hlsl in local imports but allows it in the reviewed packer check", (t) => {
  const root = tempDir(t);
  const files = skinFiles({ extra: { "effects/surface.hlsl": "// reviewed shader\n" } });
  const buffer = zipOf(files);
  const localStage = path.join(root, "local-stage");
  assert.throws(() => importer.validateArchive(buffer, { allowShaders: false, stageRoot: localStage }),
    /Shader files are not allowed/);
  assert.equal(fs.existsSync(localStage), false);
  const checkStage = path.join(root, "check-stage");
  const meta = importer.validateArchive(buffer, { allowShaders: true, stageRoot: checkStage });
  assert.equal(meta.id, "local-demo-vandal");
});

test("rejects missing manifest.files entries and manifest size mismatches", (t) => {
  const root = tempDir(t);
  const stage = path.join(root, "stage");
  const files = skinFiles();
  const manifest = JSON.parse(files["manifest.json"].toString());
  manifest.files["ui/missing.png"] = { bytes: 4 };
  files["manifest.json"] = json(manifest);
  assert.throws(() => importer.validateArchive(zipOf(files), { stageRoot: stage }),
    /Manifest lists a missing file: ui\/missing\.png/);

  const files2 = skinFiles();
  const manifest2 = JSON.parse(files2["manifest.json"].toString());
  manifest2.files["viewmodel/local-demo-vandal.pack"].bytes += 1;
  files2["manifest.json"] = json(manifest2);
  assert.throws(() => importer.validateArchive(zipOf(files2), { stageRoot: stage }),
    /Manifest size mismatch: viewmodel\/local-demo-vandal\.pack/);

  const files3 = skinFiles();
  const manifest3 = JSON.parse(files3["manifest.json"].toString());
  manifest3.files["viewmodel/local-demo-vandal.pack"].sha256 = "0".repeat(64);
  files3["manifest.json"] = json(manifest3);
  assert.throws(() => importer.validateArchive(zipOf(files3), { stageRoot: stage }),
    /Manifest checksum mismatch/);
  assert.equal(fs.existsSync(stage), false);
});

test("rejects zip bombs, too many files and tampered headers", (t) => {
  const root = tempDir(t);
  const stage = path.join(root, "stage");
  const bomb = importer.makeZip([
    { name: "manifest.json", data: json({}) },
    { name: "ui/bomb.png", data: Buffer.alloc(1024 * 1024) },
  ]);
  assert.throws(() => importer.readZip(bomb), /Compression ratio too high/);
  const many = Array.from({ length: 2049 }, (_, i) => ({ name: "ui/f" + i + ".png", data: Buffer.from("abc") }));
  const tooMany = importer.makeZip(many);
  assert.throws(() => importer.readZip(tooMany), /Invalid file count/);
  const good = Buffer.from(zipOf(skinFiles()));
  const tampered = Buffer.from(good);
  const central = tampered.indexOf(Buffer.from([0x50, 0x4b, 0x01, 0x02]));
  tampered.writeUInt32LE(tampered.readUInt32LE(central + 24) + 7, central + 24);
  assert.throws(() => importer.readZip(tampered), /mismatch/);
  assert.throws(() => importer.readZip(Buffer.concat([good, Buffer.from("junk")])), /Trailing data/);
  assert.equal(fs.existsSync(stage), false);
});

test("rejects official or reserved ID overwrite and existing folders", (t) => {
  const root = tempDir(t);
  const stage = path.join(root, "stage");
  const official = zipOf(skinFiles({ id: "champions-vandal", name: "Lookalike" }));
  assert.throws(() => importer.validateArchive(official, { reserved: new Set(["champions-vandal"]), stageRoot: stage }),
    /already installed or reserved/);
  assert.equal(fs.existsSync(stage), false);

  const meta = importer.validateArchive(zipOf(skinFiles({ id: "free-local-vandal" })), { stageRoot: stage });
  const targetRoot = path.join(root, "CustomSkins");
  fs.mkdirSync(path.join(targetRoot, meta.id), { recursive: true });
  assert.throws(() => importer.installStaged(stage, targetRoot, meta.id), /already exists/);

  const manual = path.join(targetRoot, "github-skin");
  fs.mkdirSync(path.join(manual, "viewmodel"), { recursive: true });
  fs.writeFileSync(path.join(manual, "manifest.json"), json({ id: "github-skin", version: 1, weapon: "vandal", name: "GitHub" }));
  assert.throws(() => importer.uninstallLocal(targetRoot, "github-skin", path.join(root, "trash")),
    /Only local \.ovskin skins/);
  assert.ok(fs.existsSync(manual));
  assert.deepEqual(importer.listLocalSkins(targetRoot), []);
});

test("packer writes a .sha256 sidecar and --check verifies it", (t) => {
  const root = tempDir(t);
  const folder = path.join(root, "local-demo-vandal");
  for (const [rel, data] of Object.entries(skinFiles())) {
    fs.mkdirSync(path.dirname(path.join(folder, rel)), { recursive: true });
    fs.writeFileSync(path.join(folder, rel), data);
  }
  const packer = path.join(__dirname, "..", "tools", "skin-packer", "pack.cjs");
  const out = path.join(root, "demo.ovskin");
  const run = (args) => execFileSync(process.execPath, [packer, ...args], { encoding: "utf8", stdio: "pipe" });
  run([folder, "--out", out]);
  const sidecar = fs.readFileSync(out + ".sha256", "utf8").trim();
  assert.equal(sidecar, sha256(fs.readFileSync(out)) + "  demo.ovskin");
  assert.match(run(["--check", out]), /matches expected/);
  let failed = "";
  try { run(["--check", out, "--sha256", "0".repeat(64)]); } catch (error) { failed = String(error.stderr); }
  assert.match(failed, /SHA-256 mismatch/);
  const bytes = fs.readFileSync(out);
  bytes[bytes.length - 20] ^= 0xff;
  fs.writeFileSync(out, bytes);
  let tampered = "";
  try { run(["--check", out]); } catch (error) { tampered = String(error.stderr); }
  assert.match(tampered, /SHA-256 mismatch/);
});

test("GitHub sync leaves a local skin with the same ID untouched", async (t) => {
  const root = tempDir(t, "openvaim-sync-local-");
  const key = "example-vandal";
  const app = path.join(root, "app");
  fs.mkdirSync(app);
  fs.writeFileSync(path.join(app, "collection.js"), "[]");
  fs.mkdirSync(path.join(root, "native/assets-local/content/viewmodels"), { recursive: true });
  const targetRoot = path.join(root, "CustomSkins");
  fs.mkdirSync(targetRoot);

  const buffer = zipOf(skinFiles({ id: key, name: "My Local Edit" }));
  const meta = importer.validateArchive(buffer, { stageRoot: path.join(root, ".ovskin-staging", "t") });
  importer.installStaged(path.join(root, ".ovskin-staging", "t"), targetRoot, meta.id);
  const localDir = path.join(targetRoot, key);
  const snapshot = () => {
    const out = {};
    const walk = (dir, prefix = "") => {
      for (const d of fs.readdirSync(dir, { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name))) {
        const rel = prefix + d.name;
        if (d.isDirectory()) walk(path.join(dir, d.name), rel + "/");
        else out[rel] = sha256(fs.readFileSync(path.join(dir, d.name)));
      }
    };
    walk(localDir);
    return out;
  };
  const before = snapshot();

  const sha1 = (data) => createHash("sha1").update(data).digest("hex");
  const remotePack = packBytes(key);
  const remoteFiles = {
    "manifest.json": json({ version: 1, weapon: "vandal", id: key, name: "GitHub Demo" }),
    ["viewmodel/" + key + ".pack"]: remotePack,
  };
  const tree = Object.entries(remoteFiles).map(([rel, bytes]) => ({
    path: key + "/" + rel, type: "blob", mode: "100644", size: bytes.length,
    sha: sha1(Buffer.concat([Buffer.from("blob " + bytes.length + "\0"), bytes])),
  }));
  const treeId = sha1(json(tree));
  const commit = sha1("commit" + treeId);
  const doc = { sha: sha1("root" + treeId), truncated: false, tree: [{ path: key, type: "tree", mode: "040000", sha: treeId }, ...tree] };
  const api = "https://api.github.com/repos/tester/fork/";
  const fetchImpl = (url) => {
    if (url === api + "commits?sha=main&path=CustomSkins&per_page=1") return new Response(json([{ sha: commit }]));
    if (url === api + "git/trees/" + commit + ":CustomSkins?recursive=1") return new Response(json(doc));
    throw Error("Unexpected GitHub request during sync: " + url);
  };
  const library = createLibrary({ home: root, packaged: true, repository: "tester/fork", appVersion: "1.6.0", fetchImpl });
  const report = await library.start();
  assert.deepEqual(report.errors, []);
  assert.equal(report.skins[0].status, "local");
  assert.deepEqual(snapshot(), before);
  assert.equal(importer.isLocalSkin(targetRoot, key), true);
  assert.equal(JSON.parse(fs.readFileSync(path.join(localDir, "manifest.json"), "utf8")).name, "My Local Edit");

  const list = discover(app, root).list;
  assert.equal(list.length, 1);
  const catalog = await library.catalog(list);
  assert.ok(!catalog.available.some((skin) => skin.id === key));
  assert.ok(!catalog.managed.some((skin) => skin.id === key));
  await assert.rejects(() => library.change("download", key, { count: 1 }), /unavailable or already installed/);
  await assert.rejects(() => library.change("delete", key, { count: 1 }), /Manual skins cannot be deleted/);
  assert.deepEqual(snapshot(), before);
});

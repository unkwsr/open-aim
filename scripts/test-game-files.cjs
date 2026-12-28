// game-files-v1: first-start download of the files the setup leaves out (app/game-files.js), against a fake
// GitHub release built with the real build-update-pack.mjs. Checks: only missing / wrong-size files are fetched,
// big ranges are fetched as parallel pieces, a download cut off mid-way is retried and still ends with correct
// files, finished files survive a failed run, and a missing pack gives a clear error.
// Run: node --test scripts/test-game-files.cjs
const { test } = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const os = require("node:os");
const http = require("node:http");
const crypto = require("node:crypto");
const { execFileSync } = require("node:child_process");
const asar = require("../app/node_modules/@electron/asar");
const gameFiles = require("../app/game-files");

const root = path.resolve(__dirname, "..");
const rnd = (n) => crypto.randomBytes(n);

test("playtest downloads published game files while updates stay on the fork", async (t) => {
  const entry = require.resolve("../app/game-files");
  const source = require.resolve("../app/update-release-source.cjs");
  const pkg = require.resolve("../app/package.json");
  const original = [entry, source, pkg].map(key => [key, require.cache[key]]);
  t.after(() => { for (const [key, value] of original) require.cache[key] = value; });
  require.cache[pkg] = { exports: { openVaimReleaseRepository: "yamixdev/open-aim",
    openVaimContentRepository: "unkwsr/open-aim" } };
  delete require.cache[entry];
  delete require.cache[source];
  const playtest = require(entry);
  assert.equal(require(source).releaseSource().page, "https://github.com/yamixdev/open-aim/releases");
  const r = await release(t);
  const s = await server(t, r.out);
  await playtest.download({ version: "2.0.0", resources: r.install,
    missing: playtest.missingFiles(r.install, r.list), fetchImpl: s.fetchImpl });
  same(r.install, r.files);
});

async function release(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "ov-gamefiles-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const res = path.join(dir, "release-resources");
  const src = dir + "-asar";
  fs.mkdirSync(src, { recursive: true }); fs.mkdirSync(res, { recursive: true });
  fs.writeFileSync(path.join(src, "package.json"), JSON.stringify({ name: "t", version: "2.0.0" }));
  await asar.createPackage(src, path.join(res, "app.asar"));
  t.after(() => fs.rmSync(src, { recursive: true, force: true }));
  const files = {
    "site/aim-maps/ascent.glb": rnd(3_000_000, 1),                 // random: stored as-is
    "site/aim-maps/ascent.collision.json": Buffer.from("{\"a\":1}".repeat(40000)), // gzip'd
    "site/aim-viewmodel/vandal.bin": rnd(900_000, 2),
    "native/assets-local/content/maps/ascent.pack": rnd(5_000_000, 3),
    "native/assets-local/content/viewmodels/a b.pack": Buffer.from("x".repeat(70000)),
  };
  for (const [rel, data] of Object.entries(files)) {
    const f = path.join(res, ...rel.split("/")); fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, data);
  }
  const out = path.join(dir, "upload");
  execFileSync(process.execPath, [path.join(root, "scripts/build-update-pack.mjs"), "--version", "2.0.0",
    "--resources", res, "--out", out, "--prev", "none", "--no-content"], { stdio: "pipe" });
  const list = Object.entries(files).map(([rel, data]) => [rel, data.length]);
  const install = path.join(dir, "install");
  fs.mkdirSync(install);
  return { dir, out, files, list, install };
}

function server(t, out, { cutFirst = 0, missingPack = false, delay = 0 } = {}) {
  const requests = [];
  let cuts = cutFirst, open = 0;
  const stats = { maxOpen: 0 };
  const srv = http.createServer(async (req, res) => {
    open++; stats.maxOpen = Math.max(stats.maxOpen, open); res.on("close", () => open--);
    if (delay) await new Promise(r => setTimeout(r, delay));
    const m = /^\/unkwsr\/open-aim\/releases\/download\/(v[\d.]+)\/([\w.-]+)$/.exec(req.url);
    const file = m && path.join(out, m[2]);
    requests.push({ name: m?.[2], range: req.headers.range || null });
    if (!file || !fs.existsSync(file) || (missingPack && m[2].endsWith(".bin"))) { res.writeHead(404); return res.end(); }
    const data = fs.readFileSync(file);
    const range = /^bytes=(\d+)-(\d+)$/.exec(req.headers.range || "");
    if (!range) { res.writeHead(200); return res.end(data); }
    const a = +range[1], b = +range[2];
    res.writeHead(206, { "Content-Range": `bytes ${a}-${b}/${data.length}`, "Content-Length": b - a + 1 });
    if (cuts > 0 && b - a > 100000) { cuts--; res.write(data.subarray(a, a + 50000)); return res.destroy(); } // connection drops
    res.end(data.subarray(a, b + 1));
  });
  t.after(() => srv.close());
  return new Promise(r => srv.listen(0, "127.0.0.1", () => {
    const base = `http://127.0.0.1:${srv.address().port}`;
    r({ requests, stats, fetchImpl: (url, init) => fetch(String(url).replace("https://github.com", base), init) });
  }));
}

const same = (install, files) => {
  for (const [rel, data] of Object.entries(files)) {
    const got = fs.readFileSync(path.join(install, ...rel.split("/")));
    assert.equal(crypto.createHash("sha256").update(got).digest("hex"), crypto.createHash("sha256").update(data).digest("hex"), rel);
  }
};

test("fresh install downloads every left-out file, checked", async (t) => {
  const r = await release(t);
  const s = await server(t, r.out);
  const missing = gameFiles.missingFiles(r.install, r.list);
  assert.equal(missing.length, 5);
  let last = null;
  await gameFiles.download({ version: "2.0.0", resources: r.install, missing, fetchImpl: s.fetchImpl, onProgress: p => { last = p; } });
  same(r.install, r.files);
  assert.equal(gameFiles.missingFiles(r.install, r.list).length, 0);
  assert.equal(last.done, last.total);
});

test("big ranges are fetched as parallel pieces", async (t) => {
  const r = await release(t);
  const s = await server(t, r.out, { delay: 150 });
  await gameFiles.download({ version: "2.0.0", resources: r.install, missing: gameFiles.missingFiles(r.install, r.list), fetchImpl: s.fetchImpl });
  same(r.install, r.files);
  const sizes = s.requests.filter(q => q.range).map(q => { const [a, b] = q.range.slice(6).split("-").map(Number); return b - a + 1; });
  assert.ok(sizes.length >= 3, "split into pieces: " + JSON.stringify(s.requests));
  assert.ok(sizes.every(n => n <= 4 * 1024 * 1024), "no piece over 4 MB: " + sizes);
  assert.ok(s.stats.maxOpen >= 2, "pieces ran at the same time, max open: " + s.stats.maxOpen);
});

test("only missing or wrong-size files are fetched", async (t) => {
  const r = await release(t);
  for (const [rel, data] of Object.entries(r.files)) {
    const f = path.join(r.install, ...rel.split("/")); fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, data);
  }
  fs.rmSync(path.join(r.install, "native/assets-local/content/maps/ascent.pack"));
  fs.writeFileSync(path.join(r.install, "site/aim-viewmodel/vandal.bin"), "short");
  const s = await server(t, r.out);
  const missing = gameFiles.missingFiles(r.install, r.list);
  assert.deepEqual(missing.map(m => m.path).sort(), ["native/assets-local/content/maps/ascent.pack", "site/aim-viewmodel/vandal.bin"]);
  await gameFiles.download({ version: "2.0.0", resources: r.install, missing, fetchImpl: s.fetchImpl });
  same(r.install, r.files);
});

test("a dropped connection is retried and the files still come out right", async (t) => {
  const r = await release(t);
  const s = await server(t, r.out, { cutFirst: 2 });
  await gameFiles.download({ version: "2.0.0", resources: r.install, missing: gameFiles.missingFiles(r.install, r.list), fetchImpl: s.fetchImpl });
  same(r.install, r.files);
  const ranged = s.requests.filter(q => q.range);
  assert.ok(ranged.length >= 3, "retried ranges were requested again: " + JSON.stringify(s.requests));
  const leftovers = [];
  (function walk(d) { for (const e of fs.readdirSync(d, { withFileTypes: true })) { const f = path.join(d, e.name); if (e.isDirectory()) walk(f); else if (e.name.endsWith(".part")) leftovers.push(f); } })(r.install);
  assert.deepEqual(leftovers, []);
});

test("a run that keeps failing leaves no broken files, and the next run finishes", async (t) => {
  const r = await release(t);
  const s = await server(t, r.out, { cutFirst: 99 }); // the connection drops on every try
  await assert.rejects(gameFiles.download({ version: "2.0.0", resources: r.install,
    missing: gameFiles.missingFiles(r.install, r.list), fetchImpl: s.fetchImpl }));
  assert.equal(gameFiles.missingFiles(r.install, r.list).length, 5);
  const s2 = await server(t, r.out);
  await gameFiles.download({ version: "2.0.0", resources: r.install, missing: gameFiles.missingFiles(r.install, r.list), fetchImpl: s2.fetchImpl });
  same(r.install, r.files);
});

test("no release files on GitHub gives a clear error", async (t) => {
  const r = await release(t);
  fs.rmSync(path.join(r.out, "openVaim-manifest.json"));
  const s = await server(t, r.out);
  await assert.rejects(gameFiles.download({ version: "2.0.0", resources: r.install,
    missing: gameFiles.missingFiles(r.install, r.list), fetchImpl: s.fetchImpl }), /not on GitHub yet/);
});

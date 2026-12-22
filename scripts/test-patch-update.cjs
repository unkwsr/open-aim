// patch-updater-v1 end-to-end: two fake releases built with build-update-pack.mjs, served by a local
// HTTP server with Range support, an "installed" 1.0.0 updated to 1.0.1 by the real updater + helper
// (the helper runs in this copy's electron.exe with ELECTRON_RUN_AS_NODE, like the installed game does).
// Run: node --test scripts/test-patch-update.cjs
const { test } = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const os = require("node:os");
const http = require("node:http");
const crypto = require("node:crypto");
const { spawn, spawnSync, execFileSync } = require("node:child_process");
const asar = require("../app/node_modules/@electron/asar");
const { createUpdater } = require("../app/release-updates");
const patch = require("../app/patch-update");

const root = path.resolve(__dirname, "..");
const electronExe = require("../app/node_modules/electron"); // electron.exe, or the Mac app's binary
const electronVersion = require("../app/node_modules/electron/package.json").version;
const sha = b => crypto.createHash("sha256").update(b).digest("hex");

async function makeResources(dir, version, files) {
  const src = dir + "-asar-src";
  fs.mkdirSync(src, { recursive: true });
  fs.writeFileSync(path.join(src, "package.json"), JSON.stringify({ name: "t", version }));
  fs.writeFileSync(path.join(src, "main.js"), "// " + version);
  fs.mkdirSync(dir, { recursive: true });
  await asar.createPackage(src, path.join(dir, "app.asar"));
  for (const [rel, data] of Object.entries(files)) {
    const f = path.join(dir, ...rel.split("/")); fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, data);
  }
}
function buildPack(resources, version, out, prev) {
  execFileSync(process.execPath, [path.join(root, "scripts/build-update-pack.mjs"), "--version", version,
    "--resources", resources, "--out", out, "--prev", prev, "--no-content"], { stdio: "pipe" });
  return JSON.parse(fs.readFileSync(path.join(out, "openVaim-manifest.json"), "utf8"));
}
function snapshotDir(dir) {
  const out = {};
  (function walk(d) { for (const e of fs.readdirSync(d, { withFileTypes: true })) { const f = path.join(d, e.name);
    if (e.isDirectory()) walk(f); else out[path.relative(dir, f).split(path.sep).join("/")] = sha(fs.readFileSync(f)); } })(dir);
  return out;
}
const big = n => crypto.randomBytes(n);

async function setup(t, repository = "unkwsr/open-aim") {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "aim-patch-test-"));
  t.after(() => fs.rmSync(tmp, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  const shared = { "site/maps/haven.glb": big(3_000_000), "site/maps/bind.glb": big(2_000_000), "site/sounds/a.ogg": big(100_000),
    "site/index.html": "<html>" + "x".repeat(50000), "base/old.js": "old file", "elevate.exe": big(5000) };
  const r1 = path.join(tmp, "r1"), r2 = path.join(tmp, "r2");
  await makeResources(r1, "1.0.0", shared);
  const changed = { ...shared, "site/index.html": "<html>new" + "y".repeat(50000), "site/new/feature.js": "new file" };
  delete changed["base/old.js"];
  await makeResources(r2, "1.0.1", changed);
  const out1 = path.join(tmp, "up1"), out2 = path.join(tmp, "up2");
  const m1 = buildPack(r1, "1.0.0", out1, "none");
  const m2 = buildPack(r2, "1.0.1", out2, path.join(out1, "openVaim-manifest.json"));
  const assets = { "v1.0.0": out1, "v1.0.1": out2 };
  const requests = [];
  const server = http.createServer((req, res) => {
    const prefix = `/${repository}/releases/download/`;
    const m = req.url.startsWith(prefix) && /^(v[\d.]+)\/([\w.-]+)$/.exec(req.url.slice(prefix.length));
    const file = m && assets[m[1]] && path.join(assets[m[1]], m[2]);
    if (!file || !fs.existsSync(file)) { res.writeHead(404); return res.end(); }
    const data = fs.readFileSync(file);
    const range = /^bytes=(\d+)-(\d+)$/.exec(req.headers.range || "");
    requests.push({ name: m[2], range: req.headers.range || null });
    if (range) {
      const a = +range[1], b = +range[2];
      res.writeHead(206, { "Content-Range": `bytes ${a}-${b}/${data.length}` }); return res.end(data.subarray(a, b + 1));
    }
    res.writeHead(200); res.end(data);
  });
  await new Promise(r => server.listen(0, "127.0.0.1", r));
  t.after(() => server.close());
  const port = server.address().port;
  const manifestBuf = fs.readFileSync(path.join(out2, "openVaim-manifest.json"));
  const installer = Buffer.from("full installer");
  const release = { tag_name: "v1.0.1", draft: false, prerelease: false, assets: [
    { name: "openVaim-Setup.exe", state: "uploaded", size: installer.length, digest: "sha256:" + sha(installer),
      browser_download_url: `https://github.com/${repository}/releases/download/v1.0.1/openVaim-Setup.exe` },
    { name: "openVaim-manifest.json", state: "uploaded", size: manifestBuf.length, digest: "sha256:" + sha(manifestBuf),
      browser_download_url: `https://github.com/${repository}/releases/download/v1.0.1/openVaim-manifest.json` }] };
  const fetchImpl = async (url, opts) => {
    if (url.includes("api.github.com")) {
      assert.equal(url, `https://api.github.com/repos/${repository}/releases/latest`);
      return new Response(JSON.stringify(release));
    }
    if (url.endsWith("openVaim-Setup.exe")) { requests.push({ name: "openVaim-Setup.exe" }); return new Response(installer); }
    return fetch(url.replace("https://github.com", "http://127.0.0.1:" + port), opts);
  };
  // the "installed game": a copy of release 1.0.0
  const install = path.join(tmp, "Programs", "openVaim");
  fs.cpSync(r1, path.join(install, "resources"), { recursive: true });
  fs.writeFileSync(path.join(install, "openVaim.exe"), "placeholder");
  const userData = path.join(tmp, "AimTrainer"); fs.mkdirSync(userData);
  fs.writeFileSync(path.join(userData, "settings.json"), "keep");
  return { tmp, r1, r2, m1, m2, install, userData, fetchImpl, requests };
}
// Runs patch-apply.cjs like the game would, but in a pretend "game" that exits right away and without relaunch.
function helperLauncher(exe, tweak = () => {}, preload) {
  let done;
  const finished = new Promise(r => { done = r; });
  const launch = async (helper, planFile) => {
    const plan = JSON.parse(fs.readFileSync(planFile, "utf8")); plan.noRelaunch = true; tweak(plan); fs.writeFileSync(planFile, JSON.stringify(plan));
    const game = spawn(process.execPath, ["-e", "setTimeout(()=>{},300)"]);
    const args = preload ? ["--require", preload] : [];
    const child = spawn(exe, [...args, helper, planFile, String(game.pid)], {
      stdio: ["ignore", "pipe", "pipe", "ipc"], env: { ...process.env, ELECTRON_RUN_AS_NODE: "1" },
    });
    let err = ""; child.stderr.on("data", d => err += d);
    let ready = false;
    child.on("message", message => { ready = message === "ready"; });
    child.on("close", code => done({ code, err, ready }));
  };
  return { launch, finished };
}

test("builder reuses unchanged files from the older pack", async t => {
  const s = await setup(t);
  assert.equal(s.m2.format, 2, "older updaters must use the full installer");
  const byPath = Object.fromEntries(s.m2.files.map(f => [f.path, f]));
  assert.equal(byPath["site/maps/haven.glb"].tag, "v1.0.0");
  assert.equal(byPath["site/index.html"].tag, "v1.0.1");
  assert.equal(byPath["site/new/feature.js"].tag, "v1.0.1");
  assert(!byPath["base/old.js"]);
  const pack2 = fs.statSync(path.join(s.tmp, "up2", "openVaim-pack-1.bin")).size;
  assert(pack2 < 20000, "1.0.1 pack holds only the changed files, got " + pack2);
});

for (const timing of ["before", "after"]) {
  test(`startup recovers an update interrupted ${timing} switching app.asar`, async t => {
    const s = await setup(t);
    const resources = path.join(s.install, "resources");
    const archive = path.join(resources, "app.asar");
    const prepared = await patch.preparePatch({ manifest: s.m2, installDir: s.install,
      electronVersion, userData: s.userData, fetchImpl: s.fetchImpl });
    const interrupt = `
      const fs = require("node:fs");
      const [helper, plan, archive, timing] = process.argv.slice(1);
      const rename = fs.renameSync;
      fs.renameSync = (from, to) => {
        if (to === archive && timing === "before") process.exit(73);
        rename(from, to);
        if (to === archive && timing === "after") process.exit(73);
      };
      require(helper).run(plan, 0).catch(error => {
        console.error(error);
        process.exitCode = 1;
      });
    `;
    const child = spawnSync(process.execPath, ["-e", interrupt, prepared.helper, prepared.planFile, archive, timing], { encoding: "utf8" });
    assert.equal(child.status, 73, child.stderr);
    assert(fs.existsSync(archive), "the app archive is present at the next launch");
    patch.cleanStaging(s.install, Date.now() + 11 * 60 * 1000);
    assert.equal(patch.recoverInterruptedPatch(s.install, s.userData), true);
    assert.deepEqual(snapshotDir(resources), snapshotDir(timing === "before" ? s.r1 : s.r2));
    assert.equal(patch.recoverInterruptedPatch(s.install, s.userData), true);
    const result = JSON.parse(fs.readFileSync(path.join(s.userData, "update-result.json"), "utf8"));
    assert.equal(result.ok, timing === "after");
  });
}

test("quick update from a fork: only changed files are downloaded and swapped by the Electron helper", async t => {
  const repository = "yamixdev/open-aim";
  const s = await setup(t, repository);
  const h = helperLauncher(electronExe);
  let quit = 0;
  const updater = createUpdater({ currentVersion: "1.0.0", userData: s.userData, installDirectory: s.install, supported: true,
    electronVersion, repository, fetchImpl: s.fetchImpl, launchPatch: h.launch, quit: () => quit++ });
  assert.equal((await updater.check()).status, "available");
  const state = await updater.install();
  assert.equal(state.status, "installing"); assert.equal(state.updateKind, "patch"); assert.equal(quit, 1);
  const { code, err, ready } = await h.finished; assert.equal(code, 0, err);
  assert.equal(ready, true, "the helper acknowledges the on-disk transaction");
  assert.deepEqual(snapshotDir(path.join(s.install, "resources")), snapshotDir(s.r2));
  assert(!fs.existsSync(path.join(s.install, patch.STAGING)), "staging removed");
  const result = JSON.parse(fs.readFileSync(path.join(s.userData, "update-result.json"), "utf8"));
  assert.equal(result.ok, true, JSON.stringify(result));
  const packBytes = s.requests.filter(r => r.range).reduce((n, r) => { const [a, b] = r.range.slice(6).split("-").map(Number); return n + b - a + 1; }, 0);
  assert(packBytes < 1_000_000, "downloaded " + packBytes + " bytes of packs");
  assert(!s.requests.some(r => r.name === "openVaim-Setup.exe"), "installer not downloaded");
  assert(s.requests.every(r => r.name !== "openVaim-pack-1.bin" || r.range), "packs only fetched by range");
  assert.equal(fs.readFileSync(path.join(s.userData, "settings.json"), "utf8"), "keep");
  assert.equal(createUpdater({ currentVersion: "1.0.1", userData: s.userData, installDirectory: s.install, supported: true }).snapshot().error, "");
});

test("a failing swap rolls everything back; the next update uses the full installer", async t => {
  const s = await setup(t);
  const before = snapshotDir(path.join(s.install, "resources"));
  const preload = path.join(s.tmp, "fail-swap.cjs");
  fs.writeFileSync(preload, `
    const fs = require("original-fs");
    const rename = fs.renameSync;
    fs.renameSync = (from, to) => {
      if (from === ${JSON.stringify(path.join(s.install, patch.STAGING, "files", "site", "index.html"))}) {
        throw Object.assign(new Error("simulated write error"), { code: "EIO" });
      }
      return rename(from, to);
    };
  `);
  const h = helperLauncher(electronExe, undefined, preload);
  const updater = createUpdater({ currentVersion: "1.0.0", userData: s.userData, installDirectory: s.install, supported: true,
    electronVersion, fetchImpl: s.fetchImpl, launchPatch: h.launch });
  await updater.check(); await updater.install();
  const { code, err, ready } = await h.finished;
  assert.equal(code, 0, err);
  assert(ready, "failure occurred after the helper opened the transaction");
  assert.deepEqual(snapshotDir(path.join(s.install, "resources")), before, "old version intact");
  let launched = null;
  const next = createUpdater({ currentVersion: "1.0.0", userData: s.userData, installDirectory: s.install, supported: true,
    electronVersion, fetchImpl: s.fetchImpl, launch: async file => { launched = file; } });
  assert.match(next.snapshot().error, /could not finish/);
  await next.check(); await next.install();
  assert(launched && launched.endsWith("openVaim-Setup.exe"), "fell back to the installer");
});

test("different Electron, or a corrupt pack, never touches the install", async t => {
  const s = await setup(t);
  const before = snapshotDir(path.join(s.install, "resources"));
  let launched = null;
  const other = createUpdater({ currentVersion: "1.0.0", userData: s.userData, installDirectory: s.install, supported: true,
    electronVersion: "1.0.0", fetchImpl: s.fetchImpl, launch: async file => { launched = file; } });
  await other.check(); await other.install();
  assert(launched, "Electron mismatch -> full installer");
  const corrupt = async (url, opts) => {
    const r = await s.fetchImpl(url, opts);
    if (!url.includes("pack")) return r;
    const body = Buffer.from(await r.arrayBuffer()); body[body.length - 1] ^= 0xff;
    return new Response(body, { status: r.status, headers: r.headers });
  };
  let helper = 0;
  const bad = createUpdater({ currentVersion: "1.0.0", userData: s.userData, installDirectory: s.install, supported: true,
    electronVersion, fetchImpl: corrupt, launchPatch: async () => helper++ });
  await bad.check(); const state = await bad.install();
  assert.equal(state.status, "available"); assert.match(state.error, /verification failed/); assert.equal(helper, 0);
  assert.deepEqual(snapshotDir(path.join(s.install, "resources")), before);
  // update-resume-v1: the staging folder may stay for a retry, but never with an unchecked file or a plan to apply.
  const staged = path.join(s.install, patch.STAGING);
  assert(!fs.existsSync(path.join(staged, "plan.json")));
  const kept = fs.existsSync(path.join(staged, "files")) ? snapshotDir(path.join(staged, "files")) : {};
  for (const [rel, hash] of Object.entries(kept)) assert.equal(hash, s.m2.files.find(x => x.path === rel)?.sha256, "kept file is checked: " + rel);
});

test("manifest paths cannot escape resources/", () => {
  for (const bad of ["../x", "a/../../x", "C:/x", "/x", "a\\b", "a//b", "con?"]) assert(!patch.safeRelative(bad), bad);
  assert(patch.safeRelative("site/maps/haven.glb"));
});

test("hashing inside Electron treats app.asar as one file", async t => {
  const s = await setup(t);
  const script = `const p=require(${JSON.stringify(path.join(root, "app/patch-update.js"))});
    p.hashInstalled(${JSON.stringify(path.join(s.install, "resources"))}, ${JSON.stringify(path.join(s.tmp, "cache.json"))})
     .then(m=>console.log(JSON.stringify([...m.keys()])));`;
  const out = execFileSync(electronExe, ["-e", script], { env: { ...process.env, ELECTRON_RUN_AS_NODE: "1" }, encoding: "utf8" });
  const keys = JSON.parse(out);
  assert(keys.includes("app.asar")); assert(!keys.some(k => k.startsWith("app.asar/")));
});

test("update-resume-v1: a later try reuses checked staged files and fetches only the rest", async t => {
  const s = await setup(t);
  const files = s.m2.files.filter(f => f.tag === "v1.0.1" && f.length > 0);
  assert(files.length >= 2);
  const dir = path.join(s.tmp, "resume-files");
  await patch.downloadFiles(files, dir, { fetchImpl: s.fetchImpl, retryDelay: 1 });
  const refetch = async () => {
    const ranges = [];
    const counting = async (url, opts) => { if (url.includes("pack")) ranges.push(opts.headers.Range); return s.fetchImpl(url, opts); };
    await patch.downloadFiles(files, dir, { fetchImpl: counting, retryDelay: 1 });
    for (const f of files) assert.equal(snapshotDir(dir)[f.path], f.sha256, f.path);
    return ranges.reduce((n, r) => { const [, a, b] = /bytes=(\d+)-(\d+)/.exec(r); return n + (+b - +a + 1); }, 0);
  };
  const gone = files[files.length - 1];
  fs.rmSync(path.join(dir, ...gone.path.split("/")));
  assert.equal(await refetch(), gone.length, "only the missing file is fetched");
  fs.writeFileSync(path.join(dir, ...files[0].path.split("/")), "damaged");
  assert.equal(await refetch(), files[0].length, "a damaged staged file is fetched again");
  assert.equal(await refetch(), 0, "nothing left to fetch");
});

test("update-resume-v1: a dropped range is retried within the same try", async t => {
  const s = await setup(t);
  const files = s.m2.files.filter(f => f.tag === "v1.0.1");
  const dir = path.join(s.tmp, "retry-files");
  let drops = 2;
  const flaky = async (url, opts) => { if (url.includes("pack") && drops-- > 0) throw new TypeError("fetch failed"); return s.fetchImpl(url, opts); };
  await patch.downloadFiles(files, dir, { fetchImpl: flaky, retryDelay: 1 });
  for (const f of files) assert.equal(snapshotDir(dir)[f.path], f.sha256, f.path);
});

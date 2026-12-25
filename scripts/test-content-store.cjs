// on-demand-content-v1: skins and maps download one by one (app/content-store.js, scripts/content-groups.mjs).
// Made-up files and a made-up release on 127.0.0.1; no game files, network or profile needed.
// Run: node --test scripts/test-content-store.cjs
const { test } = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const os = require("node:os");
const http = require("node:http");
const crypto = require("node:crypto");
const vm = require("node:vm");
const { createStore } = require("../app/content-store");
const gameFiles = require("../app/game-files");
const patch = require("../app/patch-update");

const root = path.resolve(__dirname, "..");
const sha = (data) => crypto.createHash("sha256").update(data).digest("hex");
const blob = (text, n = 5000) => Buffer.from(text.repeat(Math.ceil(n / text.length)).slice(0, n));
const FILES = {
  "app.asar": [blob("asar", 100)],
  "native/a/default.pack": [blob("core")],
  "native/a/red.pack": [blob("red"), ["skin:red"]],
  "native/a/blue.pack": [blob("blue"), ["skin:blue"]],
  "native/a/shared.png": [blob("shared"), ["skin:red", "skin:blue"]],
  "native/a/ascent.pack": [blob("ascent", 300000), ["map:ascent"]],
};
const rows = Object.entries(FILES).filter(([p]) => p !== "app.asar").map(([p, [d, g]]) => g ? [p, d.length, g] : [p, d.length]);

async function setup(t, { delay = 0, damaged = "" } = {}) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "ov-content-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const pack = [], files = [];
  let offset = 0;
  for (const [p, [data, groups]] of Object.entries(FILES)) {
    const sent = p === damaged ? blob("wrong", data.length) : data;
    files.push({ path: p, size: data.length, sha256: sha(data), tag: "v2.0.0", part: 1, offset, length: data.length, gz: false, ...(groups ? { groups } : {}) });
    pack.push(sent); offset += data.length;
  }
  const manifest = { format: 2, version: "2.0.0", electron: "1", files }, bytes = Buffer.concat(pack), ranges = [];
  const server = http.createServer(async (req, res) => {
    if (req.url.endsWith("/openVaim-manifest.json")) return res.end(JSON.stringify(manifest));
    if (delay) await new Promise(r => setTimeout(r, delay));
    const [, a, b] = /bytes=(\d+)-(\d+)/.exec(req.headers.range);
    ranges.push([+a, +b]);
    res.writeHead(206, { "content-range": `bytes ${a}-${b}/${bytes.length}` }); res.end(bytes.subarray(+a, +b + 1));
  });
  await new Promise(r => server.listen(0, "127.0.0.1", r));
  t.after(() => { server.closeAllConnections(); server.close(); });
  const base = `http://127.0.0.1:${server.address().port}`;
  const resources = path.join(dir, "resources"), userData = path.join(dir, "profile");
  const events = [], touched = [];
  const options = { list: rows, info: { "skin:red": { ids: ["red", "red-2"] } }, resources, userData, version: "2.0.0",
    fetchImpl: (url, init) => fetch(String(url).replace("https://github.com", base), init), onChange: e => events.push(e), onFiles: k => touched.push(k) };
  const has = (p) => fs.existsSync(path.join(resources, p));
  const put = (p, data = FILES[p][0]) => { const f = path.join(resources, p); fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, data); };
  const until = async (store, id, state) => { for (let i = 0; i < 400 && store.get(id).state !== state; i++) await new Promise(r => setTimeout(r, 10)); assert.equal(store.get(id).state, state, store.get(id).error); };
  return { resources, userData, events, touched, options, has, put, until, manifest, ranges };
}

test("a new player starts with the core only", async (t) => {
  const s = await setup(t), store = createStore(s.options);
  assert.deepEqual(gameFiles.coreOf(rows).map(r => r[0]), ["native/a/default.pack"]);
  store.repair();
  assert.ok(store.snapshot().every(g => g.state === "missing"));
  assert.deepEqual(store.get("skin:red").ids, ["red", "red-2"]);
});

test("one skin downloads alone, and a second one only adds what is new", async (t) => {
  const s = await setup(t), store = createStore(s.options);
  store.request("skin:red"); await s.until(store, "skin:red", "installed");
  assert.ok(s.has("native/a/red.pack") && s.has("native/a/shared.png"));
  assert.ok(!s.has("native/a/blue.pack") && !s.has("native/a/ascent.pack"));
  assert.deepEqual(s.touched, ["skin"]);
  const shared = path.join(s.resources, "native/a/shared.png"), before = fs.statSync(shared).mtimeMs;
  store.request("skin:blue"); await s.until(store, "skin:blue", "installed");
  assert.equal(fs.statSync(shared).mtimeMs, before);
  // Deleting keeps the file the other skin still needs.
  store.remove("skin:red");
  assert.ok(!s.has("native/a/red.pack") && s.has("native/a/shared.png"));
  assert.equal(store.get("skin:blue").state, "installed");
  store.remove("skin:blue");
  assert.ok(!s.has("native/a/shared.png"));
});

test("downloads wait in line and can be cancelled", async (t) => {
  const s = await setup(t, { delay: 80 }), store = createStore(s.options);
  store.request("map:ascent"); store.request("skin:red"); store.request("skin:blue");
  assert.deepEqual(["map:ascent", "skin:red", "skin:blue"].map(g => store.get(g).state), ["downloading", "queued", "queued"]);
  store.cancel("skin:red"); store.cancel("map:ascent");
  await s.until(store, "skin:blue", "installed");
  assert.equal(store.get("map:ascent").state, "missing"); assert.equal(store.get("skin:red").state, "missing");
  store.request("map:ascent"); await s.until(store, "map:ascent", "installed");
});

test("a damaged file is refused and the reason is shown", async (t) => {
  const s = await setup(t, { damaged: "native/a/red.pack" }), store = createStore(s.options);
  store.request("skin:red"); await s.until(store, "skin:red", "error");
  assert.match(store.get("skin:red").error, /damaged/); assert.ok(!s.has("native/a/red.pack"));
});

test("an install that already has everything keeps everything", async (t) => {
  const s = await setup(t);
  for (const [p] of rows) s.put(p);
  s.put("native/a/ascent.pack", blob("old map", 1000)); // changed by an update
  const store = createStore(s.options);
  assert.equal(store.get("skin:red").state, "installed");
  store.repair(); await s.until(store, "map:ascent", "installed");
  assert.ok(fs.readFileSync(path.join(s.resources, "native/a/ascent.pack")).equals(FILES["native/a/ascent.pack"][0]));
});

test("downloaded skins come back when a full setup replaced the folder", async (t) => {
  const s = await setup(t), one = createStore(s.options);
  one.request("skin:red"); await s.until(one, "skin:red", "installed");
  fs.rmSync(s.resources, { recursive: true });
  const two = createStore(s.options); two.repair();
  await s.until(two, "skin:red", "installed");
  assert.equal(two.get("map:ascent").state, "missing");
});

test("no list, or a round being played: nothing can be deleted", async (t) => {
  const s = await setup(t);
  const plain = createStore({ ...s.options, list: null });
  assert.equal(plain.enabled, false); assert.equal(plain.wanted(), null); assert.throws(() => plain.remove("skin:red"));
  for (const [p] of rows) s.put(p);
  const busy = createStore({ ...s.options, inRound: () => true });
  assert.throws(() => busy.remove("skin:red"), /current round/); assert.ok(s.has("native/a/red.pack"));
});

test("an app update skips skins and maps that were never downloaded", async (t) => {
  const s = await setup(t);
  const local = new Map([["native/a/shared.png", { size: 1, sha256: "0" }]]);
  const names = (wanted) => patch.planPatch(patch.skipOptional(patch.parseManifest(s.manifest, "2.0.0"), local, wanted), local).download.map(f => f.path);
  assert.deepEqual(names(new Set(["skin:red"])), ["app.asar", "native/a/default.pack", "native/a/red.pack", "native/a/shared.png"]);
  assert.equal(names(null).length, s.manifest.files.length);
});

test("every file is sorted into the right skin or map, and unknown ones stay in the first download", async () => {
  const { groupFiles, builtInSkins, mapIds } = await import("./content-groups.mjs");
  const skins = builtInSkins();
  assert.ok(skins.length > 80 && skins.every(s => s.id && s.group), "Collection's list was read");
  const A = "native/assets-local/content/", V = "site/aim-viewmodel/";
  const paths = [A + "viewmodels/prime-vandal-blue.pack", A + "viewmodels/default-vandal.pack", A + "viewmodels/warden.pack", A + "viewmodels/new-thing.pack",
    A + "viewmodels/prelude-chaos-vandal-green.pack", A + "sights/kuronami-reflex-standard.pack", A + "maps/ascent.pack", A + "maps/aimrush1.pack",
    "site/aim-maps/ascent.glb", "site/aim-maps/ascent.minimap.png", "base/aim-maps/ascent.terrain.bin", "site/media/melee-kogitsune/a.wav",
    "site/media/default-kills/kill1.mp3", "site/media/prime-guardian/reload.wav", "site/media/rogue-operator/kill1.mp3",
    V + "prime-kunai.mjs", V + "gaia-vandal-blue.json", V + "solarstride-vandal-blue-noise.png", V + "viewmodel.json", V + "rgx-vandal-yellow-body.png"];
  const { groups, info } = groupFiles(paths, { mapIds: mapIds(), skins, readText: (p) =>
    p.endsWith("gaia-vandal-blue.json") ? '{"noise":"solarstride-vandal-blue-noise.png"}' : p.endsWith("viewmodel.json") ? '{"map":"rgx-vandal-yellow-body.png"}' : null });
  assert.deepEqual(Object.fromEntries(paths.map(p => [p.replace(A, "").replace(V, ""), (groups.get(p) || []).join()])), {
    "viewmodels/prime-vandal-blue.pack": "skin:prime-vandal", "viewmodels/default-vandal.pack": "", "viewmodels/warden.pack": "", "viewmodels/new-thing.pack": "",
    "viewmodels/prelude-chaos-vandal-green.pack": "skin:prelude-vandal", "sights/kuronami-reflex-standard.pack": "skin:kuronami-vandal", "maps/ascent.pack": "map:ascent", "maps/aimrush1.pack": "",
    "site/aim-maps/ascent.glb": "map:ascent", "site/aim-maps/ascent.minimap.png": "", "base/aim-maps/ascent.terrain.bin": "map:ascent", "site/media/melee-kogitsune/a.wav": "skin:kogitsune",
    "site/media/default-kills/kill1.mp3": "", "site/media/prime-guardian/reload.wav": "", "site/media/rogue-operator/kill1.mp3": "skin:rogue-operator,skin:rogue-vandal",
    "prime-kunai.mjs": "", "gaia-vandal-blue.json": "skin:gaia", "solarstride-vandal-blue-noise.png": "skin:solarstride-vandal,skin:gaia", "viewmodel.json": "", "rgx-vandal-yellow-body.png": "" });
  assert.deepEqual(info["map:ascent"].ids, ["ascent"]); assert.ok(info["skin:prime-vandal"].ids.includes("prime-vandal-blue"));
});

test("a skin imported on this PC is never listed for download", async (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "ov-native-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const put = (p, d = "x") => { const f = path.join(dir, "assets-local", p); fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, d); };
  put("skins.json", JSON.stringify([{ id: "mine-all-red", family: "mine-all", weapon: "vandal" }]));
  for (const p of ["content/viewmodels/mine-all-red.pack", "media/mine-all/fire.wav", "content/viewmodels/reaver-vandal-red.pack", "content/agents/hush.pack",
    "content/viewmodels/prime-vandal-l2.pack", "collection-large/vandal--prime-vandal.png", "aim-ui/collection/vandal--reaver-vandal-red.png",
    "ui/killbanner/circle/kill1.png", "aim-maps/ascent-hd-A.ktx2", "ui/killbanner/default/kill1.png", "ui/killbanner/_fx/a.png", "content/viewmodels/reaver-karambit.pack", "content/viewmodels/prime-vandal.pack"]) put(p);
  const out = require("node:child_process").execFileSync(process.execPath, ["--input-type=module", "-e",
    `import { contentFiles } from ${JSON.stringify(require("node:url").pathToFileURL(path.join(root, "scripts/content-roots.mjs")).href)}; console.log(JSON.stringify(contentFiles().map(f => f.rel).filter(r => r.startsWith("native/"))))`],
    { env: { ...process.env, AIMVAL_NATIVE_ROOT: dir }, maxBuffer: 1 << 26, stdio: ["ignore", "pipe", "ignore"] });
  assert.deepEqual(JSON.parse(out), ["native/assets-local/content/viewmodels/prime-vandal.pack", "native/assets-local/content/viewmodels/reaver-karambit.pack"]);
});

test("the skins of data/skins/collection.json are one download each, sounds and level looks included", async (t) => {
  const { groupFiles, packSkins, packSkinOf, builtInSkins, mapIds } = await import("../scripts/content-groups.mjs");
  const listed = packSkins();
  assert.ok(listed.every(s => /^[a-z0-9-]+$/.test(s.id) && s.group), "the list was read");
  const A = "native/assets-local/", packs = [{ weapon: "phantom", id: "oni-phantom-all-red", group: "oni-phantom-all", media: ["oni-phantom-all"] },
    { weapon: "melee", id: "melee-holoflare-standard", group: "melee-holoflare", media: ["melee-holoflare"] }, { weapon: "vandal", id: "b-red", group: "b", media: ["shared"] }, { weapon: "vandal", id: "c-red", group: "c", media: ["shared"] }];
  const files = { "content/viewmodels/oni-phantom-all-red.pack": "oni-phantom-all", "content/viewmodels/oni-phantom-all-lv1.pack": "oni-phantom-all", "content/viewmodels/oni-phantom.pack": "oni-phantom",
    "media/oni-phantom-all/fire1.flac": "oni-phantom-all", "content/audio/media/melee-holoflare/equip.wav": "holoflare,melee-holoflare", "media/shared/a.wav": "b,c", "aim-ads/scope/b-red.png": "b", "ui/killbanner/oni/frame.png": "" };
  const { groups, info } = groupFiles(Object.keys(files).map(f => A + f), { mapIds: mapIds(), packSkins: packs });
  for (const [f, want] of Object.entries(files)) assert.equal((groups.get(A + f) || []).map(g => g.slice(5)).sort().join(), want, f);
  assert.deepEqual(info["skin:oni-phantom-all"].ids, ["oni-phantom-all-red"]);
  // Files of listed skins in a folder nobody imported into (no skins.json) are content; anything unknown still is not.
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "ov-native-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const own = listed.find(s => s.media.length);
  if (!own) return t.diagnostic("no skin is listed yet: a release folder was not tried");
  const want = ["aim-ads/scope/" + own.id + ".png", "content/viewmodels/" + own.id + ".pack", "media/" + own.media[0] + "/fire1.flac", "ui/killbanner/new-one/frame.png"].map(f => A + f);
  for (const f of [...want, A + "content/viewmodels/unknown-skin.pack", A + "aim-maps/ascent-hd-A.ktx2", A + "content/finishers/dragon.pack"]) { fs.mkdirSync(path.dirname(path.join(dir, f.slice(7))), { recursive: true }); fs.writeFileSync(path.join(dir, f.slice(7)), "x"); }
  const out = require("node:child_process").execFileSync(process.execPath, ["--input-type=module", "-e",
    `import { contentFiles } from ${JSON.stringify(require("node:url").pathToFileURL(path.join(root, "scripts/content-roots.mjs")).href)}; console.log(JSON.stringify(contentFiles().map(f => f.rel).filter(r => r.startsWith("native/"))))`],
    { env: { ...process.env, AIMVAL_NATIVE_ROOT: dir }, maxBuffer: 1 << 26, stdio: ["ignore", "pipe", "ignore"] });
  assert.deepEqual(JSON.parse(out), want.sort());
});

test("the download source can be changed, but only to a safe address", () => {
  const { contentSource } = require("../app/update-release-source.cjs");
  assert.match(contentSource(""), /^https:\/\/github\.com\/.+\/releases\/download\/$/);
  assert.equal(contentSource("https://files.example.org/openvaim"), "https://files.example.org/openvaim/");
  for (const bad of ["http://files.example.org/", "https://a:b@example.org/", "file:///c:/x", "https://example.org/?a=1"]) assert.throws(() => contentSource(bad));
});

test("a drill waits for its map, and leaving the loading screen keeps the download", async () => {
  const listeners = new Map(), calls = [];
  let push;
  const window = { addEventListener: (n, f) => listeners.set(f, n), removeEventListener: (n, f) => listeners.delete(f), dispatchEvent: (e) => { for (const f of [...listeners.keys()]) f(e); },
    __aimDesktop: { content: { initial: { enabled: true, groups: [{ kind: "map", id: "ascent", ids: ["ascent"], state: "missing", bytes: 392e6, done: 0, total: 0 }] },
      download: async (id) => { calls.push(id); push({ kind: "map", id: "ascent", ids: ["ascent"], state: "downloading", bytes: 392e6, done: 1e6, total: 2e6 }); }, cancel: (id) => calls.push("cancel " + id), onState: (f) => { push = f; } } } };
  vm.runInNewContext(fs.readFileSync(path.join(root, "app/content-api.js"), "utf8"), { window, Map, CustomEvent: class { constructor(type, o) { this.type = type; this.detail = o.detail; } }, DOMException, Promise });
  const api = window.__aimContent, said = [];
  assert.equal(api.label(api.map("ascent")), "Download · 392 MB");
  assert.equal(api.map("aimrush1").state, "installed");
  await api.mapReady("aimrush1");
  const stop = new AbortController(), left = api.mapReady("ascent", () => {}, stop.signal);
  await new Promise(r => setImmediate(r)); stop.abort();
  await assert.rejects(left, { name: "AbortError" });
  const ready = api.mapReady("ascent", (text, part) => said.push([text, part]));
  await new Promise(r => setImmediate(r));
  push({ kind: "map", id: "ascent", ids: ["ascent"], state: "installed", bytes: 392e6, done: 0, total: 0 });
  await ready;
  assert.deepEqual(said[0], ["Downloading this map · 1 MB of 2 MB", .5]);
  assert.ok(!calls.some(c => c.startsWith("cancel")));
});

test("someone who updates keeps the files they have, also where new downloads are smaller", async (t) => {
  const s = await setup(t), small = {};
  // The release now has smaller copies of blue.pack and of a second blue file; the originals stay listed for older apps.
  const extra = blob("blue two", 9000);
  s.manifest.files.push({ ...s.manifest.files.find(f => f.path === "native/a/blue.pack"), path: "native/a/blue-2.pack", size: extra.length, sha256: sha(extra) });
  const list = [...rows, ["native/a/blue-2.pack", extra.length, ["skin:blue"]]].map(([p, size, groups]) => {
    if (!p.includes("blue")) return [p, size, groups];
    const stand = s.manifest.files.find(f => f.path === (p.endsWith("-2.pack") ? "native/a/red.pack" : "native/a/shared.png"));
    const copy = { size: stand.size, sha256: stand.sha256, tag: stand.tag, part: stand.part, offset: stand.offset, length: stand.length, gz: false };
    small[p] = copy;
    const f = s.manifest.files.find(f => f.path === p), was = blob(p, 7000);
    Object.assign(f, { size: was.length, sha256: sha(was), small: copy });
    return [p, copy.size, groups, was.length];
  });
  assert.equal(patch.parseManifest(s.manifest, "2.0.0"), s.manifest);
  const old = (p) => s.put(p, blob(p, 7000));
  old("native/a/blue.pack"); old("native/a/blue-2.pack"); s.put("native/a/shared.png"); s.put("native/a/ascent.pack");
  const options = { ...s.options, list }, store = createStore(options);
  store.repair();
  assert.equal(store.get("skin:blue").state, "installed");
  assert.equal(store.get("map:ascent").state, "installed");
  assert.equal(store.get("skin:red").state, "missing");
  assert.equal(s.ranges.length, 0);
  // The updater leaves both kinds alone, and downloads the smaller one where a file is new.
  const have = new Map([["native/a/blue.pack", { size: 7000, sha256: sha(blob("native/a/blue.pack", 7000)) }], ["native/a/blue-2.pack", small["native/a/blue-2.pack"]]]);
  const blue = { ...s.manifest, files: s.manifest.files.filter(f => f.path.includes("blue")) };
  assert.deepEqual(patch.planPatch(blue, have).download, []);
  assert.deepEqual(patch.planPatch(blue, new Map()).download.map(f => [f.path, f.size]), [["native/a/blue.pack", 5000], ["native/a/blue-2.pack", 5000]]);
  // One of the skin's files is gone: all of its own files come again, so old and new are never mixed.
  fs.rmSync(path.join(s.resources, "native/a/blue-2.pack"));
  const again = createStore(options);
  again.repair(); await s.until(again, "skin:blue", "installed");
  assert.equal(fs.statSync(path.join(s.resources, "native/a/blue.pack")).size, 5000);
  assert.equal(createStore(options).get("skin:blue").state, "installed");
});

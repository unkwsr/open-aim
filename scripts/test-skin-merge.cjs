"use strict";
const test = require("node:test"), assert = require("node:assert/strict");
const fs = require("fs"), path = require("path"), vm = require("vm");
const app = path.join(__dirname, "../app");
const { PAIRS, IMPORT, mergeSkins, retiredDownloads } = require("../app/skin-merge.js");
const { discover, engineHasStateParts } = require("../app/custom-skins.js");
const source = name => fs.readFileSync(path.join(app, name), "utf8").replace(/\r\n/g, "\n");
const between = (text, from, to) => {
  const a = text.indexOf(from), b = text.indexOf(to, a);
  assert.ok(a >= 0 && b > a, "missing " + from);
  return text.slice(a, b);
};

// The real start-up code of the two page scripts, without a page.
function page(list, saved = {}, globals = {}) {
  const store = new Map(Object.entries(saved));
  const window = { __aimFolderSkins: list, ...globals };
  const localStorage = { getItem: k => store.get(k) ?? null, setItem: (k, v) => store.set(k, String(v)), removeItem: k => store.delete(k) };
  const context = vm.createContext({ window, localStorage });
  vm.runInContext(between(source("local-customization.js"), "(() => {", "  const primordiumReady") + "})();", context);
  const collection = source("collection.js");
  const parts = between(collection, "  const folderImages", "  const store =") + between(collection, "  const content = window", "  const contentManaged") +
    between(collection, "  function setInstalled", "  async function browse") +
    between(collection, "  const PRELUDE_CHROMA", "  const variantKey") +
    between(collection, "  const FAV_KEY", "  function toggleFav");
  vm.runInContext("(() => { const nativeCollection = () => false;" + parts + "window.weapons = WEAPONS; window.equipped = equipped; window.favorites = () => [...favSet()]; window.offers = () => contentOffers().map(o => [o.weapon, o.id, o.variants]);})();", context);
  const gun = id => window.weapons.find(w => w.id === id);
  const tile = (weapon, id) => { const s = gun(weapon).skins.find(x => x.id === id); return s && (s.family || s.id); };
  return { store, window, gun, tile, ids: id => gun(id).skins.map(s => s.id), equipped: id => window.equipped(gun(id)) };
}
const weaponOf = family => family.startsWith("melee-") ? "melee" : /-(vandal|phantom|ghost|sheriff|guardian|operator)(-all)?$/.exec(family)[1];
const ids = v => Array.isArray(v) ? v : [v];
const builtIn = Object.entries(PAIRS).filter(([, p]) => !p.custom), custom = Object.entries(PAIRS).filter(([, p]) => p.custom);
const imports = entries => entries.flatMap(([family, pair]) => [...Object.keys(pair.colors), "extra"].map(color =>
  ({ id: family + "-" + color, weapon: weaponOf(family), family, name: family, variant: color, hasPreview: true })));
const imported = imports(builtIn);
// [weapon, imported id, original id]
const pairs = builtIn.flatMap(([family, p]) => Object.entries(p.colors).map(([color, id]) => [weaponOf(family), family + "-" + color, id]));
const allOriginal = Object.fromEntries(Object.keys(PAIRS).map(k => [k, "original"]));
const allImport = Object.fromEntries(Object.keys(PAIRS).map(k => [k, IMPORT]));
// CustomSkins downloads as scan() lists them: a base with variants shares "custom:<base>" with them.
const downloads = custom.flatMap(([family, p]) => {
  const all = Object.values(p.colors).flatMap(ids);
  return all.map(id => {
    const base = id.split("--")[0], variants = all.some(x => x.startsWith(base + "--"));
    return { id, weapon: weaponOf(family), name: base, hasPreview: true, ...(variants ? { family: "custom:" + base, variant: id.split("--")[1] || "Standard" } : {}) };
  });
});

test("every original id in the map exists, once, and every pair prefers the import", () => {
  const p = page([]);
  for (const [weapon, , id] of pairs) assert.ok(p.ids(weapon).includes(id), id);
  assert.equal(new Set(pairs.map(x => x[2])).size, pairs.length);
  for (const pair of Object.values(PAIRS)) assert.equal(pair.prefer, "import");
});

test("no imported skins: Collection and saved choices are unchanged", () => {
  const p = page([], { "es-vandal-skin": "rogue-vandal-white", "es-phantom-skin": "helix-phantom-purple", "es-melee-skin": "kuronami" });
  assert.equal(p.equipped("vandal"), "rogue-vandal-white");
  assert.equal(p.equipped("phantom"), "helix-phantom-purple");
  assert.equal(p.equipped("melee"), "kuronami");
  assert.equal(p.window.__aimVandalSkin, "rogue-vandal-white");
  assert.ok(![...p.store.keys()].some(k => k.startsWith("es-skin-was-")));
  assert.deepEqual(mergeSkins([]), []);
});

test("a pack that is missing on disk changes nothing", () => {
  assert.deepEqual(mergeSkins(imported, () => false), imported);
  assert.deepEqual(mergeSkins([...imported, ...imports(custom)], () => false, downloads), [...imported, ...imports(custom), ...downloads]);
  assert.deepEqual([...retiredDownloads(imports(custom), () => false)], []); // the download stays on offer
});

test("original preferred: the original's colors show and saved import ids play them", () => {
  const list = mergeSkins(imported, undefined, [], allOriginal);
  for (const [weapon, ours, original] of pairs) {
    for (const saved of [ours, original]) {
      const p = page(list, { [`es-${weapon}-skin`]: saved });
      assert.ok(p.ids(weapon).includes(original) && !p.ids(weapon).includes(ours), ours);
      assert.equal(p.equipped(weapon), original);
      assert.equal(p.store.get(`es-${weapon}-skin`), original);
      if (saved === ours) assert.equal(p.store.get("es-skin-was-" + weapon), ours + ">" + original); // the import id is kept
    }
  }
});

test("colors only the import has join the original's tile", () => {
  const p = page(mergeSkins(imported, undefined, [], allOriginal));
  for (const [family] of builtIn) {
    const weapon = weaponOf(family), extra = family + "-extra", original = ids(Object.values(PAIRS[family].colors)[0])[0];
    assert.ok(p.ids(weapon).includes(extra), extra);
    assert.equal(p.tile(weapon, extra), p.tile(weapon, original), extra);
  }
  // an original without a family takes the import's; its tile stays where it was, the extra color right after it
  const vandal = p.ids("vandal"), at = vandal.indexOf("singularity-vandal");
  assert.equal(vandal[at + 1], "singularity-vandal-all-extra");
  assert.equal(page([]).ids("vandal").filter(id => !id.includes("-all-")).indexOf("singularity-vandal"), vandal.filter(id => !imported.some(s => s.id === id)).indexOf("singularity-vandal"));
  assert.deepEqual(Array.from(p.gun("vandal").skins.filter(s => s.family === "gaia"), s => s.id),
    ["gaia-vandal-orange", "gaia-vandal-white", "gaia-vandal-blue", "gaias-vengeance-vandal-all-extra"]);
  assert.equal(p.equipped("phantom"), "blastx-phantom"); // the default Phantom skin
});

test("import preferred: the import replaces each matched color, saved original ids play it", () => {
  const list = mergeSkins(imported, undefined, [], allImport);
  for (const [weapon, ours, original] of pairs) {
    const p = page(list, { [`es-${weapon}-skin`]: original });
    assert.ok(p.ids(weapon).includes(ours) && !p.ids(weapon).includes(original), ours);
    assert.equal(p.equipped(weapon), ours);
  }
});

test("a remembered import comes back once its pair prefers the import, and the original after that", () => {
  const first = page(mergeSkins(imported, undefined, [], allOriginal), { "es-guardian-skin": "prime-guardian-all-standard", "es-melee-skin": "melee-holoflare-standard" });
  assert.equal(first.equipped("guardian"), "prime-guardian");
  assert.equal(first.equipped("melee"), "holoflare");
  const later = page(mergeSkins(imported, undefined, [], allImport), Object.fromEntries(first.store));
  assert.equal(later.equipped("guardian"), "prime-guardian-all-standard");
  assert.equal(later.equipped("melee"), "melee-holoflare-standard");
  const none = page([], Object.fromEntries(later.store));
  assert.equal(none.equipped("guardian"), "prime-guardian");
  assert.equal(none.equipped("melee"), "holoflare");
});

test("CustomSkins originals: preferred, the matching import color is hidden; import preferred swaps them", () => {
  const list = imports(custom);
  for (const [family, pair] of custom) {
    const weapon = weaponOf(family);
    for (const [color, value] of Object.entries(pair.colors)) {
      const ours = family + "-" + color, original = ids(value)[0];
      const p = page(mergeSkins(list, undefined, downloads, allOriginal), { [`es-${weapon}-skin`]: ours });
      assert.ok(p.ids(weapon).includes(original) && !p.ids(weapon).includes(ours), ours);
      assert.equal(p.equipped(weapon), original);
      assert.equal(p.tile(weapon, family + "-extra"), p.tile(weapon, original), family);
      const q = page(mergeSkins(list, undefined, downloads, allImport), Object.fromEntries(p.store));
      assert.ok(q.ids(weapon).includes(ours) && !q.ids(weapon).includes(original), ours);
      assert.equal(q.equipped(weapon), ours);
    }
  }
  // without the download the import stands alone; the download stays on offer unless the import is preferred
  assert.ok(page(mergeSkins(list)).ids("operator").includes("ion-operator-standard"));
  assert.deepEqual([...retiredDownloads(list, undefined, allOriginal)], []);
  const retired = retiredDownloads(list, undefined, allImport);
  for (const id of ["l4-oblivion-operator", "l4-cyrax-vandal", "l1-neo-frontier-sheriff", "l2-unicorn-hammer"]) assert.ok(retired.has(id), id);
  assert.ok(!retiredDownloads(list, s => !s.startsWith("ion-"), allImport).has("l4-oblivion-operator"));
});

test("a skin of openVaim never shows beside ours: every color of a paired skin on the list is there", () => {
  const list = JSON.parse(fs.readFileSync(path.join(__dirname, "../native/data/skins/collection.json"), "utf8"));
  const have = new Set(list.map(s => s.id)), families = new Set(list.map(s => s.family));
  const missing = Object.entries(PAIRS).filter(([family]) => families.has(family)).flatMap(([family, pair]) => Object.keys(pair.colors).map(color => family + "-" + color)).filter(id => !have.has(id));
  assert.deepEqual(missing, []);
  // a CustomSkins download with the name of a listed skin is paired with it
  const paired = new Set(custom.flatMap(([, pair]) => Object.values(pair.colors).flatMap(ids)));
  const names = new Set(list.map(s => s.weapon + "|" + s.name.toLowerCase())), folder = path.join(__dirname, "../CustomSkins");
  for (const id of fs.readdirSync(folder)) {
    const file = path.join(folder, id, "manifest.json");
    if (!fs.existsSync(file) || paired.has(id)) continue;
    const skin = JSON.parse(fs.readFileSync(file, "utf8"));
    assert.ok(!names.has(skin.weapon + "|" + skin.name.toLowerCase()), id + " shows beside our " + skin.name);
  }
});

test("favorites follow the skin to the tile that shows it, and the old one is kept", () => {
  const saved = { "es-skin-favorites": JSON.stringify(["vandal:rgx-11z-pro-vandal-all", "operator:ion-operator", "melee:kuronami"]) };
  const p = page(mergeSkins([...imported, ...imports(custom)], undefined, downloads, allOriginal), saved);
  const fav = p.window.favorites();
  for (const key of ["vandal:rgx", "vandal:rgx-11z-pro-vandal-all", "melee:melee-kuronami-no-yaiba", "operator:ion-operator"]) assert.ok(fav.includes(key), key);
  assert.equal(p.tile("operator", "l4-oblivion-operator"), "ion-operator"); // the old Ion keeps the import's favorite
  const q = page(mergeSkins(imported, undefined, [], allImport), { "es-skin-favorites": JSON.stringify(["vandal:rgx", "guardian:prime-guardian"]) });
  for (const key of ["vandal:rgx-11z-pro-vandal-all", "guardian:prime-guardian-all"]) assert.ok(q.window.favorites().includes(key), key);
});

test("other choices stay", () => {
  const p = page(mergeSkins(imported, undefined, [], allOriginal), { "es-vandal-skin": "prelude-vandal", "es-prelude-chroma": "green", "es-sheriff-skin": "arcane-sheriff", "es-melee-skin": "vct-2026-sigil-pacific" });
  assert.equal(p.equipped("vandal"), "prelude-vandal-green");
  assert.equal(p.equipped("sheriff"), "arcane-sheriff");
  assert.equal(p.equipped("melee"), "vct-2026-sigil-pacific");
});

const native = process.env.AIM_NATIVE_ROOT || path.join(__dirname, "../native");
test("the skins imported on this PC show no tile or color twice", { skip: !fs.existsSync(path.join(native, "assets-local/skins.json")) }, t => {
  const home = fs.mkdtempSync(path.join(require("os").tmpdir(), "skin-merge-")); // discover() writes its report here
  t.after(() => fs.rmSync(home, { recursive: true, force: true }));
  const list = discover(app, home, native).list, p = page(list);
  const flat = name => name.toLowerCase().replace(/ (vandal|phantom|ghost|sheriff|guardian|operator)$/, "").replace(/[^a-z0-9]/g, "");
  for (const w of p.window.weapons) {
    const tiles = new Map(), colors = new Set();
    for (const s of w.skins) {
      const name = flat(s.name), tile = s.family || s.id;
      assert.equal(tiles.get(name) ?? tile, tile, w.id + " two tiles: " + s.name);
      tiles.set(name, tile);
      const color = tile + "|" + (s.variant || s.id).toLowerCase();
      assert.ok(!colors.has(color), w.id + " twice: " + color);
      colors.add(color);
    }
  }
  for (const [family] of builtIn) assert.ok(list.some(s => s.family === family || s.wasFamily === family), family);
  t.diagnostic(`${list.length} imported, ${list.filter(s => s.sameAs).length} hidden behind an original, ${list.filter(s => s.replaces).length} replace one`);
});

test("VCT knives: one entry per color once the engine shows the top player outline by state rules", () => {
  const sigil = p => p.ids("melee").filter(id => id.startsWith("vct-2026-sigil-"));
  const before = page([], { "es-melee-skin": "vct-2026-sigil-pacific" });
  assert.equal(sigil(before).length, 10);
  assert.equal(before.equipped("melee"), "vct-2026-sigil-pacific");
  for (const saved of ["vct-2026-sigil-pacific", "vct-2026-sigil-pacific-mvp"]) {
    const p = page([], { "es-melee-skin": saved }, { __aimSkinStateParts: true });
    assert.deepEqual(Array.from(sigil(p)), ["standard", "purple-red", "pacific", "americas", "green"].map(c => "vct-2026-sigil-" + c + "-mvp"));
    assert.ok(!p.gun("melee").skins.some(s => s.id.startsWith("vct-") && /mvp/i.test(s.variant || "")));
    assert.equal(p.equipped("melee"), "vct-2026-sigil-pacific-mvp");
    assert.equal(p.store.get("es-melee-skin"), "vct-2026-sigil-pacific-mvp");
  }
  const karambit = page([], { "es-melee-skin": "vct-2025-karambit-cn" }, { __aimSkinStateParts: true });
  assert.equal(karambit.ids("melee").filter(id => id.startsWith("vct-2025-karambit-")).length, 5);
  assert.equal(karambit.equipped("melee"), "vct-2025-karambit-cn-mvp");
  // without that engine again, the choice returns to the id it had before
  assert.equal(page([], Object.fromEntries(karambit.store)).equipped("melee"), "vct-2025-karambit-cn");
});

test("the engine feature is read from the engine file", t => {
  const dir = fs.mkdtempSync(path.join(require("os").tmpdir(), "engine-mark-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  assert.equal(engineHasStateParts(dir), false);
  fs.writeFileSync(path.join(dir, "aimval-engine.exe"), Buffer.concat([Buffer.alloc(4096), Buffer.from("aimval-feature:skin-state-parts-v1"), Buffer.alloc(16)]));
  assert.equal(engineHasStateParts(dir), true);
  fs.writeFileSync(path.join(dir, "aimval-engine.exe"), Buffer.alloc(9000));
  assert.equal(engineHasStateParts(dir), false);
});

test("warden-skins-v1: the Warden joins the wall only with an installed skin", () => {
  const skin = { id: "prime-warden-standard", weapon: "warden", family: "prime-warden", name: "Prime Warden", variant: "Standard", hasPreview: true };
  assert.equal(page([]).gun("warden"), undefined);
  assert.equal(page([], { "es-warden-skin": skin.id }).store.get("es-warden-skin"), "default");
  const p = page([skin], { "es-warden-skin": skin.id });
  assert.deepEqual([...p.ids("warden")], ["default", skin.id]);
  assert.equal(p.equipped("warden"), skin.id);
  assert.equal(p.window.__aimWardenSkin, skin.id);
});

test("old Kuronami Vandal purple and white (not in Collection) lead to the imported color when it is installed", () => {
  const k = ["standard", "black", "purple", "white"].map(c => ({ id: "kuronami-vandal-all-" + c, weapon: "vandal", family: "kuronami-vandal-all", name: "Kuronami Vandal", variant: c, hasPreview: true }));
  for (const c of ["purple", "white"]) {
    assert.equal(page(mergeSkins(k), { "es-vandal-skin": "kuronami-vandal-" + c }).equipped("vandal"), "kuronami-vandal-all-" + c, c);
    assert.equal(page([], { "es-vandal-skin": "kuronami-vandal-" + c }).equipped("vandal"), "kuronami-vandal-standard", c + " without the import");
  }
});

test("a listed skin that is not here is one download, also on a gun without a skin, and stands in for the older version", () => {
  const groups = { "oni-phantom": "oni-phantom", "oni-phantom-all-standard": "oni-phantom-all", "oni-phantom-all-red": "oni-phantom-all", "blastx-phantom": "blastx-phantom", "new-ares-red": "new-ares" };
  const content = { enabled: true, groupOf: id => groups[id] || null, skin: () => ({ state: "missing", bytes: 5 }) };
  const more = mergeSkins([["oni-phantom-all", "standard", "phantom"], ["oni-phantom-all", "red", "phantom"], ["new-ares", "red", "ares"]]
    .map(([family, color, weapon]) => ({ id: family + "-" + color, weapon, family, name: family, variant: color, hasPreview: true })));
  const p = page([], {}, { __aimContent: content, __aimMoreSkins: more });
  assert.deepEqual(JSON.parse(JSON.stringify(p.window.offers())).filter(o => o[0] !== "vandal"), [["phantom", "blastx-phantom", 0], ["phantom", "oni-phantom-all-standard", 1], ["ares", "new-ares-red", 0]]);
});

// The way a later skin takes: a line in collection.json and its files in a release. Release and game folder are made up.
test("a listed skin is offered, downloads from a release, takes the place of openVaim's older one and can be equipped", async t => {
  const http = require("http"), crypto = require("crypto"), { createStore } = require("../app/content-store.js");
  const { groupFiles, mapIds } = await import("./content-groups.mjs");
  const home = fs.mkdtempSync(path.join(require("os").tmpdir(), "skin-release-"));
  t.after(() => fs.rmSync(home, { recursive: true, force: true }));
  const put = (rel, data) => { const f = path.join(home, rel); fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, data); };
  const skin = { id: "oni-phantom-all-standard", weapon: "phantom", name: "Oni Phantom", family: "oni-phantom-all", variant: "Standard", swatch: "#fff" };
  put("app/collection.js", source("collection.js"));
  put("native/data/skins/collection.json", JSON.stringify([skin]));
  const names = ["content/viewmodels/oni-phantom-all-standard.pack", "content/audio/media/oni-phantom-all/fire1.flac"].map(f => "native/assets-local/" + f);
  const { groups, info } = groupFiles(names, { mapIds: mapIds(), packSkins: [{ ...skin, group: skin.family, media: ["oni-phantom-all"] }] });
  const data = names.map(f => Buffer.from(f.repeat(50))), bytes = Buffer.concat(data);
  const files = names.map((f, i) => ({ path: f, size: data[i].length, sha256: crypto.createHash("sha256").update(data[i]).digest("hex"), tag: "v2.0.0", part: 1,
    offset: i ? data[0].length : 0, length: data[i].length, gz: false, groups: groups.get(f) }));
  put("app/content-list.json", JSON.stringify({ format: 2, groups: info, files: files.map(f => [f.path, f.size, f.groups]) }));
  const server = http.createServer((req, res) => {
    if (req.url.endsWith("/openVaim-manifest.json")) return res.end(JSON.stringify({ format: 2, version: "2.0.0", electron: "1", files: [{ ...files[0], path: "app.asar", groups: undefined }, ...files] }));
    const [, a, b] = /bytes=(\d+)-(\d+)/.exec(req.headers.range);
    res.writeHead(206, { "content-range": `bytes ${a}-${b}/${bytes.length}` }); res.end(bytes.subarray(+a, +b + 1));
  });
  await new Promise(r => server.listen(0, "127.0.0.1", r));
  t.after(() => { server.closeAllConnections(); server.close(); });
  const store = createStore({ list: files.map(f => [f.path, f.size, f.groups]), info, resources: home, userData: path.join(home, "profile"), version: "2.0.0",
    fetchImpl: (url, init) => fetch(String(url).replace("https://github.com", "http://127.0.0.1:" + server.address().port), init), onChange() {}, onFiles() {} });
  const look = () => discover(path.join(home, "app"), home, path.join(home, "native"));

  const before = look(), old = page(before.list);
  assert.deepEqual([before.list.length, before.more.map(s => s.id)], [0, [skin.id]]);
  assert.ok(old.ids("phantom").includes("oni-phantom"));
  store.request("skin:oni-phantom-all");
  for (let i = 0; i < 400 && store.get("skin:oni-phantom-all").state !== "installed"; i++) await new Promise(r => setTimeout(r, 10));
  assert.equal(store.get("skin:oni-phantom-all").state, "installed", store.get("skin:oni-phantom-all").error);
  names.forEach((f, i) => assert.ok(fs.readFileSync(path.join(home, f)).equals(data[i]), f));
  const now = page(look().list, { "es-phantom-skin": "oni-phantom" });
  assert.ok(now.ids("phantom").includes(skin.id) && !now.ids("phantom").includes("oni-phantom"));
  assert.equal(now.equipped("phantom"), skin.id); // whoever had openVaim's older one equipped now has this one
});

// Skin upgrade levels: the menu list and the choice the Collection keeps.
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const root = path.join(__dirname, "..");
const data = JSON.parse(fs.readFileSync(path.join(root, "native/data/skins/levels.json"), "utf8"));

function menu(saved, skins = data.skins) {
  const source = fs.readFileSync(path.join(root, "app/collection.js"), "utf8").replace(/\r\n/g, "\n");
  const block = source.slice(source.indexOf("  const LEVELS_KEY"), source.indexOf("  function familyOf("));
  const store = saved === undefined ? {} : { "es-skin-levels": saved };
  const context = {
    window: { __aimSkinLevels: skins }, state: { preview: "gaias-vengeance-vandal-all-standard" }, store,
    localStorage: { getItem: k => store[k] ?? null, setItem: (k, v) => { store[k] = v; } },
    esc: v => String(v), SVG: { check: "<svg></svg>" }, familyOf: (w, cur) => ({ levels: [], chromas: w.skins, members: w.skins.filter(s => s.family === cur.family) }),
  };
  vm.runInNewContext(block + "\nObject.assign(globalThis, { upgradesOf, pickLevel, keepLevel, upgradeRow, levelPic });", context);
  const ids = data.skins.find(s => s.family === "gaias-vengeance-vandal-all").ids;
  context.w = { skins: ids.map(id => ({ id, family: "gaias-vengeance-vandal-all" })) };
  context.up = id => context.upgradesOf(context.w.skins.find(s => s.id === id), context.familyOf(context.w, { family: "gaias-vengeance-vandal-all" }));
  context.ids = ids;
  return context;
}

test("every skin starts at its highest level and a lower one is kept", () => {
  const m = menu();
  const max = m.up(m.ids[0]).max;
  assert.equal(m.up(m.ids[0]).n, max);
  m.pickLevel(m.w, 1);
  assert.equal(m.store["es-skin-levels"], undefined, "a look at a level is not equipping it");
  assert.deepEqual([m.up(m.ids[0]).n, m.up(m.ids[0]).have], [1, max]);
  assert.match(m.upgradeRow(m.up(m.ids[0])), /aria-checked="true" class="is-lit is-cur[^"]*" data-level="1"/);
  assert.equal(m.keepLevel(m.w, m.ids[0]), true);
  assert.deepEqual(JSON.parse(m.store["es-skin-levels"]), { "gaias-vengeance-vandal-all": 1 });
  assert.deepEqual([m.up(m.ids[0]).n, m.up(m.ids[0]).have], [1, 1]);
  m.pickLevel(m.w, max);
  m.keepLevel(m.w, m.ids[0]);
  assert.deepEqual(JSON.parse(m.store["es-skin-levels"]), {});
});

test("other colours play the highest level; a lower level goes back to the first colour", () => {
  const m = menu('{"gaias-vengeance-vandal-all":2}');
  const other = m.ids.at(-1), max = m.up(other).max;
  assert.equal(m.up(other).n, max);
  m.state.preview = other;
  m.pickLevel(m.w, max);
  assert.equal(m.state.preview, other);
  assert.deepEqual(JSON.parse(m.store["es-skin-levels"]), { "gaias-vengeance-vandal-all": 2 });
  m.pickLevel(m.w, 1);
  assert.equal(m.state.preview, m.ids[0]);
  assert.equal(m.up(m.ids[0]).n, 1);
});

test("a level whose own look is missing can't be equipped", () => {
  const m = menu(), e = m.window.__aimSkinLevels.find(s => s.family === "gaias-vengeance-vandal-all"), was = e.levels[0].otherLook;
  e.levels[0].otherLook = "x"; m.pickLevel(m.w, 1);
  assert.equal(m.up(m.ids[0]).na, true);
  e.levels[0].pic = "gaias-vengeance-vandal-all-l1"; assert.equal(m.up(m.ids[0]).na, false); delete e.levels[0].pic;
  if (was === undefined) delete e.levels[0].otherLook; else e.levels[0].otherLook = was;
});

test("broken saved values and skins without data fall back", () => {
  for (const saved of ["nope", "[]", "null", '{"gaias-vengeance-vandal-all":9}', '{"gaias-vengeance-vandal-all":"1"x}']) {
    const m = menu(saved);
    assert.equal(m.up(m.ids[0]).n, m.up(m.ids[0]).max);
  }
  const m = menu();
  assert.equal(m.upgradesOf({ id: "unknown" }, { levels: [], members: [] }), null);
});

test("the picture follows the level, for the first colour only", () => {
  const skins = JSON.parse(JSON.stringify(data.skins)), e = skins.find(s => s.family === "gaias-vengeance-vandal-all");
  e.levels.forEach(l => { delete l.pic; delete l.look; delete l.otherLook; });
  e.levels[0].otherLook = true;
  e.levels[1].look = "gaias-vengeance-vandal-all-lv2";
  e.levels.at(-1).pic = "gaias-vengeance-vandal-all-pic9";
  const top = menu(undefined, skins);
  assert.equal(top.levelPic("vandal", e.base[0]), "/aim-ui/collection/vandal--gaias-vengeance-vandal-all-pic9.png");
  assert.equal(top.levelPic("vandal", e.ids.at(-1)), null);
  assert.equal(top.levelPic("vandal", "unknown"), null);
  const low = menu('{"gaias-vengeance-vandal-all":1}', skins);
  assert.equal(low.levelPic("vandal", e.base[0]), null);
  // looking at another level shows that level's picture before it is equipped.
  low.state.preview = e.base[0];
  low.pickLevel(low.w, e.levels.length);
  assert.equal(low.levelPic("vandal", e.base[0]), "/aim-ui/collection/vandal--gaias-vengeance-vandal-all-pic9.png");
});

test("the menu only names looks and pictures that are installed", () => {
  const os = require("node:os"), { discover } = require("../app/custom-skins.js");
  const home = fs.mkdtempSync(path.join(os.tmpdir(), "looks-"));
  try {
    const native = path.join(home, "native"), pics = path.join(home, "site/aim-ui/collection"), packs = path.join(native, "assets-local/content/viewmodels");
    for (const d of [path.join(native, "data/skins"), pics, packs]) fs.mkdirSync(d, { recursive: true });
    fs.writeFileSync(path.join(native, "data/skins/levels.json"), JSON.stringify({ skins: [{ family: "a-vandal", weapon: "vandal", ids: ["a"], base: ["a"], levels: [
      { label: "One", otherLook: true, look: "a-vandal-lv1", pic: "a-vandal-pic1" }, { label: "Two", otherLook: true, look: "a-vandal-lv2", pic: "a-vandal-pic2" }, { label: "Three" }] }] }));
    fs.writeFileSync(path.join(packs, "a-vandal-lv1.pack"), "");
    fs.writeFileSync(path.join(pics, "vandal--a-vandal-pic1.png"), "");
    const levels = discover(path.join(root, "app"), home, native).levels[0].levels;
    assert.deepEqual(levels, [{ label: "One", look: "a-vandal-lv1", pic: "a-vandal-pic1" }, { label: "Two", otherLook: true }, { label: "Three" }]);
  } finally { fs.rmSync(home, { recursive: true, force: true }); }
});

test("the level data has no asset paths and only known shapes", () => {
  assert.ok(data.skins.length > 20);
  assert.doesNotMatch(JSON.stringify(data), /\/Game\/|\.uasset/);
  for (const s of data.skins) assert.ok(s.levels.length >= 1 && s.levels.length <= 5 && s.levels.every(l => l.label), s.family);
});

test("finishers-off-v1: a Finisher level says Kill banner unless the skin's finisher is installed", () => {
  const { skinLevels } = require("../app/custom-skins.js");
  const os = require("node:os"), dir = fs.mkdtempSync(path.join(os.tmpdir(), "levels-"));
  try {
    fs.mkdirSync(path.join(dir, "data/skins"), { recursive: true });
    fs.mkdirSync(path.join(dir, "assets-local/content/finishers"), { recursive: true });
    const skin = { family: "x-vandal", weapon: "vandal", tier: "Exclusive", ids: ["x-vandal-standard"], base: ["x-vandal-standard"],
      levels: [{ item: null, label: "Base look" }, { item: "Finisher", label: "Finisher" }] };
    fs.writeFileSync(path.join(dir, "data/skins/levels.json"), JSON.stringify({ skins: [skin] }));
    const labels = () => skinLevels(dir)[0].levels.map(l => l.label);
    assert.deepEqual(labels(), ["Base look", "Kill banner"], "no finishers.json");
    fs.writeFileSync(path.join(dir, "data/skins/finishers.json"), JSON.stringify({ "x-vandal-standard": "fire" }));
    assert.deepEqual(labels(), ["Base look", "Kill banner"], "named but no pack");
    fs.writeFileSync(path.join(dir, "assets-local/content/finishers/fire.pack"), "");
    assert.deepEqual(labels(), ["Base look", "Finisher"], "named and installed");
    fs.writeFileSync(path.join(dir, "data/skins/finishers.json"), "{}");
    assert.deepEqual(labels(), ["Base look", "Kill banner"], "all off");
  } finally { fs.rmSync(dir, { recursive: true, force: true }); }
});

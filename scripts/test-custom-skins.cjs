// Exercise folder and menu discovery without requiring installed game assets.
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { discover } = require("../app/custom-skins.js");

// Only the index is used for discovery. The native reader checks the payload checksum.
function index(id) {
  const header = Buffer.alloc(76);
  header.write("AIMVALPK");
  header.writeUInt32LE(1, 8);
  const number = n => { const b = Buffer.alloc(8); b.writeBigUInt64LE(BigInt(n)); return b; };
  const records = ["json", "bin"].map(ext => {
    const name = Buffer.from("aim-viewmodel/" + id + "." + ext);
    return Buffer.concat([number(name.length), name, number(1), Buffer.alloc(1)]);
  });
  const data = Buffer.concat([header, number(records.length), ...records, number(0)]);
  data.writeBigUInt64LE(BigInt(data.length - 36), 20);
  return data;
}

function fixture(t) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "openvaim-skin-"));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  function put(rel, data) {
    const file = path.join(root, rel);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, typeof data === "string" || Buffer.isBuffer(data) ? data : JSON.stringify(data));
  }
  put("app/collection.js", '[{ id: "stock" }, {"id":"reserved"}]');
  put("native/assets-local/content/viewmodels/native-default.pack", "reserved");
  function add(id, weapon = "vandal") {
    put("CustomSkins/" + id + "/manifest.json", { version: 1, id, name: "Demo", weapon });
    put("CustomSkins/" + id + "/viewmodel/" + id + ".pack", index(id));
  }
  return { add, put, root, load: () => discover(path.join(root, "app")) };
}

test("empty CustomSkins with a Git placeholder passes discovery and preflight", async t => {
  const { put, load, root } = fixture(t);
  put("CustomSkins/.gitkeep", "");
  assert.deepEqual(load().list, []);
  await require("./check-skins.cjs").checkSkins(root, []);
});

test("empty catalog, model-only skins and optional files", t => {
  const { add, put, load, root } = fixture(t);
  assert.deepEqual(load().list, []);
  add("demo");
  add("knife", "melee");
  put("CustomSkins/demo/ui/thumbnail.png", "invalid");
  const result = load();
  assert.equal(result.env.AIMVAL_SKIN_ROOT, path.join(root, "CustomSkins"));
  assert.equal(result.env.AIMVAL_SKIN_LIST, "demo:vandal:;knife:melee:");
  assert.deepEqual(result.errors, []);
  assert.equal(result.list[0].hasPreview, false);
  assert.equal(result.warnings[0].feature, "thumbnail");
});

test("variants inherit the parent pack and isolate invalid overrides", t => {
  const { add, put, load } = fixture(t);
  add("demo");
  const prefix = "CustomSkins/demo/variants/";
  put(prefix + "teal/variant.json", { version: 1, name: "Teal", swatch: "#00aaaa" });
  put(prefix + "bad/variant.json", { version: 1, name: "Bad" });
  put(prefix + "bad/viewmodel/override.pack", "truncated");
  const { list, env, warnings } = load();
  assert.equal(env.AIMVAL_SKIN_LIST, "demo:vandal:;demo--teal:vandal:D");
  assert.equal(list[0].family, list[1].family);
  assert.equal(list[1].swatch, "#00aaaa");
  assert.equal(warnings[0].feature, "variants");
});

test("reserved menu and native IDs stay protected before and after an asset download", t => {
  const { add, put, root } = fixture(t);
  put("app/content-list.json", { files: [["native/assets-local/content/viewmodels/later.pack", 32]] });
  for (const id of ["stock", "reserved", "native-default", "later", "own"]) add(id);
  const result = discover(path.join(root, "app"), root, path.join(root, "native"));
  assert.deepEqual(result.list.map(s => s.id), ["own"]);
  assert.equal(result.errors.length, 4);
});

test("all standard gun families and melee load independently, ability weapons stay excluded", t => {
  const { add, put, load } = fixture(t);
  const ids = "classic shorty frenzy ghost bandit sheriff stinger spectre bucky judge bulldog guardian warden phantom vandal marshal outlaw operator ares odin melee".split(" ");
  for (const weapon of ids) {
    const id = "sample-" + weapon;
    add(id, weapon);
    put("CustomSkins/" + id + "/variants/alt/variant.json", { version: 1, name: "Alt" });
  }
  const result = load();
  assert.deepEqual(result.errors, []);
  assert.equal(result.list.length, ids.length * 2);
  for (const weapon of ids) {
    const rows = result.list.filter(s => s.weapon === weapon);
    assert.deepEqual(rows.map(s => s.id).sort(), ["sample-" + weapon, "sample-" + weapon + "--alt"]);
    assert.equal(rows[0].family, rows[1].family);
  }
  for (const weapon of ["headhunter", "tourdeforce"]) add("skip-" + weapon, weapon);
  const filtered = load();
  assert.equal(filtered.errors.length, 2);
  assert.deepEqual(filtered.list, result.list);
});

test("listed skins count while their pack is here, and the rest are offered when this build can download them", t => {
  const f = fixture(t), skin = (family, color) => ({ id: family + "-" + color, weapon: "phantom", name: family, family, variant: color, swatch: "#fff" });
  f.put("native/data/skins/collection.json", [skin("here", "red"), skin("oni-phantom-all", "standard"), skin("nowhere", "red")]);
  f.put("native/assets-local/content/viewmodels/here-red.pack", "x");
  f.put("app/content-list.json", { format: 2, files: [], groups: { "skin:oni-phantom-all": { ids: ["oni-phantom-all-standard"] }, "skin:here": { ids: ["here-red"] } } });
  f.put("app/site/aim-ui/collection/phantom--here-red.png", "x");
  const got = f.load();
  assert.deepEqual(got.list.map(s => [s.id, s.hasPreview]), [["here-red", true]]);
  assert.deepEqual(got.more.map(s => [s.id, s.replaces]), [["oni-phantom-all-standard", "oni-phantom"]]);
  // The list a PC made while importing goes first.
  f.put("native/assets-local/skins.json", [skin("mine", "red")]);
  assert.deepEqual([f.load().list.map(s => s.id), f.load().more], [["mine-red"], []]);
});

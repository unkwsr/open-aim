const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const ranks = require("../app/enemy-rank");
const root = path.join(__dirname, "../scenarios");
let total = 0, enabled = 0, sizes = 0;
const maps = new Set(), types = {};
const realMaps = new Set("ascent bonsai triad plummet jam infinity rook duality juliett pitt port canyon".split(" "));
for (const file of fs.readdirSync(root).filter(x => x.endsWith(".json"))) {
  const {item, scene} = JSON.parse(fs.readFileSync(path.join(root, file)));
  const doc = typeof scene.doc === "string" ? JSON.parse(scene.doc) : scene.doc;
  const shots = d => d.actors.flatMap(a => a.behaviors || []).filter(b => b.kind === "shooter");
  const ranked = ranks.sceneWithRank(scene, "gold");
  const armed = typeof ranked.doc === "string" ? JSON.parse(ranked.doc) : ranked.doc;
  const original = structuredClone(doc);
  ranks.applyCombat(original, JSON.stringify({mode:"auto",reactive:true}), item);
  assert.equal(shots(original).length, shots(doc).length, file);
  const expected = realMaps.has(doc.environment?.map ?? item.mapId) && ["aim","hold","moment","flash"].includes(item.type)
    && !doc.rules.trackNoFire && !doc.rules.isoDuel && !doc.rules.razeIntercept;
  if (expected) {
    for (const [index, a] of doc.actors.entries()) {
      if (a.body?.shape !== "humanoid") continue;
      const updated = original.actors[index];
      assert.equal(updated.hitSlow, a.hitSlow ?? true, file);
      assert.equal(!!updated.aimLightTag, a.hitSlow == null, file);
    }
    maps.add(doc.environment?.map ?? item.mapId);
    types[item.type] = (types[item.type] || 0) + 1;
  }
  const check = (mode, reactive, metadata) => {
    const copy = structuredClone(armed);
    ranks.applyCombat(copy, JSON.stringify({mode, reactive, ...ranks.COMBAT.silver}), metadata, mode === "custom");
    if (!expected || !metadata || mode === "classic") assert.deepEqual(copy, armed, file);
    for (const shot of shots(copy)) {
      if (expected && metadata && mode !== "classic") assert.equal(!!shot.humanized?.reactive, reactive, file);
      if (mode === "classic") assert.equal(shot.humanized, undefined, file);
      else if (shot.humanized) assert.equal(shot.humanized.reactionMs, mode === "custom" ? 360 : 305, file);
    }
    return shots(copy).some(b => b.humanized?.reactive);
  };
  const active = check("auto", true, item);
  assert.equal(ranks.supportsReactions(scene, item), active, file);
  const slots = ranks.countOptions(scene, item);
  assert.equal(active, expected, file);
  if (!expected) assert.equal(slots, null, file);
  const count = n => JSON.stringify({mode:"classic", mapCounts:{[item.mapId]:n}});
  const unchanged = structuredClone(doc);
  for (const invalid of ["{}", "bad", count(0), count(4), count(5.5), count("5"), count(null)]) {
    assert.equal(ranks.applyBotCount(unchanged, invalid, item), false, file);
  }
  assert.equal(ranks.applyBotCount(unchanged, count(5), {...item, type:"basic"}), false, file);
  assert.deepEqual(unchanged, doc, file);
  if (slots) {
    assert.equal(slots.min, 5);
    const fixed = doc.spawners.reduce((n,s)=>n+s.maxAlive,0);
    assert.equal(slots.max, fixed + (doc.dispatchers || []).length, file);
    assert(slots.standard >= slots.min && slots.standard <= slots.max, file);
    if (file.startsWith("corrode-a-main-attack")) assert.deepEqual([slots.standard,slots.max],[15,18]);
    for (let n = 5; n <= slots.max + 1; ++n) {
      const d = structuredClone(doc);
      ranks.applyBotCount(d, count(n), item);
      const pick = d.rules.spawnerPick;
      const ids = new Set(d.spawners.map(s=>s.id));
      assert.equal(ids.size,d.spawners.length,file);
      const pool = new Set(pick?.pool || []);
      for(const id of pool) assert(ids.has(id),file);
      assert((pick?.count ?? 0) <= pool.size, file);
      const always = d.spawners.filter(s=>!pool.has(s.id)).reduce((t,s)=>t+s.maxAlive,0);
      assert.equal(always + (pick?.count || 0) + slots.reserved, Math.min(n, slots.max), file);
      if (n < slots.max && n <= doc.spawners.length + slots.reserved) assert.equal(pool.size,doc.spawners.length,file);
      assert.deepEqual(d.dispatchers,doc.dispatchers,file);
      assert.deepEqual(d.actors,doc.actors,file);
      sizes++;
    }
  } else assert.equal(ranks.applyBotCount(unchanged, count(5), item), false, file);
  assert.equal(check("custom", true, item), active, file);
  assert.equal(check("classic", true, item), false, file);
  assert.equal(check("auto", false, item), false, file);
  assert.equal(check("auto", true, null), false, file);


  total++;
  if (active) enabled++;
}
assert.deepEqual(maps, realMaps);
assert.deepEqual(Object.keys(types).sort(), ["aim","flash","hold","moment"]);
console.log({total,enabled,excluded:total-enabled,maps:maps.size,types,sizes});
const route = require("../scenarios/corrode-a-main-attack-pre-aim-easy.json");
const base = typeof route.scene.doc === "string" ? JSON.parse(route.scene.doc) : route.scene.doc;
function movement(id, settings) {
  const doc = ranks.applyRank(base, id);
  ranks.applyCombat(doc, JSON.stringify({ reactive: true, ...settings }), route.item, settings.mode === "custom");
  return doc.actors.flatMap(a => a.behaviors).find(b => b.humanized?.reactive).humanized;
}
const customScene = ranks.sceneWithRank(route.scene, "custom");
assert(customScene.sceneHash.endsWith("-rcustom"));
assert.equal(ranks.info(route.scene,"custom").rank,"custom");
assert.equal(movement("gold",{shootFirst:false}).shootFirst,false);
assert.equal(movement("radiant",{mode:"auto",accuracy:1}).accuracy,87);
let previous;
for (const id of ranks.IDS.slice(1)) {
  const current = movement(id, {mode:"auto"});
  assert.deepEqual(current, {...ranks.COMBAT[id], reactive:true, shootFirst:true});
  if (previous) {
    assert(current.reactionMs < previous.reactionMs && current.accuracy > previous.accuracy);
    assert(current.headShare > previous.headShare);
    assert(current.counterStrafe > previous.counterStrafe && current.strafeCm > previous.strafeCm);
    assert(current.crouchDelayMs < previous.crouchDelayMs && current.crouchHoldMs < previous.crouchHoldMs);
  }
  previous = current;
}
const custom = {strafeChance:32, stepSpeed:71, counterStrafe:0, crouchDelayMs:0, crouchHoldMs:820, strafeCm:145};
assert.deepEqual(movement("gold", {mode:"custom", ...custom}), {...ranks.COMBAT.gold, ...custom, reactive:true, shootFirst:true});
assert.deepEqual(movement("gold", {mode:"custom", accuracy:5}), {...ranks.COMBAT.gold, accuracy:5, reactive:true, shootFirst:true});
assert.deepEqual(movement("gold", {mode:"custom", stepSpeed:0, strafeChance:120}), {...ranks.COMBAT.gold, reactive:true, shootFirst:true});
// Unarmed route strafers can tap independently. No extra shooter, aim profile
// or reactive strafe should be required, even with the rank set to Off.
const tapDoc = (mode, crouchTaps, reactive, type = "aim") => {
  const doc = ranks.applyRank(base, "off");
  const a = doc.actors.find(a=>a.body?.shape==="humanoid");
  a.behaviors = [{ kind:"strafe", counterStrafe:true }];
  ranks.applyCombat(doc,JSON.stringify({mode,crouchTaps,reactive}),{...route.item,type});
  assert.equal(a.behaviors.length,1);
  assert.equal(a.behaviors[0].kind,"strafe");
  return !!a.aimCrouchTaps;
};
assert.equal(tapDoc("auto",undefined,false), true);
assert.equal(tapDoc("custom",true,false), true);
assert.equal(tapDoc("auto",false,true), false);
assert.equal(tapDoc("classic",true,true), false);
assert.equal(tapDoc("auto",true,true,"hold"), true);
assert.equal(tapDoc("auto",true,true,"basic"), false);
for (const explicit of [true, false]) {
  const doc = ranks.applyRank(base, "off");
  const actor = doc.actors.find(a => a.body?.shape === "humanoid");
  actor.hitSlow = explicit;
  ranks.applyCombat(doc, "{}", route.item);
  assert.equal(actor.hitSlow, explicit);
  assert.equal(actor.aimLightTag, undefined);
}
for (const replay of [{live:1}, {live:2,copy:1}, {live:3}]) {
  const doc = ranks.applyRank(base, "gold");
  const actor = doc.actors.find(a => a.behaviors.some(b => b.kind === "shooter"));
  actor.behaviors.unshift({kind:"replay", ...replay});
  const before = structuredClone(actor);
  ranks.applyCombat(doc, JSON.stringify({reactive:true}), route.item);
  assert.deepEqual(actor, before);
}
for (const map of ["aimrush1","fastreflex","range","unlisted"]) {
  const doc = ranks.applyRank(base, "gold");
  doc.environment.map = map;
  const before = structuredClone(doc);
  ranks.applyCombat(doc, JSON.stringify({reactive:true}), route.item);
  assert.deepEqual(doc, before);
  assert.equal(ranks.countOptions({doc}, route.item), null);
}
for (const enabled of [true,false]) {
  const doc = ranks.applyRank(base, "gold");
  ranks.applyCombat(doc, JSON.stringify({mode:"auto", reactive:true, crouchTaps:enabled}), route.item);
  const reactive = doc.actors.filter(a=>a.behaviors.some(b=>b.humanized?.reactive));
  assert(reactive.length > 0);
  for (const a of reactive) assert.equal(!!a.aimCrouchTaps,enabled);
}
console.log("Rank curves, Custom overrides, legacy settings and independent crouch taps passed");

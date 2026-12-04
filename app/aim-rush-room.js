// Aim Rush bot count (aim-rush-bots-v1, 27 Nov 2026). The Aim Rush Layout 1 / 2 cards get a BOTS < n > row under the
// enemy rank badge (aim-rush-bots-ui.js), 1-10 bots. main.js keeps the pick in <userData>/aim-rush-room.json and
// applies it here when the game asks for the card's scene (SCENE_PREFIX). The cards are made with 5 bots (one
// dispatcher + one template each); more bots are copies of those (own ids, so each keeps its own model).
// aim-rush-mirror-v1: "Mirror" on the card makes the bots copy your movement like CS2's bot_mimic 1 (default
// bot_mimic_yaw_offset 180): each bot does your moves turned around, so it goes the opposite way to you (you step left,
// it steps to your right; you walk forward, it walks toward you), jumps and crouches with you. Uses the game's Mirror
// bot (replay live:1: side -1, depth -1 = your movement x -1) from where the bot spawned (tools/patch-mirror-spawn.cjs).
// rush-mimic-v1 (tools/patch-rush-mimic.cjs): copies your step each tick (a box blocks it, no catch-up / zoom) and
// its shooter may only fire while you fire (within 0.2 s of your last shot); aim and reaction come from the card rank.
"use strict";

const CODES = { a17a005000000110: 1, a17a005000000120: 2, a17a008000000120: 4 };
const MADE = 5, MAX = 5;
const isCard = (code) => Object.prototype.hasOwnProperty.call(CODES, code);

function clean(p) {
  const n = Number(p && typeof p === "object" ? p.bots : p);
  return { bots: Number.isInteger(n) && n >= 1 && n <= MAX ? n : MADE, mirror: !!(p && typeof p === "object" && p.mirror === true) };
}

// Hunter replay (live 2) -> Mirror (live 1), keeping its spot, boxes and bounds.
function mirrorBot(a) {
  for (const b of a.behaviors || []) {
    if (!b || b.kind !== "replay" || b.live !== 2) continue;
    for (const k of ["hold", "runSpeed", "holdRange", "jiggle", "closeRange", "fight", "peekFrom", "peekDir", "peekDist", "gridKey", "leakRange", "leakBox"]) delete b[k];
    Object.assign(b, { live: 1, mimic: 1, fireWhen: "sees", hold: "move", tx: 0, tz: 1, side: -1, depth: -1, lag: 0, reach: 1, maxSpeed: 14 }); // rush-mimic-v1 (tools/patch-rush-mimic.cjs)
  }
}

function apply(scene, picks) {
  if (!scene) return scene;
  const { bots: n, mirror } = clean(picks);
  if (n === MADE && !mirror) return scene;
  let doc;
  try { doc = typeof scene.doc === "string" ? JSON.parse(scene.doc) : JSON.parse(JSON.stringify(scene.doc)); } catch { return scene; }
  if (!doc || !Array.isArray(doc.dispatchers) || !doc.dispatchers.length || !doc.waves || !Array.isArray(doc.waves.plans)) return scene;
  const base = doc.dispatchers.slice(), actors = new Map((doc.actors || []).map((a) => [a.id, a]));
  const list = [];
  for (let k = 0; k < n; k++) {
    const src = base[k % base.length];
    if (k < base.length) { list.push(src); continue; }
    const d = JSON.parse(JSON.stringify(src));
    d.id = `dispatcher-${k + 1}`;
    for (const r of d.routes || []) {
      const t = actors.get(r.templateId);
      if (!t) continue;
      const copy = JSON.parse(JSON.stringify(t));
      copy.id = `actor-${k + 1}`;
      if (copy.body) { copy.body.look = k % 2 ? "jett" : "sova"; copy.body.weapon = k % 2 ? "vandal" : "phantom"; } // keep the Sova / Jett mix
      actors.set(copy.id, copy);
      r.templateId = copy.id;
    }
    list.push(d);
  }
  doc.dispatchers = list;
  const ids = list.map((d) => d.id);
  for (const plan of doc.waves.plans) if (Array.isArray(plan.bots)) {
    const at = plan.bots[0] ? plan.bots[0].at : 0;
    plan.bots = ids.map((d) => ({ d, at }));
  }
  const used = new Set(list.flatMap((d) => (d.routes || []).map((r) => r.templateId)));
  doc.actors = [...actors.values()].filter((a) => used.has(a.id));
  if (mirror) doc.actors.forEach(mirrorBot);
  const text = JSON.stringify(doc);
  return {
    ...scene,
    doc: typeof scene.doc === "string" ? text : doc,
    docBytes: Buffer.byteLength(text),
    sceneHash: `${scene.sceneHash || "scene"}${n === MADE ? "" : `-b${n}`}${mirror ? "-m" : ""}`,
  };
}

module.exports = { CODES, MADE, MAX, isCard, clean, apply };

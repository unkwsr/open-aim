// drill-tweaks-v1 (2 Dec 2026): two per-drill picks from the Match lobby's bottom row (match-lobby.js):
// round length (seconds) and headshots only (body / leg hits do no damage; tools/patch-headshot-only.cjs).
// main.js keeps them in <userData>/drill-tweaks.json and applies them here when the game asks for the scene.
"use strict";

const LENGTHS = [30, 60, 90, 120, 180, 300];
// tracking-settings-v1 (2 Dec 2026): BOT TRACKING / BOT TRACKING 360 (rules.trackNoFire) get three more picks:
// bot speed, distance and movement. Each list starts with the drill as made ("normal" / "stopgo").
const TRACK = {
  speed: { slow: 4, normal: 5.4, fast: 6.75 },               // m/s (5.4 = running with a rifle, 6.75 = knife out)
  dist: { near: [5, 4], normal: [8, 6], far: [12, 9] },      // [BOT TRACKING lane distance, BOT TRACKING 360 circle radius] m
  move: {                                                    // run / stop times (s) and, for 360, chance to turn round
    stopgo: { move: [1, 2.2], stop: [0.35, 0.8], flip: 0.5 },
    smooth: { move: [30, 30], stop: [0, 0], flip: 0 },       // never stops: lane = edge to edge, 360 = one way round
    erratic: { move: [0.25, 0.8], stop: [0.08, 0.3], flip: 0.7 },
  },
};
const TRACK_KEYS = { trSpeed: "speed", trDist: "dist", trMove: "move" };
const okCode = (code) => typeof code === "string" && /^[a-z0-9-]{1,64}$/i.test(code);

// { seconds?: one of LENGTHS, heads?: true }; nothing set = the drill as made.
function clean(t) {
  const out = {};
  if (t && typeof t === "object") {
    if (LENGTHS.includes(t.seconds)) out.seconds = t.seconds;
    if (t.heads === true) out.heads = true;
    if (["2", "3", "4", "5"].includes(t.trBots)) out.trBots = t.trBots; // air-tracking-v2: AIR TRACKING bot count
    for (const [k, list] of Object.entries(TRACK_KEYS)) if (typeof t[k] === "string" && Object.hasOwn(TRACK[list], t[k]) && t[k] !== "normal" && t[k] !== "stopgo") out[k] = t[k];
  }
  return out;
}

// headshots-only-scope-v1: Headshots only is for Aim Rush and Aim Reflex drills only (not map drills).
// the drill's one strafe bot with stopGo (lane) or orbit (circle), when the scene is a tracking drill
function trackBot(doc) {
  if (!doc || !doc.rules || doc.rules.trackNoFire !== true || !Array.isArray(doc.actors) || doc.actors.length !== 1) return null;
  const a = doc.actors[0], st = (a.behaviors || []).find((b) => b && b.kind === "strafe" && (b.stopGo || b.orbit || b.airHop));
  return st ? { actor: a, strafe: st } : null;
}
// air-tracking-v1: "lane" (BOT TRACKING), "ring" (360), "air" (AIR TRACKING: only Bot speed applies), or false
function isTracking(scene) {
  if (!scene) return false;
  try { const tb = trackBot(typeof scene.doc === "string" ? JSON.parse(scene.doc) : scene.doc); return tb ? (tb.strafe.airHop ? "air" : tb.strafe.orbit ? "ring" : "lane") : false; } catch { return false; }
}
// AIR TRACKING hop speed range per Bot speed pick (m/s)
const AIR_SPEED = { slow: [7, 9], normal: [9, 12], fast: [11, 14] };
// where extra AIR TRACKING bots start (the first one starts at 3, -7); all inside the Foundry's 9.5 m box (foundry-v2, 28 m), off pads / columns / ramps
const AIR_SPOTS = [[-7, -3], [-3, 7], [7, 3], [-3, -9]];

const headsAllowed = (scene, doc) => /^(aimrush|fastreflex)/.test((doc.environment && doc.environment.map) || "") || /^Aim (Rush|Reflex)\b/i.test(scene.name || "");

// where the bot stands: its spawner (doc.spawners, actorTemplateId = the actor); the lane / circle is round that spot
const spawnerOf = (doc, a) => (doc.spawners || []).find((s) => s && s.actorTemplateId === a.id && s.position);
// tracking-settings-v1 rail: the floor marks under the bot's path follow the Distance pick (user). BOT TRACKING's lane
// strip ("lane" block, tools/rooms/grey-room.mjs) moves to the bot's line; BOT TRACKING 360's "ring-<i>" strips are
// laid again round the new circle (same count, angle and rotation, length grown with the circle).
function moveLane(doc, z) { for (const b of doc.blocks || []) if (b && b.id === "lane" && b.position) b.position.z = z; }
function moveRing(doc, c, r) {
  const ring = (doc.blocks || []).filter((b) => b && /^ring-\d+$/.test(b.id) && b.position && b.size);
  for (const b of ring) {
    const a = Math.atan2(b.position.z - c.z, b.position.x - c.x);
    b.position.x = c.x + r * Math.cos(a); b.position.z = c.z + r * Math.sin(a);
    b.size.x = 2 * Math.PI * r / ring.length + 0.02;
  }
}

// smoke-round-v1 (4 Dec 2026, user: with a longer round the Omen smoke went away early and you could see the bots
// spawn): every smoke in the scene stays up until the round ends, whatever round length is picked.
// life = seconds from its deploy second ("at") to the round end (+1 s so it never fades just before the end);
// the game allows 1800 s at most (aim-smoke-life-1800).
function smokeToRoundEnd(doc) {
  const smokes = Array.isArray(doc.props) ? doc.props.filter((p) => p && p.kind === "smoke") : [];
  if (!smokes.length) return false;
  const round = Number(doc.rules?.duration) > 0 ? Number(doc.rules.duration) : 1800;
  let changed = false;
  for (const s of smokes) {
    const need = Math.min(1800, Math.max(1, round - (Number(s.at) || 0) + 1));
    if (!(s.life >= need)) { s.life = need; changed = true; }
  }
  return changed;
}

function apply(scene, tweak) {
  const t = clean(tweak);
  if (!scene) return scene;
  let doc;
  try { doc = typeof scene.doc === "string" ? JSON.parse(scene.doc) : JSON.parse(JSON.stringify(scene.doc)); } catch { return scene; }
  if (!doc || !doc.rules || typeof doc.rules !== "object") return scene;
  if (!t.seconds && !t.heads && !t.trSpeed && !t.trDist && !t.trMove && !t.trBots) // no picks: only the smoke fix
    return smokeToRoundEnd(doc) ? { ...scene, doc: typeof scene.doc === "string" ? JSON.stringify(doc) : doc } : scene;
  if (t.seconds) doc.rules.duration = t.seconds;
  smokeToRoundEnd(doc);
  if (t.heads && headsAllowed(scene, doc)) doc.rules.headshotOnly = true;
  const tb = (t.trSpeed || t.trDist || t.trMove || t.trBots) && trackBot(doc);
  if (tb) { // tracking-settings-v1
    const st = tb.strafe, a = tb.actor;
    if (st.airHop) { // air-tracking-v1: only the hop speed range changes
      if (t.trSpeed) { st.airHop.speed = [...AIR_SPEED[t.trSpeed]]; st.speed = [...AIR_SPEED[t.trSpeed]]; }
      const sp = t.trBots && spawnerOf(doc, a);
      if (sp) for (let i = 1; i < Number(t.trBots); i++) { // more bots: copies of its spawner at spread-out spots, same bot
        const [x, z] = AIR_SPOTS[i - 1];
        doc.spawners.push({ ...JSON.parse(JSON.stringify(sp)), id: `${sp.id}-x${i}`, name: `${sp.name || "Bot"} ${i + 1}`, position: { ...sp.position, x, z } });
      }
      return { ...scene, doc: typeof scene.doc === "string" ? JSON.stringify(doc) : doc };
    }
    if (t.trSpeed) st.speed = [TRACK.speed[t.trSpeed], TRACK.speed[t.trSpeed]];
    const mv = t.trMove && TRACK.move[t.trMove];
    if (st.orbit) {
      if (t.trDist) { const r = TRACK.dist[t.trDist][1], c = st.orbit.center, sp = spawnerOf(doc, a); st.orbit.radius = r; if (sp) { sp.position.x = c.x; sp.position.z = c.z - r; } moveRing(doc, c, r); }
      if (mv) Object.assign(st.orbit, { move: mv.move, stop: mv.stop, flip: mv.flip });
    } else {
      if (t.trDist) { const sp = spawnerOf(doc, a); if (sp) sp.position.z = -TRACK.dist[t.trDist][0]; moveLane(doc, -TRACK.dist[t.trDist][0]); }
      if (mv) st.stopGo = { move: mv.move, stop: mv.stop };
    }
  }
  return { ...scene, doc: typeof scene.doc === "string" ? JSON.stringify(doc) : doc };
}

module.exports = { LENGTHS, okCode, clean, apply, isTracking, TRACK };

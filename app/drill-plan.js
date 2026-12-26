// What a drill looks like from above (drill-plan-v1, 29 Nov 2026), for the Match lobby's flat map (match-lobby.js):
// bot spots and their way, player starts, how many bots at once, round time, weapon. World metres (x, z).
"use strict";

const r2 = (n) => Math.round(n * 100) / 100;
const num = (n) => typeof n === "number" && Number.isFinite(n);

// Line simplification (Ramer-Douglas-Peucker): a recorded bot walks in hundreds of tiny steps.
function simplify(pts, tol) {
  if (pts.length < 3) return pts;
  const [a, b] = [pts[0], pts[pts.length - 1]], dx = b[0] - a[0], dz = b[1] - a[1], len = Math.hypot(dx, dz);
  let far = 0, at = 0;
  for (let i = 1; i < pts.length - 1; i++) {
    const p = pts[i], d = len > 1e-6 ? Math.abs(dz * (p[0] - a[0]) - dx * (p[1] - a[1])) / len : Math.hypot(p[0] - a[0], p[1] - a[1]);
    if (d > far) { far = d; at = i; }
  }
  if (far <= tol) return [a, b];
  return [...simplify(pts.slice(0, at + 1), tol).slice(0, -1), ...simplify(pts.slice(at), tol)];
}

// A peeker jiggles around its spot for a long time: its way out to the farthest point says it all.
function wayOut(pts) {
  let far = 0, at = 0;
  pts.forEach((p, i) => { const d = Math.hypot(p[0] - pts[0][0], p[1] - pts[0][1]); if (d > far) { far = d; at = i; } });
  return far < 0.8 ? [pts[0]] : simplify(pts.slice(0, at + 1), 0.5);
}

// arena-plan-v1: the arenas built here (Aim Rush, Fast Aim) have a shaded picture instead of a clean minimap, so they are
// drawn from the boxes the bots steer by (studio/map-solids.js, made by tools/aim-rush/solids.mjs) like a minimap.
const fs = require("node:fs"), path = require("node:path");
const holes = { fastreflex: [[-3.25, -3.25, 3.25, 3.25], [-1.63, -1.63, 1.63, 1.63]] }; // the pit, and the platform in it
let arenas = null;
function arenaOf(map) {
  if (!arenas) {
    arenas = {};
    try {
      const text = fs.readFileSync(path.join(__dirname, "studio", "map-solids.js"), "utf8");
      for (const id of ["aimrush1", "aimrush2", "fastreflex"]) {
        const m = new RegExp(`"?${id}"?\\s*:\\s*(\\{[^{}]*\\})`).exec(text);
        if (m) arenas[id] = JSON.parse(m[1].replace(/([{,]\s*)(solids|bounds)\s*:/g, '$1"$2":'));
      }
    } catch (err) { console.log("DRILL PLAN arenas:", err.message); }
  }
  const a = arenas[map];
  if (!a) return null;
  const [x0, x1, z0, z1] = a.bounds, boxes = [];
  for (let i = 0; i + 5 < a.solids.length; i += 6) { const [cx, cz, hx, hz, c, s] = a.solids.slice(i, i + 6); boxes.push([r2(cx), r2(cz), r2(hx * 2), r2(hz * 2), r2(-Math.atan2(s, c))]); }
  return { floor: [[x0, z0], [x1, z0], [x1, z1], [x0, z1]], boxes, holes: holes[map] || [] };
}
function hull(pts) {
  const p = pts.slice().sort((a, b) => a[0] - b[0] || a[1] - b[1]);
  const half = (list) => { const h = []; for (const q of list) { while (h.length > 1 && (h[h.length - 1][0] - h[h.length - 2][0]) * (q[1] - h[h.length - 2][1]) - (h[h.length - 1][1] - h[h.length - 2][1]) * (q[0] - h[h.length - 2][0]) <= 0) h.pop(); h.push(q); } h.pop(); return h; };
  return p.length < 3 ? p : [...half(p), ...half(p.reverse())];
}
const inside = (poly, q) => poly.every((a, i) => { const b = poly[(i + 1) % poly.length]; return (b[0] - a[0]) * (q[1] - a[1]) - (b[1] - a[1]) * (q[0] - a[0]) >= -0.3; });
// Floor of an arena made of blocks: what its walls enclose; if someone stands outside of that, a plain rectangle.
function floorOf(boxes, people) {
  if (!boxes.length && !people.length) return [];
  const pts = boxes.flatMap(([x, z, w, d, yaw]) => [[-1, -1], [1, -1], [1, 1], [-1, 1]].map(([i, k]) => { const lx = (i * w) / 2, lz = (k * d) / 2, c = Math.cos(yaw), s = Math.sin(yaw); return [x + lx * c + lz * s, z - lx * s + lz * c]; }));
  const h = hull(pts);
  if (h.length > 2 && people.every((q) => inside(h, q))) return h.map((q) => q.map(r2));
  const all = [...pts, ...people], xs = all.map((q) => q[0]), zs = all.map((q) => q[1]), pad = 4;
  const x0 = r2(Math.min(...xs) - pad), x1 = r2(Math.max(...xs) + pad), z0 = r2(Math.min(...zs) - pad), z1 = r2(Math.max(...zs) + pad);
  return [[x0, z0], [x1, z0], [x1, z1], [x0, z1]];
}

function plan(scene) {
  const d = typeof scene.doc === "string" ? JSON.parse(scene.doc) : scene.doc;
  if (!d) return null;
  const places = new Map(); // actor template -> [[x, z]]
  const put = (id, p) => { if (!id || !p || !num(p.x) || !num(p.z)) return; if (!places.has(id)) places.set(id, []); places.get(id).push([r2(p.x), r2(p.z)]); };
  for (const s of d.spawners || []) put(s.actorTemplateId, s.position);
  for (const q of d.dispatchers || []) for (const r of q.routes || []) if (r.at) put(r.templateId, r.at);

  const bots = [], used = new Set([...places.keys(), ...(d.dispatchers || []).flatMap((q) => (q.routes || []).map((r) => r.templateId))]);
  let people = false;
  for (const a of d.actors || []) {
    if (!a || !a.body) continue;
    if (a.body.shape === "humanoid") people = true;
    const acts = a.behaviors || [];
    const replay = acts.find((b) => b.kind === "replay" && Array.isArray(b.frames) && b.frames.length >= 6);
    const walk = acts.find((b) => Array.isArray(b.waypoints) && b.waypoints.length);
    let way = null;
    if (replay) {
      const pts = [];
      for (let i = 0; i + 5 < replay.frames.length; i += 6) if (num(replay.frames[i]) && num(replay.frames[i + 2])) pts.push([r2(replay.frames[i]), r2(replay.frames[i + 2])]);
      if (pts.length) way = simplify(pts, 0.9);
    } else if (walk) {
      const pts = walk.waypoints.filter((w) => num(w.x) && num(w.z)).map((w) => [r2(w.x), r2(w.z)]);
      if (pts.length) way = wayOut(pts);
    }
    if (way && way.length > 1) bots.push(way.slice(0, 200));
    else if (places.has(a.id)) for (const p of places.get(a.id)) bots.push([p]);
    else if (way) bots.push(way);
  }

  // How many are out there at once: fixed spawners (or the random pick of them) plus what the dispatchers keep alive.
  const pick = d.rules && d.rules.spawnerPick, pool = new Set((pick && pick.pool) || []);
  const fixed = (d.spawners || []).filter((s) => !pool.has(s.id)).reduce((n, s) => n + Math.max(1, s.maxAlive | 0), 0);
  const sent = (d.dispatchers || []).reduce((n, q) => n + Math.max(1, q.maxAlive | 0), 0);
  const atOnce = fixed + (pick && pick.count ? Math.min(pick.count, pool.size || pick.count) : 0) + sent;

  const seen = new Set(), starts = [];
  for (const s of [d.playerSpawn, ...(d.playerSpawns || [])]) {
    if (!s || !s.position || !num(s.position.x) || !num(s.position.z)) continue;
    const key = `${Math.round(s.position.x)},${Math.round(s.position.z)}`;
    if (seen.has(key)) continue;
    seen.add(key);
    starts.push([r2(s.position.x), r2(s.position.z), r2(s.yaw || 0)]);
  }

  const map = (d.environment && d.environment.map) || null;
  // Arenas built from blocks have no minimap: what stands at body height is drawn instead.
  const arena = map && arenaOf(map);
  const boxes = arena ? arena.boxes : map ? [] : (d.blocks || []).filter((b) => b && b.position && b.size && num(b.size.x) && num(b.size.z)
    && b.position.y + (b.size.y || 0) / 2 > 0.6 && b.position.y - (b.size.y || 0) / 2 < 1.9 && !(b.size.x > 30 && b.size.z > 30))
    .slice(0, 400).map((b) => [r2(b.position.x), r2(b.position.z), r2(b.size.x), r2(b.size.z), r2(b.rotationY || 0)]);

  // target-field-v1: target drills happen on a wall, not on a floor: where on it they appear, how many at once, how big.
  const wall = !people && (d.spawners || []).find((q) => q && q.position && q.size && num(q.position.y) && num(q.size.x) && num(q.size.y) && q.size.x > 0 && q.size.y > 0);
  const ball = wall && (d.actors || []).find((a) => a && a.id === wall.actorTemplateId), body = (ball && ball.body) || {};
  const field = wall ? {
    x: r2(wall.position.x), y: r2(wall.position.y), z: r2(wall.position.z), w: r2(wall.size.x), h: r2(wall.size.y),
    cols: wall.kind === "grid" ? wall.columns | 0 : 0, rows: wall.kind === "grid" ? wall.rows | 0 : 0, alive: Math.max(1, wall.maxAlive | 0),
    r: r2(num(body.radius) ? body.radius : num(body.headSize) ? body.headSize / 2 : 0.2), shrinks: !!(ball && (ball.behaviors || []).some((b) => b.kind === "decay")),
  } : null;

  const floor = arena ? arena.floor : map ? [] : floorOf(boxes, [...bots.flat(), ...starts]);
  return {
    map: arena ? null : map, bots, starts, boxes, floor, holes: arena ? arena.holes : [],
    people, field, count: field ? field.alive : Math.min(atOnce || bots.length, Math.max(bots.length, 1)), spots: bots.length,
    moving: bots.some((b) => b.length > 1),
    seconds: d.rules && num(d.rules.duration) ? d.rules.duration : null,
    weapon: (d.rules && d.rules.weapon) || null,
    buy: !!d.rules && d.rules.buyMenu !== false && d.rules.weapon !== "melee", // start-weapon-v1
  };
}

module.exports = { plan };

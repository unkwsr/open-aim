// Fixed / Random bot spots per pre-aim map drill (bot-spots-v1, GitHub issue #10).
// Fixed: bots use the drill's own spots, exactly as made.
// Random: the spawner pool combines the drill's own spots with nearby static bot spots
// from other drills on the same map, and each round draws the same number of bots the
// drill normally has via doc.rules.spawnerPick (supported natively by both Web and Native
// engines). sceneHash is kept unchanged so local records stay on the same drill.
"use strict";

const MODES = ["fixed", "random"];
const isMode = (value) => value === "fixed" || value === "random";
const ARENA_MAPS = new Set(["range", "aimrush1", "aimrush2", "fastreflex"]);
const EXCLUDED_TYPES = new Set(["hold", "flash", "moment"]);
const NEARBY_RADIUS_M = 16;
const MAX_VERTICAL_DIFF_M = 6;
const MIN_SEPARATION_M = 1.2;
const MIN_VERTICAL_SEP_M = 1.5;
const MIN_PLAYER_DIST_M = 4.5;
const MAX_EXTRAS = 24;

const num = (v) => typeof v === "number" && Number.isFinite(v);
const okCode = (code) => typeof code === "string" && /^[a-z0-9-]{1,64}$/i.test(code);

function parseDoc(scene) {
  if (!scene || !scene.doc) return null;
  try {
    return typeof scene.doc === "string" ? JSON.parse(scene.doc) : scene.doc;
  } catch {
    return null;
  }
}

function isStaticHumanoidActor(actor) {
  if (!actor || !actor.body || actor.body.shape !== "humanoid") return false;
  const behaviors = Array.isArray(actor.behaviors) ? actor.behaviors : [];
  for (const b of behaviors) {
    if (!b) continue;
    if (b.kind === "replay" || b.kind === "flash") return false;
    if (Array.isArray(b.waypoints) && b.waypoints.length > 1) return false;
  }
  return true;
}

function staticSpawnersOf(doc) {
  if (!doc || !Array.isArray(doc.spawners) || !Array.isArray(doc.actors)) return [];
  const byId = new Map(doc.actors.map((a) => [a && a.id, a]));
  const out = [];
  for (const sp of doc.spawners) {
    if (!sp || !sp.id || !sp.position || !num(sp.position.x) || !num(sp.position.y) || !num(sp.position.z)) continue;
    if (sp.trigger || sp.afterKill || sp.crosshairTrigger) continue;
    if (!isStaticHumanoidActor(byId.get(sp.actorTemplateId))) continue;
    out.push(sp);
  }
  return out;
}

function isPreAimMapDrill(scene, doc, itemType) {
  if (!scene || !doc) return false;
  const map = doc.environment && doc.environment.map;
  if (!map || ARENA_MAPS.has(map)) return false;
  if (itemType && EXCLUDED_TYPES.has(String(itemType).toLowerCase())) return false;
  if (/\b(hold|flash)\b/i.test(scene.name || "")) return false;
  const rules = doc.rules || {};
  if (rules.isoDuel || rules.razeIntercept || rules.trackNoFire) return false;
  if (Array.isArray(doc.dispatchers) && doc.dispatchers.length > 0) return false;
  return staticSpawnersOf(doc).length >= 2;
}

// Build per-map catalog of static humanoid bot spots from all known scenes.
// `entries` is an iterable of { code, scene }.
function buildCatalog(entries) {
  const byMap = new Map();
  for (const entry of entries || []) {
    if (!entry || !entry.scene) continue;
    const doc = parseDoc(entry.scene);
    const map = doc && doc.environment && doc.environment.map;
    if (!map || ARENA_MAPS.has(map)) continue;
    const code = String(entry.code || entry.scene.shareCode || "");
    const spawners = staticSpawnersOf(doc);
    if (!spawners.length) continue;
    let list = byMap.get(map);
    if (!list) { list = []; byMap.set(map, list); }
    for (const sp of spawners) {
      list.push({
        code,
        x: sp.position.x,
        y: sp.position.y,
        z: sp.position.z,
        faceTarget: sp.faceTarget !== false,
        ...(num(sp.yaw) ? { yaw: sp.yaw } : {}),
      });
    }
  }
  return byMap;
}

function sameSpot(a, b) {
  return Math.hypot(a.x - b.x, a.z - b.z) < MIN_SEPARATION_M && Math.abs(a.y - b.y) < MIN_VERTICAL_SEP_M;
}

function findExtraSpots(scene, doc, catalog, selfCode) {
  if (!catalog || typeof catalog.get !== "function") return [];
  const map = doc.environment && doc.environment.map;
  const pool = catalog.get(map);
  if (!pool || !pool.length) return [];

  const ownStatic = staticSpawnersOf(doc);
  if (!ownStatic.length) return [];

  const code = String(selfCode || scene.shareCode || "");
  const allOwnPositions = (doc.spawners || [])
    .filter((sp) => sp && sp.position && num(sp.position.x) && num(sp.position.y) && num(sp.position.z))
    .map((sp) => sp.position);

  const playerSpawns = [doc.playerSpawn, ...(Array.isArray(doc.playerSpawns) ? doc.playerSpawns : [])]
    .filter((s) => s && s.position && num(s.position.x) && num(s.position.y) && num(s.position.z))
    .map((s) => s.position);

  const candidates = [];
  for (const cand of pool) {
    if (code && cand.code === code) continue;
    // Never place a bot right on top of a player spawn.
    let tooCloseToPlayer = false;
    for (const ps of playerSpawns) {
      if (Math.hypot(cand.x - ps.x, cand.z - ps.z) < MIN_PLAYER_DIST_M && Math.abs(cand.y - ps.y) < 2.5) {
        tooCloseToPlayer = true;
        break;
      }
    }
    if (tooCloseToPlayer) continue;

    // Must be near at least one of this drill's own static spots on a compatible floor.
    let nearest = Infinity;
    for (const sp of ownStatic) {
      if (Math.abs(cand.y - sp.position.y) > MAX_VERTICAL_DIFF_M) continue;
      const d = Math.hypot(cand.x - sp.position.x, cand.z - sp.position.z);
      if (d < nearest) nearest = d;
    }
    if (nearest > NEARBY_RADIUS_M) continue;

    // Must not overlap any existing spawner in this drill.
    if (allOwnPositions.some((p) => sameSpot(cand, p))) continue;
    candidates.push({ spot: cand, dist: nearest });
  }

  // Prefer the closest, most relevant angles to this drill's area.
  candidates.sort((a, b) => a.dist - b.dist || a.spot.x - b.spot.x || a.spot.z - b.spot.z);

  const chosen = [];
  for (const { spot } of candidates) {
    if (chosen.some((prev) => sameSpot(spot, prev))) continue;
    chosen.push(spot);
    if (chosen.length >= MAX_EXTRAS) break;
  }
  return chosen;
}

function info(scene, picked, catalog, itemType, selfCode) {
  const doc = parseDoc(scene);
  if (!isPreAimMapDrill(scene, doc, itemType)) return { eligible: false, mode: "fixed" };
  const own = staticSpawnersOf(doc);
  const extras = findExtraSpots(scene, doc, catalog, selfCode);
  if (!extras.length) return { eligible: false, mode: "fixed" };
  return {
    eligible: true,
    mode: isMode(picked) ? picked : "fixed",
    ownSpots: own.length,
    extraSpots: extras.length,
    poolSpots: own.length + extras.length,
  };
}

function apply(scene, picked, catalog, itemType, selfCode) {
  if (!scene || picked !== "random") return scene;
  const doc = parseDoc(scene);
  if (!isPreAimMapDrill(scene, doc, itemType)) return scene;
  const extras = findExtraSpots(scene, doc, catalog, selfCode);
  if (!extras.length) return scene;

  const next = JSON.parse(JSON.stringify(doc));
  const ownStatic = staticSpawnersOf(next);
  if (!ownStatic.length) return scene;

  const usedIds = new Set((next.spawners || []).map((s) => s && s.id).filter(Boolean));
  const addedIds = [];
  let seq = 1;
  for (let i = 0; i < extras.length; i++) {
    const spot = extras[i];
    const tpl = ownStatic[i % ownStatic.length];
    while (usedIds.has(`botspot-extra-${seq}`)) seq++;
    const id = `botspot-extra-${seq++}`;
    usedIds.add(id);
    addedIds.push(id);
    const spawner = {
      id,
      kind: "fixed",
      actorTemplateId: tpl.actorTemplateId,
      position: { x: spot.x, y: spot.y, z: spot.z },
      size: { x: 0, y: 0, z: 0 },
      maxAlive: 1,
      spawnDelay: Array.isArray(tpl.spawnDelay) ? [...tpl.spawnDelay] : [0.2, 0.5],
      faceTarget: spot.faceTarget !== false,
      name: `Random spot ${i + 1}`,
    };
    if (num(spot.yaw)) spawner.yaw = spot.yaw;
    next.spawners.push(spawner);
  }

  const rules = next.rules || (next.rules = {});
  const existingPick = rules.spawnerPick;
  if (existingPick && Array.isArray(existingPick.pool) && num(existingPick.count) && existingPick.count > 0) {
    const pool = [...new Set([...existingPick.pool, ...addedIds])];
    rules.spawnerPick = { ...existingPick, pool, count: existingPick.count };
  } else {
    const ownIds = ownStatic.map((s) => s.id);
    const normalCount = ownStatic.reduce((sum, s) => sum + Math.max(1, s.maxAlive | 0), 0);
    rules.spawnerPick = { pool: [...ownIds, ...addedIds], count: Math.min(normalCount, ownIds.length) };
  }

  const text = JSON.stringify(next);
  return {
    ...scene,
    doc: typeof scene.doc === "string" ? text : next,
    docBytes: Buffer.byteLength(text),
  };
}

module.exports = {
  MODES,
  isMode,
  okCode,
  buildCatalog,
  info,
  apply,
  NEARBY_RADIUS_M,
  MIN_SEPARATION_M,
  MIN_PLAYER_DIST_M,
  MAX_EXTRAS,
};

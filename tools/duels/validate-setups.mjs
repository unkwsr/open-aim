#!/usr/bin/env node
// Re-checks saved duel setup drafts from scratch against upstream geometry. Every check
// below re-reads data/duels/<map>.draft.json and the collision sidecar; nothing is taken
// from the draft tool's internal state.
//
//   node tools/duels/validate-setups.mjs
//   node tools/duels/validate-setups.mjs ascent [--upstream <clone>]
//
// Exits nonzero when any setup, map count, spread rule or bot rank fails.
import { existsSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { WALK_COS, loadGeometry } from './lib/collision.mjs';
import { LIMITS, eyeLineOfSight, standAt } from './lib/checks.mjs';
import {
  MAP_IDS,
  MAP_NAMES,
  REPO_ROOT,
  loadCallouts,
  parseArgs,
  readJson,
  upstreamDir,
} from './lib/sources.mjs';

const DRAFT_DIR = join(REPO_ROOT, 'data', 'duels');
const BOT_RANKS = join(DRAFT_DIR, 'bot-ranks.json');
const failures = [];

function fail(mapId, setupId, message) {
  failures.push(`${mapId}${setupId ? `: ${setupId}` : ''}: ${message}`);
}

function finite(value) {
  return typeof value === 'number' && Number.isFinite(value);
}

function checkRange(value, lo, hi, mapId, id, label) {
  if (!finite(value) || value < lo || value > hi) {
    fail(mapId, id, `${label} must be a number in [${lo}, ${hi}], got ${value}`);
    return false;
  }
  return true;
}

function checkArea(area, mapId, id, label) {
  if (!Array.isArray(area) || area.length !== 2) {
    fail(mapId, id, `${label} must be two corner points`);
    return false;
  }
  for (const corner of area) {
    if (!Array.isArray(corner) || corner.length !== 3 || !corner.every(finite)) {
      fail(mapId, id, `${label} corners must be three finite numbers`);
      return false;
    }
  }
  const [a, b] = area;
  for (let axis = 0; axis < 3; axis++) {
    if (a[axis] > b[axis]) {
      fail(mapId, id, `${label} corners are not min/max on axis ${axis}`);
      return false;
    }
  }
  const sx = b[0] - a[0];
  const sz = b[2] - a[2];
  const sy = b[1] - a[1];
  if (sx < 0.15 || sx > 1.5 || sz < 0.15 || sz > 1.5) {
    fail(mapId, id, `${label} footprint ${sx.toFixed(2)}x${sz.toFixed(2)} m is outside 0.15 to 1.5 m`);
    return false;
  }
  if (sy > 0.5) {
    fail(mapId, id, `${label} height ${sy.toFixed(2)} m is taller than 0.5 m`);
    return false;
  }
  return true;
}

function samples(area, steps) {
  const out = [];
  for (let i = 0; i < steps; i++) {
    const tx = i / (steps - 1);
    for (let j = 0; j < steps; j++) {
      const tz = j / (steps - 1);
      out.push({
        x: area[0][0] + (area[1][0] - area[0][0]) * tx,
        z: area[0][2] + (area[1][2] - area[0][2]) * tz,
        y: (area[0][1] + area[1][1]) / 2,
      });
    }
  }
  return out;
}

function center(area) {
  return {
    x: (area[0][0] + area[1][0]) / 2,
    y: (area[0][1] + area[1][1]) / 2,
    z: (area[0][2] + area[1][2]) / 2,
  };
}

function distance2(a, b) {
  return Math.hypot(a.x - b.x, a.z - b.z);
}

// Independent peek scan: 0.6 m grid, walk line tested at waist height with three floor
// probes, line of sight to any sampled point of the enemy area.
function findPeek(geometry, from, targetSamples, radius = LIMITS.meetRadius) {
  const points = [];
  for (let dx = -radius; dx <= radius + 1e-9; dx += 0.5) {
    for (let dz = -radius; dz <= radius + 1e-9; dz += 0.5) {
      if (Math.hypot(dx, dz) > radius + 1e-9) continue;
      if (Math.hypot(dx, dz) < 0.3) continue;
      points.push({ x: from.x + dx, z: from.z + dz });
    }
  }
  points.sort((a, b) => distance2(b, from) - distance2(a, from));
  for (const p of points) {
    const s = standAt(geometry, p.x, p.z, from.y, { tolerance: 0.6, clearance: 0.08 });
    if (!s.ok) continue;
    const point = { x: p.x, y: s.floor, z: p.z };
    let sees = false;
    for (const q of targetSamples) {
      if (eyeLineOfSight(geometry, point, q)) {
        sees = true;
        break;
      }
    }
    if (!sees) continue;
    let walkable = true;
    for (let i = 1; i <= 3; i++) {
      const t = i / 4;
      const x = from.x + (point.x - from.x) * t;
      const z = from.z + (point.z - from.z) * t;
      const expect = from.y + (point.y - from.y) * t;
      const hit = geometry.floorAt(x, z, expect + 1, 2);
      if (!hit || Math.abs(hit.y - expect) > 0.45 || hit.ny < WALK_COS) {
        walkable = false;
        break;
      }
    }
    if (!walkable) continue;
    const start = { x: from.x, y: from.y + 0.9, z: from.z };
    const dx = point.x - from.x;
    const dy = point.y - from.y;
    const dz = point.z - from.z;
    const len = Math.hypot(dx, dy, dz);
    const inv = 1 / len;
    if (geometry.raycast(start, { x: dx * inv, y: dy * inv, z: dz * inv }, len - 0.05)) continue;
    return point;
  }
  return null;
}

function calloutNameSet(callouts) {
  const names = new Set();
  for (const c of callouts) {
    names.add(c.name.toLowerCase());
    names.add(c.baseName.toLowerCase());
  }
  return names;
}

function nameMentions(name, calloutNames) {
  const text = name.toLowerCase();
  for (const n of calloutNames) {
    if (n.length >= 3 && text.includes(n)) return true;
  }
  return false;
}

function validateMap(upstream, mapId) {
  const path = join(DRAFT_DIR, `${mapId}.draft.json`);
  if (!existsSync(path)) {
    fail(mapId, null, `missing ${path}`);
    return null;
  }
  let doc;
  try {
    doc = readJson(path);
  } catch (error) {
    fail(mapId, null, `invalid JSON: ${error.message}`);
    return null;
  }
  const geometry = loadGeometry(upstream, mapId);
  const callouts = loadCallouts(geometry);
  const calloutNames = calloutNameSet(callouts);
  const calloutIds = new Set(callouts.map((c) => c.id));

  if (doc.map !== mapId) fail(mapId, null, `map field is ${doc.map}`);
  if (!Array.isArray(doc.setups)) {
    fail(mapId, null, 'setups must be an array');
    return null;
  }
  const setups = doc.setups;
  if (setups.length < LIMITS.minSetups || setups.length > LIMITS.maxSetups) {
    fail(mapId, null, `${setups.length} setups, need ${LIMITS.minSetups} to ${LIMITS.maxSetups}`);
  }

  const ids = new Set();
  const pairs = new Set();
  const usedCallouts = new Set();
  const midpoints = [];
  const distances = [];
  let drillSourced = 0;
  let calloutOnly = 0;

  for (const setup of setups) {
    const id = setup.id;
    if (typeof id !== 'string' || !/^[a-z0-9]+(-[a-z0-9]+)*$/.test(id)) {
      fail(mapId, id, 'id must be lowercase dash-separated text');
      continue;
    }
    if (ids.has(id)) fail(mapId, id, 'duplicate id');
    ids.add(id);
    if (typeof setup.name !== 'string' || setup.name.length < 3) fail(mapId, id, 'missing name');
    if (!Array.isArray(setup.tags) || setup.tags.length < 2 || !setup.tags.every((t) => typeof t === 'string' && t)) {
      fail(mapId, id, 'tags must hold at least two strings');
    }
    if (typeof setup.reason !== 'string' || setup.reason.length < 60) fail(mapId, id, 'missing reason');
    checkRange(setup.freezeSeconds, 0.5, 5, mapId, id, 'freezeSeconds');
    checkRange(setup.timeLimit, 5, 60, mapId, id, 'timeLimit');
    checkRange(setup.weight, 0.1, 100, mapId, id, 'weight');

    const sides = setup.sides;
    if (!sides || !sides.attacker || !sides.defender) {
      fail(mapId, id, 'sides must hold attacker and defender');
      continue;
    }
    const areas = {};
    for (const role of ['attacker', 'defender']) {
      const side = sides[role];
      if (typeof side.loadout !== 'string' || !side.loadout) fail(mapId, id, `${role} loadout missing`);
      const spawn = side.spawn;
      if (!spawn) {
        fail(mapId, id, `${role} spawn missing`);
        continue;
      }
      if (!checkArea(spawn.area, mapId, id, `${role} area`)) continue;
      const yaw = spawn.yaw;
      if (!Array.isArray(yaw) || yaw.length !== 2 || !yaw.every(finite)) {
        fail(mapId, id, `${role} yaw must be two finite numbers`);
      } else if (!(yaw[0] < yaw[1])) {
        fail(mapId, id, `${role} yaw range is empty`);
      } else if (yaw[0] < -Math.PI - 0.01 || yaw[1] > Math.PI + 0.01) {
        fail(mapId, id, `${role} yaw range leaves [-pi, pi]`);
      } else if (yaw[1] - yaw[0] > Math.PI / 2) {
        fail(mapId, id, `${role} yaw range is wider than 90 degrees`);
      }
      areas[role] = spawn.area;
    }
    if (!areas.attacker || !areas.defender) continue;

    const aCenter = center(areas.attacker);
    const bCenter = center(areas.defender);
    const separation = distance2(aCenter, bCenter);
    distances.push(separation);
    if (separation < LIMITS.minDistance || separation > LIMITS.maxDistance) {
      fail(mapId, id, `areas are ${separation.toFixed(1)} m apart`);
    }
    midpoints.push({
      x: (aCenter.x + bCenter.x) / 2,
      z: (aCenter.z + bCenter.z) / 2,
    });

    // Independent 5x5 stand check on both areas.
    for (const role of ['attacker', 'defender']) {
      const area = areas[role];
      for (const p of samples(area, 5)) {
        const stand = standAt(geometry, p.x, p.z, p.y, { tolerance: 0.16 });
        if (!stand.ok) {
          fail(mapId, id, `${role} spawn point ${p.x.toFixed(2)},${p.z.toFixed(2)} fails: ${stand.reason}`);
          break;
        }
      }
    }

    // Every spawn sample pair must be hidden from the other area.
    const aSamples = samples(areas.attacker, 5);
    const bSamples = samples(areas.defender, 5);
    let visible = false;
    for (const p of aSamples) {
      for (const q of bSamples) {
        if (eyeLineOfSight(geometry, p, q)) visible = true;
      }
    }
    if (visible) fail(mapId, id, 'spawn areas can see each other at the start');

    // A walkable peek within about 5 m on each side must see the other area.
    const peekA = findPeek(geometry, aCenter, bSamples);
    if (!peekA) fail(mapId, id, 'attacker has no peek spot within 5 m');
    const peekB = findPeek(geometry, bCenter, aSamples);
    if (!peekB) fail(mapId, id, 'defender has no peek spot within 5 m');

    // Names come from callouts, and reasons name callouts plus their drill sources.
    if (!nameMentions(setup.name, calloutNames)) {
      fail(mapId, id, 'name does not use a minimap callout');
    }
    const mentioned = new Set();
    const reason = setup.reason || '';
    for (const calloutId of calloutIds) {
      if (reason.includes(calloutId)) {
        mentioned.add(calloutId);
        usedCallouts.add(calloutId);
      }
    }
    if (mentioned.size < 2) fail(mapId, id, 'reason names fewer than two callouts');
    if (reason.includes('scenarios/')) drillSourced++;
    if (reason.includes('callout only')) calloutOnly++;
    if (!reason.includes('scenarios/') && !reason.includes('callout only')) {
      fail(mapId, id, 'reason names neither a drill source nor callout only');
    }

    const parts = setup.name.split(' vs ');
    if (parts.length === 2) {
      for (const part of parts) {
        if (!nameMentions(part, calloutNames)) {
          fail(mapId, id, `"${part.trim()}" is not a minimap callout`);
        }
      }
      const key = [parts[0].trim().toLowerCase(), parts[1].trim().toLowerCase()].sort().join(' | ');
      if (pairs.has(key)) fail(mapId, id, 'duplicate callout pair');
      pairs.add(key);
    } else {
      fail(mapId, id, 'name must be "<callout> vs <callout>"');
    }
  }

  let minSpread = Infinity;
  for (let i = 0; i < midpoints.length; i++) {
    for (let j = i + 1; j < midpoints.length; j++) {
      minSpread = Math.min(minSpread, distance2(midpoints[i], midpoints[j]));
    }
  }
  const spreadFloor = 5;
  if (midpoints.length > 1 && minSpread < spreadFloor) {
    fail(mapId, null, `setup midpoints are only ${minSpread.toFixed(1)} m apart`);
  }
  if (usedCallouts.size < Math.min(6, setups.length)) {
    fail(mapId, null, `only ${usedCallouts.size} distinct callouts across ${setups.length} setups`);
  }

  const mean = distances.length ? distances.reduce((s, d) => s + d, 0) / distances.length : 0;
  return {
    map: mapId,
    setups: setups.length,
    distanceMin: distances.length ? Math.min(...distances) : 0,
    distanceMax: distances.length ? Math.max(...distances) : 0,
    distanceMean: mean,
    minSpread,
    callouts: usedCallouts.size,
    drillSourced,
    calloutOnly,
  };
}

function validateBotRanks() {
  if (!existsSync(BOT_RANKS)) {
    fail('bot-ranks', null, `missing ${BOT_RANKS}`);
    return null;
  }
  let doc;
  try {
    doc = readJson(BOT_RANKS);
  } catch (error) {
    fail('bot-ranks', null, `invalid JSON: ${error.message}`);
    return null;
  }
  if (typeof doc.note !== 'string' || !/starting values/i.test(doc.note) || !/tune/i.test(doc.note)) {
    fail('bot-ranks', null, 'note must label these as starting values to tune');
  }
  const order = ['iron', 'bronze', 'silver', 'gold', 'platinum', 'diamond', 'ascendant', 'immortal', 'radiant'];
  const keys = Object.keys(doc.ranks || {});
  if (keys.length !== order.length || !order.every((k) => keys.includes(k))) {
    fail('bot-ranks', null, `ranks must be exactly ${order.join(', ')}`);
    return null;
  }
  const paths = {
    'reactionSeconds.mean': -1,
    'reactionSeconds.spread': -1,
    'flick.baseSeconds': -1,
    'flick.secondsPerRadian': -1,
    'flick.overshootChance': -1,
    'flick.overshootDegrees.mean': -1,
    'flick.overshootDegrees.spread': -1,
    trackingErrorDegrees: -1,
    firstShotAccuracy: 1,
    'counterStrafeSeconds.mean': -1,
    'counterStrafeSeconds.spread': -1,
    sprayControlShots: 1,
    crouchChance: -1,
    jigglePeekChance: 1,
    preAimErrorDegrees: -1,
  };
  const values = (rank, path) => {
    let v = rank;
    for (const part of path.split('.')) v = v?.[part];
    return v;
  };
  const rows = [];
  for (const name of order) {
    const rank = doc.ranks[name];
    for (const path of Object.keys(paths)) {
      const v = values(rank, path);
      if (!finite(v)) {
        fail('bot-ranks', name, `${path} must be a finite number`);
        continue;
      }
    }
    for (const path of ['flick.overshootChance', 'firstShotAccuracy', 'crouchChance', 'jigglePeekChance']) {
      checkRange(values(rank, path), 0, 1, 'bot-ranks', name, path);
    }
    rows.push({ name, rank });
  }
  for (const path of Object.keys(paths)) {
    const dir = paths[path];
    for (let i = 1; i < rows.length; i++) {
      const prev = values(rows[i - 1].rank, path);
      const cur = values(rows[i].rank, path);
      if (dir > 0 && !(cur >= prev)) {
        fail('bot-ranks', rows[i].name, `${path} must not decrease from ${rows[i - 1].name}`);
      }
      if (dir < 0 && !(cur <= prev)) {
        fail('bot-ranks', rows[i].name, `${path} must not increase from ${rows[i - 1].name}`);
      }
    }
  }
  return { ranks: rows.length };
}

function main() {
  const args = parseArgs(process.argv.slice(2));
  const upstream = upstreamDir(args);
  const requested = args._.length ? args._ : MAP_IDS;
  for (const mapId of requested) {
    if (!MAP_NAMES[mapId]) {
      console.error(`unknown map id: ${mapId}`);
      process.exit(2);
    }
  }
  const summaries = [];
  for (const mapId of requested) {
    const before = failures.length;
    const summary = validateMap(upstream, mapId);
    if (summary) summaries.push({ ...summary, errors: failures.length - before });
  }
  const ranks = validateBotRanks();

  for (const s of summaries) {
    console.log(
      `${s.map.padEnd(10)} ${String(s.setups).padStart(2)} setups, ${s.errors === 0 ? 'ok' : `${s.errors} errors`}, ` +
        `distance ${s.distanceMin.toFixed(1)}-${s.distanceMax.toFixed(1)} m (mean ${s.distanceMean.toFixed(1)}), ` +
        `min midpoint spread ${s.minSpread.toFixed(1)} m, ${s.callouts} callouts, ` +
        `${s.drillSourced} drill-sourced, ${s.calloutOnly} callout-only`,
    );
  }
  if (ranks) console.log(`bot-ranks  ${ranks.ranks} ranks Iron to Radiant, monotonic from loose to tight`);
  const total = summaries.reduce((n, s) => n + s.setups, 0);
  if (failures.length) {
    console.error(`\n${failures.length} failure(s):`);
    for (const f of failures) console.error(`  FAIL ${f}`);
    console.error(`\n${summaries.length} maps, ${total} setups checked, ${failures.length} failures`);
    process.exit(1);
  }
  console.log(`${summaries.length} maps, ${total} setups checked, 0 failures`);
}

main();

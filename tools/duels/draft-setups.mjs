#!/usr/bin/env node
// Drafts 1v1 duel setups for AimVal maps from upstream drills, minimap callouts and
// collision line-of-sight checks.
//
//   node tools/duels/draft-setups.mjs ascent
//   node tools/duels/draft-setups.mjs --all
//
// Writes data/duels/<map>.draft.json. Ryan reviews and approves drafts in the Creator.
// Drafts are deterministic: no RNG, candidates are ranked and greedily spread.
import { join } from 'node:path';
import { loadGeometry } from './lib/collision.mjs';
import {
  LIMITS,
  MEET_STATS,
  distance,
  eyeLineOfSight,
  fitArea,
  fullyHidden,
  meetSpot,
  normalizeYaw,
  round,
  slug,
  standAt,
  yawTo,
} from './lib/checks.mjs';
import {
  MAP_IDS,
  MAP_NAMES,
  REPO_ROOT,
  loadCallouts,
  loadDrills,
  parseArgs,
  readJson,
  upstreamDir,
  writeJson,
} from './lib/sources.mjs';

const DRAFT_DIR = join(REPO_ROOT, 'data', 'duels');
const YAW_HALF_WIDTH = 0.10; // about 6 degrees either side of the facing direction
const CALLOUT_ANCHORS = 10;
const DRILL_ANCHORS_PER_CALLOUT = 3;

function median(values) {
  if (!values.length) return null;
  const sorted = [...values].sort((a, b) => a - b);
  return sorted[Math.floor(sorted.length / 2)];
}

function nearestCallout(callouts, x, z, maxDistance) {
  let best = null;
  let bestD = maxDistance;
  for (const c of callouts) {
    const d = distance(c, { x, z });
    if (d < bestD) {
      bestD = d;
      best = c;
    }
  }
  return best;
}

const DRILL_CALLOUT_RADIUS = 30;

function findRoleCallout(callouts, role) {
  const hit = callouts.find((c) => c.id.toLowerCase().includes(`${role}-spawn`));
  if (hit) return hit;
  return callouts.find((c) => c.baseName.toLowerCase().includes(role)) || null;
}

function standAtDrill(geometry, position, tolerance, clearance = 0.45) {
  const s = standAt(geometry, position.x, position.z, position.y, { tolerance, clearance });
  return s.ok ? { x: position.x, y: s.floor, z: position.z } : null;
}

function pickSpread(list, limit, start) {
  const picked = [];
  if (!list.length) return picked;
  picked.push(start || list[0]);
  while (picked.length < limit) {
    let best = null;
    let bestScore = 1.2;
    for (const p of list) {
      if (picked.includes(p)) continue;
      let nearest = Infinity;
      for (const q of picked) nearest = Math.min(nearest, distance(p, q));
      if (nearest > bestScore) {
        bestScore = nearest;
        best = p;
      }
    }
    if (!best) break;
    picked.push(best);
  }
  return picked;
}

function nearestTo(list, point) {
  let best = list[0];
  let bestD = Infinity;
  for (const p of list) {
    const d = distance(p, point);
    if (d < bestD) {
      bestD = d;
      best = p;
    }
  }
  return best;
}

// Walkable points every 2.5 m, each named by its nearest callout and kept on a floor level
// near that callout's drilled play level. This gives every callout a spread set of real
// stand spots instead of only its nominal dot.
function buildGrid(geometry, callouts, refYByCallout, step = 2.5) {
  const out = [];
  const b = geometry.bounds;
  for (let x = b.minX + 2; x <= b.maxX - 2; x += step) {
    for (let z = b.minZ + 2; z <= b.maxZ - 2; z += step) {
      if (!geometry.insideBounds(x, z)) continue;
      const callout = nearestCallout(callouts, x, z, Infinity);
      const refY = refYByCallout.get(callout.id);
      const hits = geometry.floorCandidates(x, z, b.maxY + 1, b.maxY - b.minY + 2);
      const ranked = hits
        .filter((h) => Math.abs(h.y - refY) <= 10)
        .sort((a, c) => Math.abs(a.y - refY) - Math.abs(c.y - refY));
      for (const hit of ranked) {
        const s = standAt(geometry, x, z, hit.y, { tolerance: 0.1, clearance: 0.6 });
        if (!s.ok) continue;
        out.push({
          x: round(x),
          y: round(s.floor),
          z: round(z),
          kind: 'callout',
          callout,
          source: null,
          offset: round(distance(callout, { x, z }), 1),
        });
        break;
      }
    }
  }
  return out;
}

// Anchors are candidate spawn spots plus the callout that names them.
function buildAnchors(geometry, callouts, drills, limits) {
  const validPlayerFloors = [];
  const drillAnchors = [];
  for (const drill of drills) {
    if (drill.playerSpawn?.position) {
      const p = standAtDrill(geometry, drill.playerSpawn.position, 0.35);
      if (p) {
        validPlayerFloors.push(p.y);
        const callout = nearestCallout(callouts, p.x, p.z, DRILL_CALLOUT_RADIUS);
        if (callout) {
          drillAnchors.push({
            ...p,
            kind: 'drill-player',
            callout,
            source: { file: drill.file, name: 'player spawn', yaw: drill.playerSpawn.yaw },
          });
        }
      }
    }
    for (const spawner of drill.spawners) {
      const p = standAtDrill(geometry, spawner.position, 1.8);
      if (!p) continue;
      const callout = nearestCallout(callouts, p.x, p.z, DRILL_CALLOUT_RADIUS);
      if (!callout) continue;
      const authoredYaw = drill.playerSpawn?.position && spawner.faceTarget
        ? yawTo(p, {
            x: drill.playerSpawn.position.x,
            z: drill.playerSpawn.position.z,
          })
        : null;
      drillAnchors.push({
        ...p,
        kind: 'drill-spawner',
        callout,
        source: { file: drill.file, name: spawner.name, yaw: authoredYaw },
      });
    }
  }

  const globalRef = median(validPlayerFloors) ?? geometry.bounds.minY + 1.75;
  const refYByCallout = new Map();
  for (const callout of callouts) {
    let refY = globalRef;
    let refD = 80;
    for (const p of drillAnchors) {
      if (p.kind !== 'drill-player') continue;
      const d = distance(callout, p);
      if (d < refD) {
        refD = d;
        refY = p.y;
      }
    }
    refYByCallout.set(callout.id, refY);
  }

  const grid = buildGrid(geometry, callouts, refYByCallout);
  const gridByCallout = new Map();
  for (const callout of callouts) gridByCallout.set(callout.id, []);
  for (const p of grid) gridByCallout.get(p.callout.id).push(p);

  // Deduplicate drill points (wave spawners repeat across difficulty variants).
  const seen = new Set();
  const uniqueDrills = [];
  for (const a of drillAnchors) {
    const key = `${a.callout.id}|${round(a.x, 1)}|${round(a.z, 1)}|${round(a.y, 1)}`;
    if (seen.has(key)) continue;
    seen.add(key);
    uniqueDrills.push(a);
  }

  const byCallout = new Map();
  for (const callout of callouts) {
    const list = gridByCallout.get(callout.id);
    const picked = list.length ? pickSpread(list, limits.callout, nearestTo(list, callout)) : [];
    const nearDrills = (uniqueDrills.filter((p) => p.callout.id === callout.id) || [])
      .sort((a, b) => distance(a, callout) - distance(b, callout))
      .slice(0, limits.drill)
      .filter((p) => !picked.some((q) => distance(p, q) < 1));
    byCallout.set(callout.id, [...nearDrills, ...picked]);
  }
  return { byCallout, playerCount: validPlayerFloors.length, drillCount: uniqueDrills.length };
}

function siteTag(callout) {
  const text = callout.baseName.toLowerCase();
  if (text.includes('site')) return `${text[0]}-site`;
  if (text.startsWith('mid')) return 'mid';
  return slug(callout.baseName);
}

function yawRange(from, to, half = YAW_HALF_WIDTH) {
  const center = normalizeYaw(yawTo(from, to));
  const lo = Math.max(-Math.PI + 0.001, center - half);
  const hi = Math.min(Math.PI - 0.001, center + half);
  return [round(lo), round(hi)];
}

function sourceDescription(side, callout) {
  if (!side.source) {
    const offset = side.offset ? `, ${side.offset} m from the dot` : '';
    return `${callout.name} callout (${callout.id})${offset}`;
  }
  if (side.kind === 'drill-player') {
    return `${callout.name} callout (${callout.id}), player spawn in ${side.source.file}`;
  }
  const yaw = side.source.yaw === null ? '' : `, authored pre-aim ${round(side.source.yaw, 2)} rad`;
  return `${callout.name} callout (${callout.id}), spawner '${side.source.name}' in ${side.source.file}${yaw}`;
}

function scoreCandidate(c) {
  const d = c.distance;
  let score = 100 - Math.abs(d - 22) * 0.9;
  if (c.a.kind !== 'callout') score += 18;
  if (c.b.kind !== 'callout') score += 18;
  if (c.a.source && c.b.source) score += 10;
  score += Math.min(c.meetA.distance, 5) * 2 + Math.min(c.meetB.distance, 5) * 2;
  if (c.orientationOk) score += 22;
  if (c.defenderOk) score += 14;
  // Spawn-to-spawn duels are legal but rarely the fight Ryan wants, so they rank last.
  if (isSpawnCallout(c.calloutA)) score -= 35;
  if (isSpawnCallout(c.calloutB)) score -= 35;
  return score;
}

function isSpawnCallout(callout) {
  const text = `${callout.id} ${callout.baseName}`.toLowerCase();
  return text.includes('spawn') || text.includes('teamstart');
}

function draftMap(upstream, mapId, mapDefaults, verbose) {
  const started = Date.now();
  const stats = { pairs: 0, anchorDistance: 0, startVisible: 0, areaA: 0, areaB: 0, spawnVisible: 0, centerDistance: 0, meetA: 0, meetB: 0 };
  const geometry = loadGeometry(upstream, mapId);
  const callouts = loadCallouts(geometry);
  const drills = loadDrills(upstream).filter((d) => d.mapId === mapId);
  const limits = {
    callout: Math.min(14, Math.max(10, Math.round(240 / callouts.length))),
    drill: Math.min(8, Math.max(3, Math.round(70 / callouts.length))),
  };
  const { byCallout, playerCount, drillCount } = buildAnchors(geometry, callouts, drills, limits);

  const defaultSpawn = mapDefaults?.[mapId]?.defaultSpawn?.position;
  const attackerCallout = findRoleCallout(callouts, 'attacker');
  const defenderCallout = findRoleCallout(callouts, 'defender');
  const attackOrigin = attackerCallout
    ? { x: attackerCallout.x, z: attackerCallout.z }
    : defaultSpawn
      ? { x: defaultSpawn.x, z: defaultSpawn.z }
      : null;
  const defendOrigin = defenderCallout
    ? { x: defenderCallout.x, z: defenderCallout.z }
    : null;

  const named = callouts.filter((c) => (byCallout.get(c.id) || []).length > 0);
  const keepPerPair = named.length <= 10 ? 3 : 1;
  const fitCache = new Map();
  const areaFor = (anchor) => {
    if (!fitCache.has(anchor)) fitCache.set(anchor, fitArea(geometry, anchor));
    return fitCache.get(anchor);
  };
  const candidates = [];
  const usedPairs = new Set();
  for (let i = 0; i < named.length; i++) {
    for (let j = i + 1; j < named.length; j++) {
      const ca = named[i];
      const cb = named[j];
      const pairKey = `${ca.id}|${cb.id}`;
      if (usedPairs.has(pairKey)) continue;
      usedPairs.add(pairKey);
      if (distance(ca, cb) > 60) continue;
      const anchorsA = byCallout.get(ca.id);
      const anchorsB = byCallout.get(cb.id);
      const pairCandidates = [];
      stats.pairs++;
      for (const a of anchorsA) {
        for (const b of anchorsB) {
          const separation = distance(a, b);
          if (separation < LIMITS.minDistance || separation > LIMITS.maxDistance) {
            stats.anchorDistance++;
            continue;
          }
          if (eyeLineOfSight(geometry, a, b)) {
            stats.startVisible++;
            continue;
          }
          const baseA = areaFor(a);
          if (!baseA.ok) {
            stats.areaA++;
            continue;
          }
          const baseB = areaFor(b);
          if (!baseB.ok) {
            stats.areaB++;
            continue;
          }
          let areaA = baseA;
          let areaB = baseB;
          let hidden = fullyHidden(geometry, areaA.area, areaB.area);
          if (!hidden) {
            for (const half of [0.3, 0.18]) {
              const smallA = fitArea(geometry, a, half);
              const smallB = fitArea(geometry, b, half);
              if (smallA.ok && smallB.ok && fullyHidden(geometry, smallA.area, smallB.area)) {
                areaA = smallA;
                areaB = smallB;
                hidden = true;
                break;
              }
            }
          }
          if (!hidden) {
            stats.spawnVisible++;
            continue;
          }
          const cA = areaA.center;
          const cB = areaB.center;
          const d = distance(cA, cB);
          if (d < LIMITS.minDistance || d > LIMITS.maxDistance) {
            stats.centerDistance++;
            continue;
          }
          const meetA = meetSpot(geometry, cA, cB);
          if (!meetA) {
            stats.meetA++;
            continue;
          }
          const meetB = meetSpot(geometry, cB, cA);
          if (!meetB) {
            stats.meetB++;
            continue;
          }
          const attackerIsA = !attackOrigin || distance(cA, attackOrigin) <= distance(cB, attackOrigin);
          const attacker = attackerIsA ? a : b;
          const defender = attackerIsA ? b : a;
          const orientationOk = !attackOrigin ||
            distance(attacker, attackOrigin) <= distance(defender, attackOrigin);
          let defenderOk = false;
          if (defendOrigin) {
            defenderOk = distance(defender, defendOrigin) <= distance(attacker, defendOrigin);
          }
          const candidate = {
            a,
            b,
            areaA,
            areaB,
            distance: d,
            meetA,
            meetB,
            attacker,
            defender,
            orientationOk,
            defenderOk,
            calloutA: ca,
            calloutB: cb,
            pairKey,
            attackerCallout: attackerIsA ? ca : cb,
            defenderCallout: attackerIsA ? cb : ca,
          };
          candidate.score = scoreCandidate(candidate);
          pairCandidates.push(candidate);
        }
      }
      pairCandidates.sort((a, b) => b.score - a.score);
      for (const c of pairCandidates.slice(0, keepPerPair)) candidates.push(c);
    }
  }

  candidates.sort((a, b) => b.score - a.score);
  const target = Math.max(8, Math.min(16, Math.round(named.length * 0.6)));
  const usageCap = named.length <= 10 ? 4 : 2;
  let accepted = [];
  for (const minSep of [14, 11, 8, 6, 4, 2]) {
    accepted = [];
    const usage = new Map();
    const chosenPairs = new Set();
    for (const c of candidates) {
      if (accepted.length >= target) break;
      if (chosenPairs.has(c.pairKey)) continue;
      if ((usage.get(c.calloutA.id) || 0) >= usageCap || (usage.get(c.calloutB.id) || 0) >= usageCap) continue;
      const mid = { x: (c.areaA.center.x + c.areaB.center.x) / 2, z: (c.areaA.center.z + c.areaB.center.z) / 2 };
      const crowded = accepted.some((other) => {
        const om = {
          x: (other.areaA.center.x + other.areaB.center.x) / 2,
          z: (other.areaA.center.z + other.areaB.center.z) / 2,
        };
        return distance(mid, om) < minSep;
      });
      if (crowded) continue;
      accepted.push(c);
      chosenPairs.add(c.pairKey);
      usage.set(c.calloutA.id, (usage.get(c.calloutA.id) || 0) + 1);
      usage.set(c.calloutB.id, (usage.get(c.calloutB.id) || 0) + 1);
    }
    if (accepted.length >= LIMITS.minSetups) break;
  }
  if (accepted.length < LIMITS.minSetups) {
    // Last resort: keep distinct callout pairs without the spread rule.
    const fallbackPairs = new Set(accepted.map((c) => c.pairKey));
    for (const c of candidates) {
      if (accepted.length >= LIMITS.minSetups) break;
      if (fallbackPairs.has(c.pairKey)) continue;
      fallbackPairs.add(c.pairKey);
      accepted.push(c);
    }
  }

  const usedIds = new Set();
  const setups = accepted.map((c) => {
    const attackerArea = c.attacker === c.a ? c.areaA.area : c.areaB.area;
    const defenderArea = c.attacker === c.a ? c.areaB.area : c.areaA.area;
    const attackerCenter = c.attacker === c.a ? c.areaA.center : c.areaB.center;
    const defenderCenter = c.attacker === c.a ? c.areaB.center : c.areaA.center;
    const meetAttacker = c.attacker === c.a ? c.meetA : c.meetB;
    const meetDefender = c.attacker === c.a ? c.meetB : c.meetA;
    const name = `${c.attackerCallout.name} vs ${c.defenderCallout.name}`;
    let id = `${slug(c.attackerCallout.id.split(':').pop())}-vs-${slug(c.defenderCallout.id.split(':').pop())}`;
    let n = 2;
    while (usedIds.has(id)) id = `${id}-${n++}`;
    usedIds.add(id);
    const calloutOnlyA = !c.attacker.source;
    const calloutOnlyB = !c.defender.source;
    const reasonParts = [
      `attacker area at ${sourceDescription(c.attacker, c.attackerCallout)}`,
      `defender area at ${sourceDescription(c.defender, c.defenderCallout)}`,
      `areas are ${round(c.distance, 1)} m apart`,
      'spawn points have no line of sight',
      `walkable peek spots within ${LIMITS.meetRadius} m see the enemy area ` +
        `(attacker ${round(meetAttacker.distance, 1)} m, defender ${round(meetDefender.distance, 1)} m)`,
    ];
    if (calloutOnlyA && calloutOnlyB) {
      reasonParts.push('callout only: no drill position within 30 m of these areas');
    } else if (calloutOnlyA) {
      reasonParts.push('attacker side has no drill source');
    } else if (calloutOnlyB) {
      reasonParts.push('defender side has no drill source');
    }
    const tags = [...new Set(['duel', siteTag(c.attackerCallout), siteTag(c.defenderCallout)])];
    return {
      id,
      name,
      sides: {
        attacker: { spawn: { area: attackerArea, yaw: yawRange(attackerCenter, defenderCenter) }, loadout: 'rifle-heavy' },
        defender: { spawn: { area: defenderArea, yaw: yawRange(defenderCenter, attackerCenter) }, loadout: 'rifle-heavy' },
      },
      freezeSeconds: 1.5,
      timeLimit: 15,
      weight: 1,
      tags,
      reason: `${reasonParts.join('; ')}.`,
    };
  });

  const elapsed = ((Date.now() - started) / 1000).toFixed(1);
  console.log(
    `${mapId}: ${setups.length} setups from ${candidates.length} candidates ` +
      `(${named.length} callouts, ${playerCount} drill spawns, ${drillCount} drill points, ${elapsed} s)`,
  );
  if (verbose) {
    console.log(`  rejected: ${JSON.stringify(stats)}`);
    console.log(`  meet checks: ${JSON.stringify(MEET_STATS)}`);
  }
  if (setups.length < LIMITS.minSetups) {
    console.warn(`${mapId}: only ${setups.length} setup(s) passed the checks, need ${LIMITS.minSetups}`);
  }
  return { map: mapId, setups };
}

function main() {
  const args = parseArgs(process.argv.slice(2));
  const upstream = upstreamDir(args);
  const mapDefaults = readJson(join(REPO_ROOT, 'data', 'maps.json')).maps;
  const requested = args.all ? MAP_IDS : args._;
  if (!requested.length) {
    console.error('usage: node tools/duels/draft-setups.mjs <map|--all> [--upstream <clone>]');
    process.exit(2);
  }
  for (const mapId of requested) {
    if (!MAP_NAMES[mapId]) {
      console.error(`unknown map id: ${mapId} (known: ${MAP_IDS.join(', ')})`);
      process.exit(2);
    }
  }
  let short = false;
  for (const mapId of requested) {
    const doc = draftMap(upstream, mapId, mapDefaults, args.verbose);
    writeJson(join(DRAFT_DIR, `${mapId}.draft.json`), doc);
    if (doc.setups.length < LIMITS.minSetups) short = true;
  }
  if (short) process.exitCode = 1;
}

main();

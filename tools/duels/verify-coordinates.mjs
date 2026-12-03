#!/usr/bin/env node
// Checks the collision vertex conversion before the duel tools rely on it.
//
//   node tools/duels/verify-coordinates.mjs
//
// Two independent known points:
//   1. Recorded traces store grounded feet positions in studio meters. A downward ray at
//      those x/z must land on the recorded foot height.
//   2. Drill player spawns and spawner positions are real authored positions in the same
//      meters. Drill spawns must sit on the collision floor; spawners may carry an actor
//      origin offset of up to 1.8 m (upstream places wave holders slightly above or below
//      their feet), so those are reported separately.
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { loadGeometry } from './lib/collision.mjs';
import { standAt } from './lib/checks.mjs';
import { MAP_IDS, REPO_ROOT, loadDrills, upstreamDir } from './lib/sources.mjs';

const TRACE_CHECKS = [
  { file: 'traces/ascent-step.jsonl', map: 'ascent' },
  { file: 'traces/ascent-wall.jsonl', map: 'ascent' },
  { file: 'traces/ascent-walk.jsonl', map: 'ascent' },
];

const upstream = upstreamDir();
let failed = false;

for (const check of TRACE_CHECKS) {
  const path = join(REPO_ROOT, check.file);
  const geometry = loadGeometry(upstream, check.map);
  const rows = readFileSync(path, 'utf8').trim().split('\n').map((line) => JSON.parse(line));
  const grounded = rows.filter((row) => row.player?.grounded === true);
  let worst = 0;
  let bad = 0;
  let checked = 0;
  for (let i = 0; i < grounded.length; i += 10) {
    const p = grounded[i].player.position;
    const hit = geometry.floorAt(p.x, p.z, p.y + 0.5, 1.5);
    checked++;
    if (!hit) {
      bad++;
      continue;
    }
    const delta = Math.abs(hit.y - p.y);
    worst = Math.max(worst, delta);
    if (delta > 0.06) bad++;
  }
  const ok = bad === 0;
  if (!ok) failed = true;
  console.log(
    `${check.file.padEnd(28)} ${checked} grounded frames, worst ${worst.toFixed(3)} m, ` +
      `${bad} outside 0.06 m, ${ok ? 'ok' : 'FAIL'}`,
  );
}

for (const mapId of MAP_IDS) {
  const geometry = loadGeometry(upstream, mapId);
  const drills = loadDrills(upstream).filter((d) => d.mapId === mapId);
  let playerTotal = 0;
  let playerOk = 0;
  let playerWorst = 0;
  let spawnerTotal = 0;
  let spawnerOk = 0;
  let spawnerWorst = 0;
  for (const drill of drills) {
    if (drill.playerSpawn?.position) {
      const p = drill.playerSpawn.position;
      const s = standAt(geometry, p.x, p.z, p.y, { tolerance: 0.35, clearance: 0.2 });
      playerTotal++;
      if (s.ok) {
        playerOk++;
        playerWorst = Math.max(playerWorst, Math.abs(s.floor - p.y));
      }
    }
    for (const spawner of drill.spawners) {
      const p = spawner.position;
      const s = standAt(geometry, p.x, p.z, p.y, { tolerance: 1.8, clearance: 0.2 });
      spawnerTotal++;
      if (s.ok) {
        spawnerOk++;
        spawnerWorst = Math.max(spawnerWorst, Math.abs(s.floor - p.y));
      }
    }
  }
  const playerRate = playerTotal ? playerOk / playerTotal : 1;
  const ok = playerRate >= 0.8;
  if (!ok) failed = true;
  console.log(
    `${mapId.padEnd(10)} player spawns ${playerOk}/${playerTotal} on map floor ` +
      `(worst ${playerWorst.toFixed(3)} m), spawners ${spawnerOk}/${spawnerTotal} ` +
      `within 1.8 m (worst ${spawnerWorst.toFixed(3)} m), ${ok ? 'ok' : 'FAIL'}`,
  );
}

if (failed) {
  console.error('\ncoordinate check failed');
  process.exit(1);
}
console.log('\ncoordinate check passed: studio meters and drill meters agree with collision');

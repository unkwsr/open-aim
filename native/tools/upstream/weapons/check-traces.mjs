// Checks data/rulesets/upstream-weapons.json against the committed shot traces.
//
// Four traces replay upstream at f74986c: each records a first shot on a 500 HP target 8 m
// away, a deliberate miss, the spread in degrees and the bot health after the hit. This tool
// checks the magazine size, the first-shot spread, the damage for the hit zone and distance,
// and that no two shots are closer than the weapon's fire interval.
//
// Run: node tools/upstream/weapons/check-traces.mjs
// Exit 0 when every check passes, 1 with one line per mismatch otherwise.

import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { REPO_ROOT } from './source.mjs';
import { sampleArrayCurve } from './curves.mjs';

const DATA = join(REPO_ROOT, 'data', 'rulesets', 'upstream-weapons.json');
const TRACES = join(REPO_ROOT, 'traces');
const TICK_SECONDS = 1 / 128;
const STILL = 0;
const TARGET_HEALTH = 500;

const data = JSON.parse(readFileSync(DATA, 'utf8'));
const dataLines = Object.fromEntries(
  Object.entries(data.tables).map(([key, value]) => [key, value.lines.join('-')]),
);

const problems = [];
const report = [];

function loadTrace(name) {
  return readFileSync(join(TRACES, `${name}.jsonl`), 'utf8')
    .trim()
    .split('\n')
    .map((line) => JSON.parse(line));
}

function firstShotSpread(profile) {
  if (!profile) return null;
  const error = profile.error;
  return sampleArrayCurve(error.curve, 0) * error.state[STILL];
}

function adsFirstShotSpread(profile) {
  if (!profile) return null;
  const error = profile.error;
  const base = error.adsCurve ? sampleArrayCurve(error.adsCurve, 0) : sampleArrayCurve(error.curve, 0);
  return (base * error.adsMult[STILL] + error.adsAdd[STILL]) * error.state[STILL];
}

function damageAt(weapon, part, meters) {
  const bands = weapon.damageByDistance;
  if (!bands) return null;
  const band = bands.find((entry) => meters < entry.endMeters) ?? bands[bands.length - 1];
  return band[part];
}

function heldAmmo(row, gun) {
  const player = row.player;
  if (player.slotPrimary === gun) return { slot: 'primary', ammo: player.slotPrimaryAmmo, active: player.slotActive === 'primary' };
  if (player.slotSecondary === gun) return { slot: 'secondary', ammo: player.slotSecondaryAmmo, active: player.slotActive === 'secondary' };
  return null;
}

function check(name, gunId, gun) {
  const rows = loadTrace(name);
  const shots = rows.flatMap((row) => row.shots.map((shot) => ({ row, shot })));
  if (shots.length < 2) {
    problems.push(`${name}: expected two recorded shots, found ${shots.length}`);
    return;
  }

  const ammo = heldAmmo(rows[0], gunId);
  if (!ammo) {
    problems.push(`${name}: row 0 does not hold ${gunId}`);
  } else {
    const ok = ammo.ammo === gun.magazineSize;
    report.push(
      `${name}: magazine ${ammo.ammo}/${gun.magazineSize} (${ammo.slot}, ${ammo.active ? 'held' : 'stored'}) ${ok ? 'ok' : 'MISMATCH'}`,
    );
    if (!ok) problems.push(`${name}: magazine ${ammo.ammo} does not match ${gun.magazineSize}`);
  }

  // First shot spread against each first-shot model the weapon defines.
  const first = shots[0].shot;
  const hip = firstShotSpread(gun.hipFire);
  const ads = gun.zoomedFire ? firstShotSpread(gun.zoomedFire) : adsFirstShotSpread(gun.hipFire);
  const models = [
    ['hip', hip],
    ['zoomed', ads],
  ].filter(([, value]) => value !== null && value !== undefined);
  const matched = models.filter(([, value]) => Math.abs(value - first.spreadDeg) <= 1e-9);
  if (matched.length === 0) {
    problems.push(
      `${name}: recorded first-shot spread ${first.spreadDeg} matches neither hip ${hip} nor scoped ${ads}`,
    );
  } else {
    report.push(
      `${name}: first-shot spread ${first.spreadDeg} = ${matched[0][0]} model (hip ${hip}, scoped ${ads}) ok`,
    );
  }
  const firstModel = matched[0]?.[0] ?? 'hip';
  const shotRate = (shotIndex) => {
    if (shotIndex === 0 && firstModel === 'zoomed') return gun.adsFireRatePerSecond ?? gun.fireRatePerSecond;
    return gun.fireRatePerSecond;
  };

  // Damage for every shot that hit, using the recorded distance and zone.
  for (const { row, shot } of shots) {
    if (shot.hitActorId === null || shot.hitPart === null) continue;
    const distance = Math.hypot(
      shot.hitPoint.x - shot.origin.x,
      shot.hitPoint.y - shot.origin.y,
      shot.hitPoint.z - shot.origin.z,
    );
    const expected = damageAt(gun, shot.hitPart, distance);
    const before = rows[Math.max(0, row.frame - 1)].bots.find((bot) => bot.id === shot.hitActorId);
    const after = row.bots.find((bot) => bot.id === shot.hitActorId);
    if (!before || !after) {
      problems.push(`${name}: cannot find actor ${shot.hitActorId} around frame ${row.frame}`);
      continue;
    }
    const beforeHealth = before.health ?? TARGET_HEALTH;
    const drop = beforeHealth - after.health;
    const ok = expected !== null && Math.abs(drop - expected) <= 1e-6;
    report.push(
      `${name}: ${shot.hitPart} at ${distance.toFixed(3)} m dealt ${drop}, table ${expected} ${ok ? 'ok' : 'MISMATCH'}`,
    );
    if (!ok) {
      problems.push(
        `${name}: ${shot.hitPart} at ${distance.toFixed(3)} m dealt ${drop}, table ${expected} (damage table lines ${dataLines.damage})`,
      );
    }
  }

  // No shot pair may be closer than one fire interval of the faster shot in the pair.
  for (let index = 1; index < shots.length; index += 1) {
    const previous = shots[index - 1].shot;
    const current = shots[index].shot;
    const interval = (current.tick - previous.tick) * TICK_SECONDS;
    const fastest = Math.max(shotRate(index - 1), shotRate(index));
    const minimum = 1 / fastest;
    const ok = interval >= minimum - TICK_SECONDS;
    report.push(
      `${name}: shot ${index} after ${interval.toFixed(4)} s, interval ${minimum.toFixed(4)} s ${ok ? 'ok' : 'MISMATCH'}`,
    );
    if (!ok) {
      problems.push(
        `${name}: shots ${index - 1} and ${index} are ${interval.toFixed(4)} s apart, faster than ${fastest}/s (fire model lines ${dataLines.hipFire})`,
      );
    }
  }
}

const weapons = new Map(data.weapons.map((weapon) => [weapon.id, weapon]));
const traces = [
  ['shot-vandal', 'vandal'],
  ['shot-phantom', 'phantom'],
  ['shot-sheriff', 'sheriff'],
  ['shot-operator', 'operator'],
];
for (const [name, gun] of traces) {
  const weapon = weapons.get(gun);
  if (!weapon) {
    problems.push(`${name}: ${gun} is missing from the ruleset`);
    continue;
  }
  check(name, gun, weapon);
}
process.stdout.write(report.join('\n') + '\n');
if (problems.length > 0) {
  process.stderr.write('\nMismatches:\n');
  for (const problem of problems) process.stderr.write(`  ${problem}\n`);
  process.exit(1);
}
process.stdout.write(`\nAll ${traces.length} shot traces agree with the upstream weapon table\n`);

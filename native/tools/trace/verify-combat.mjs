import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const folder = process.argv[2] ?? fileURLToPath(new URL("../../traces/", import.meta.url));
function load(name) {
  const rows = readFileSync(path.join(folder, name + ".jsonl"), "utf8")
    .trimEnd().split("\n").map(JSON.parse);
  for (const [frame, row] of rows.entries()) {
    assert.equal(row.frame, frame);
    assert.equal(row.tick, frame + 1);
    assert.equal(row.dt, 1 / 128);
  }
  return rows;
}

const damages = { vandal: 160, phantom: 156, sheriff: 159.5, operator: 255 };
for (const [weapon, damage] of Object.entries(damages)) {
  const rows = load("shot-" + weapon);
  const fired = rows.filter(row => row.shots.length);
  assert.equal(fired.length, 2);
  for (const row of fired) {
    const { player } = row;
    const held = player.slotActive === "secondary" ? player.slotSecondary : player.slotPrimary;
    assert.equal(held, weapon);
    assert.equal(row.shots.length, 1);
    const [shot] = row.shots;
    assert.ok(Object.values(shot.origin).every(Number.isFinite));
    assert.ok(Math.abs(Math.hypot(...Object.values(shot.direction)) - 1) < 1e-9);
  }
  const [[hit], [miss]] = fired.map(row => row.shots);
  assert.equal(hit.hitPart, "head");
  assert.equal(hit.hitActorId, 1);
  assert.deepEqual(hit.damage, [{ actorId: 1, zone: "head", damage, healthBefore: 500 }]);
  assert.equal(fired[0].bots[0].health, 500 - damage);
  assert.equal(miss.hitActorId, null);
  assert.equal(miss.hitPart, null);
  assert.deepEqual(miss.damage, []);
  if (weapon === "operator") {
    assert.equal(hit.spreadDeg, 0);
    assert.equal(miss.spreadDeg, 5);
  }
}

const respawn = load("drill-respawn");
const [spawn] = respawn.flatMap(row => row.spawns);
assert.equal(spawn.tick, 1);
assert.ok(respawn.some(row => row.bots.some(bot => bot.id === spawn.actorId && !bot.alive)));
assert.ok(respawn.at(-1).bots.some(bot =>
  bot.id === spawn.actorId && bot.alive && bot.visible && bot.bornTick > spawn.tick));

const shooter = load("drill-shooter");
const enemyShots = shooter.flatMap(row => row.enemyShots);
assert.ok(enemyShots.some(shot => shot.hit && shot.damage > 0 && shot.actorId === 1));
assert.ok(enemyShots.some(shot => !shot.hit && shot.damage === 0));

for (const kind of ["cross", "strafe", "replay"]) {
  const rows = load("drill-" + kind);
  const [first] = rows.flatMap(row => row.spawns);
  const bots = rows.flatMap(row => row.bots)
    .filter(bot => bot.id === first.actorId && bot.alive && bot.visible && bot.behavior[kind]);
  assert.ok(new Set(bots.map(bot => JSON.stringify([bot.position, bot.offset]))).size > 10);
}

console.log("Four weapon traces and five bot behavior traces passed");

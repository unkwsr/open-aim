import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const folder = process.argv[2] ?? fileURLToPath(new URL("../../traces/", import.meta.url));
function load(name) {
  const file = path.join(folder, "ascent-" + name + ".jsonl");
  const rows = readFileSync(file, "utf8").trimEnd().split("\n").map(JSON.parse);
  for (const [index, row] of rows.entries()) {
    assert.equal(row.frame, index);
    assert.equal(row.tick, index + 1);
    assert.equal(row.dt, 1 / 128);
    assert.equal(row.bots.length, 0);
  }
  return rows;
}
const speed = ({ player: { velocity } }) => Math.hypot(velocity.x, velocity.y);

const walk = load("walk");
assert.ok(walk[0].player.position.x - walk.at(-1).player.position.x > 10);
assert.ok(walk[0].camera.yaw - walk.at(-1).camera.yaw > 0.4);
assert.ok(walk.some(row => row.input.resolved.strafe !== 0));

const strafe = load("strafe");
const reversal = strafe.findIndex(row => row.input.resolved.strafe > 0);
assert.ok(strafe[reversal].player.velocity.y > 0);
assert.ok(speed(strafe[reversal + 10]) < speed(strafe[reversal]));
assert.ok(strafe.some(row => row.player.velocity.y < -5));
assert.equal(speed(strafe.at(-1)), 0);

const jump = load("jump");
assert.ok(jump.some(row => row.input.resolved.jump && !row.player.grounded));
assert.ok(Math.max(...jump.map(row => row.player.position.y)) - jump[0].player.position.y > 1);
assert.ok(jump.at(-1).player.grounded);

const crouch = load("crouch");
assert.ok(crouch.some(row => row.player.crouchAmount === 1 && speed(row) > 1));
assert.equal(crouch.at(-1).player.crouchAmount, 0);

const shift = load("shift");
assert.ok(shift.some(row => row.input.resolved.walk && speed(row) > 3));
assert.ok(shift.some(row => !row.input.resolved.walk && speed(row) > 5));

const wall = load("wall");
assert.ok(wall.some((row, i) => {
  const earlier = wall[i - 10];
  return earlier && row.input.resolved.strafe === 1 && row.input.resolved.forward === 1
    && Math.abs(row.player.position.z - earlier.player.position.z) < 1e-4
    && earlier.player.position.x - row.player.position.x > 0.2;
}));

const step = load("step");
assert.ok(step.every(row => row.player.grounded));
assert.ok(step.at(-1).player.position.y - step[0].player.position.y > 3.5);
console.log("Seven Ascent movement traces passed their behavior checks");

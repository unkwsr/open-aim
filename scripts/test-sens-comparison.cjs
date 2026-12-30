const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const src = fs.readFileSync(require.resolve("../app/player-tools.js"), "utf8");
const context = { window: {} };
vm.runInNewContext(src, context);
const { comparisonValues, comparisonScore } = context.window.__aimTools;

test("tracking credits a full second at 15 FPS and discards long stalls", () => {
  const { trackingCredit } = context.window.__aimTools;
  const frames = Array.from({ length: 15 }, () => trackingCredit(1000 / 15, 0, 0));
  assert.equal(Math.round(frames.reduce((sum, n) => sum + n)), 1000);
  assert.equal(trackingCredit(16, 16, 0), 0);
  assert.equal(trackingCredit(16, 9, 12), 16);
  assert.equal(trackingCredit(501, 0, 0), null);
});

test("local ranks distinguish tracking time from switching speed", () => {
  const { skillRank } = context.window.__aimTools;
  assert.equal(skillRank("tracking", 0), "Practice");
  assert.equal(skillRank("tracking", 0.8), "Gold");
  assert.equal(skillRank("switching", 0.002), "Silver");
  assert.equal(skillRank("switching", 0.003), "Gold");
  assert.equal(skillRank("tracking", 0.39), "Practice");
});

test("three distinct settings stay within trainer limits", () => {
  for (const base of [0.01, 0.011, 0.4, 20]) {
    const values = comparisonValues(base);
    assert.equal(new Set(values).size, 3);
    assert.ok(values.includes(base));
    assert.ok(values.every(x => x >= 0.01 && x <= 20));
  }
  assert.deepEqual([...comparisonValues(0.4)].sort(), [0.34, 0.4, 0.46]);
  for (const x of [NaN, 0, 21]) assert.equal(comparisonValues(x).length, 0);
});

test("score rewards speed and penalizes misses", () => {
  const result = comparisonScore(8, 10, 4000);
  assert.equal(result.accuracy, 80);
  assert.equal(result.ms, 500);
  assert.ok(result.score < comparisonScore(8, 8, 4000).score);
  assert.ok(result.score > comparisonScore(8, 10, 5000).score);
});

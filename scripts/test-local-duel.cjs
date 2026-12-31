const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const context = { window: {} };
vm.runInNewContext(fs.readFileSync(require.resolve("../app/player-tools.js"), "utf8"), context);
const { duelResult, comparisonScore } = context.window.__aimTools;

test("tracking compares the percentages displayed to both players", () => {
  const result = duelResult("tracking", [{ score: .731 }, { score: .6 }]);
  assert.equal(result.outcome, "Player 1 wins");
  assert.deepEqual([...result.scores], ["73.1%", "60.0%"]);
  assert.equal(duelResult("tracking", [{ score: .7311 }, { score: .7312 }]).outcome, "Draw");
});

test("switching rewards accuracy at equal speed and supports draws", () => {
  const clean = comparisonScore(8, 8, 4000);
  const missed = comparisonScore(8, 10, 4000);
  const result = duelResult("switching", [missed, clean]);
  assert.equal(result.outcome, "Player 2 wins");
  assert.deepEqual([...result.scores], ["1.60", "2.00"]);
  assert.equal(duelResult("switching", [clean, clean]).outcome, "Draw");
});

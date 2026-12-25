// aim-telemetry-v1: the native bridge's per-round aim telemetry (app/site/local/native-game-bridge.mjs).
const { test } = require("node:test");
const assert = require("node:assert/strict");
const path = require("node:path");
const { pathToFileURL } = require("node:url");

const load = () => import(pathToFileURL(path.join(__dirname, "../app/site/local/native-game-bridge.mjs")).href);

test("a flick round becomes one telemetry detail in ms and degrees", async (t) => {
  const { aimTelemetry } = await load();
  globalThis.__aimSceneBrief = () => ({ shareCode: "d43f842fb33e4d46" });
  t.after(() => { delete globalThis.__aimSceneBrief; });
  const m = {
    time: 30, shots: 4, hits: 2, headshots: 1, kills: 1,
    shootingErrors: [{ movement: 0 }, { movement: 0.5 }, { movement: 0.005 }, { movement: 2 }],
    lives: [{
      seenTick: 100, reactionTick: 116, firstHitTick: 164, killTick: 228, spawnAngleDeg: 20,
      approach: { amplitudeDeg: 20, radiusDeg: 0.7, stopAlongDeg: -1.5, stop: "under", straightness: 0.9 },
      shots: 3, hits: 2, missErrDeg: 1.2, onTargetTicks: 0, aliveTicks: 0,
      flickDirDeg: -90.04, distanceM: 12.345, movingWhenSeen: true, peakSpeedDps: 412.36,
      onTargetTick: 150, settleTick: 160, corrections: 2, missYawDeg: -0.66, missPitchDeg: 0.25,
      headHits: 1, rushedShots: 1,
    }, { seenTick: null, approach: null }],
    accuracyHalves: [0.6666, null],
    trackingLagMs: 40,
  };
  const d = aimTelemetry(m, { rules: { scoring: "kills" } }, 123);
  assert.equal(d.v, 1);
  assert.equal(d.shareCode, "d43f842fb33e4d46");
  assert.equal(d.at, 123);
  assert.equal(d.durationMs, 30000);
  assert.deepEqual([d.shots, d.hits, d.headshots, d.kills], [4, 2, 1, 1]);
  assert.equal(d.movingShotRatio, 0.5);
  assert.equal(d.trackingOnTarget, null);
  assert.equal(d.trackingHead, null);
  assert.deepEqual(d.targets[0], {
    spawnAngleDeg: 20, reactionMs: 125, firstHitMs: 500, killMs: 1000, stop: "under", stopErrDeg: 1.5,
    straightness: 0.9, shots: 3, hits: 2, missErrDeg: 1.2, onTarget: null,
    flickDirDeg: 270, distanceM: 12.3, movingWhenSeen: true, peakSpeedDps: 412.4,
    onTargetMs: 390.6, settleMs: 468.8, corrections: 2, missYawDeg: -0.7, missPitchDeg: 0.3,
    headHits: 1, rushedShots: 1,
  });
  assert.deepEqual(d.accuracyHalves, [0.67, null]);
  assert.equal(d.trackingLagMs, null); // not a tracking drill
  assert.equal(d.trackingReacquireMs, null);
  for (const k of ["flickDirDeg", "distanceM", "movingWhenSeen", "onTargetMs", "settleMs", "corrections", "missYawDeg"]) {
    assert.equal(d.targets[1][k], null, k);
  }
  assert.equal(d.targets[1].reactionMs, null);
  assert.equal(d.targets[1].stop, null);
  assert.equal(d.targets[1].shots, 0);
});

test("tracking rounds report time on target; bad share codes and huge rounds are clamped", async () => {
  const { aimTelemetry } = await load();
  globalThis.__aimSceneBrief = () => ({ shareCode: "not-a-code" });
  const lives = Array.from({ length: 400 }, () => ({ onTargetTicks: 30, aliveTicks: 120 }));
  const d = aimTelemetry({ frames: 200, covered: 150, coveredHead: 50, trackingZones: true, lives,
    trackingLagMs: -31.26, trackingReacquireMs: 117.1875, accuracyHalves: [1.2, 0.5] },
    { rules: { scoring: "tracking" } });
  delete globalThis.__aimSceneBrief;
  assert.equal(d.shareCode, null);
  assert.equal(d.trackingOnTarget, 0.75);
  assert.equal(d.trackingHead, 0.25);
  assert.equal(d.movingShotRatio, null);
  assert.equal(d.kills, null);
  assert.equal(d.targets.length, 300);
  assert.equal(d.targets[0].onTarget, 0.25);
  assert.equal(d.trackingLagMs, -31.3);
  assert.equal(d.trackingReacquireMs, 117.2);
  assert.deepEqual(d.accuracyHalves, [1, 0.5]);
  assert.equal(d.targets[0].headHits, null);
});

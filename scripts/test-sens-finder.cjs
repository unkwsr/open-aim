// sens-finder-v1: tests for the Sens Finder math, scoring and recommendation (app/sens-finder-core.js),
// plus static wiring checks for the UI script and its injection in main.js.
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const core = require('../app/sens-finder-core');

// Small deterministic RNG (mulberry32) so shuffles and targets are reproducible.
function seeded(seed) {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6D2B79F5) >>> 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}
const close = (actual, expected, eps = 1e-6, msg = '') => assert.ok(Math.abs(actual - expected) <= eps, `${msg} expected ${expected} +- ${eps}, got ${actual}`);

test('angles: yaw wraps, angular distance is symmetric and matches the tangent plane for small angles', () => {
  assert.equal(core.wrapYaw(190), -170);
  assert.equal(core.wrapYaw(-190), 170);
  assert.equal(core.wrapYaw(180), 180);
  assert.equal(core.wrapYaw(-180), 180);
  assert.equal(core.wrapYaw(540), 180);
  assert.equal(core.wrapYaw(0), 0);
  close(core.angularDistance(0, 0, 10, 0), 10, 1e-9);
  close(core.angularDistance(0, 0, 0, 10), 10, 1e-9);
  close(core.angularDistance(-175, 0, 175, 0), 10, 1e-9);
  close(core.angularDistance(30, 12, 48, -6), core.angularDistance(48, -6, 30, 12), 1e-12);
  close(core.angularDistance(0, 0, 0, 0), 0, 1e-9);
  const v = core.tangentVector(20, 5, 28, 9);
  close(v.length, Math.hypot(8 * Math.cos(7 * Math.PI / 180), 4), 1e-9);
  close(core.angularDistance(20, 5, 28, 9), v.length, 0.05);
  close(core.tangentVector(179, 0, -179, 0).x, 2, 1e-9); // crosses the +/-180 seam
  assert.equal(core.clampPitch(200), 89);
  assert.equal(core.clampPitch(-200), -89);
});

test('sensitivity numbers: eDPI and cm/360 match the Sens tools formulas', () => {
  close(core.eDPI(0.4, 800), 320, 1e-9);
  // 360 / (0.4 * 0.07) = 12857.14 counts per turn; / 800 dpi = 16.071 in = 40.82 cm
  close(core.inches360(0.4, 800), 360 / (0.4 * 0.07) / 800, 1e-9);
  close(core.cm360(0.4, 800), 360 / (0.4 * 0.07) / 800 * 2.54, 1e-9);
  close(core.cm360(0.4, 800), 40.82, 0.01);
  assert.equal(core.formatSens(0.4), '0.400');
  assert.equal(core.formatSens(0.41234), '0.412');
  assert.equal(core.formatMult(1), '1.00\u00d7');
  assert.equal(core.formatMult(1.254), '1.25\u00d7');
});

test('stage 1: five levels around the current sensitivity, shuffled, deduplicated and clamped', () => {
  const list = core.stageOneCandidates(0.4, seeded(1));
  assert.equal(list.length, 5);
  assert.deepEqual(list.map((c) => c.sens).sort((a, b) => a - b), [0.24, 0.32, 0.4, 0.5, 0.64]);
  assert.deepEqual(list.map((c) => c.mult).sort((a, b) => a - b), [0.6, 0.8, 1, 1.25, 1.6]);
  const order = list.map((c) => c.sens);
  assert.notDeepEqual(order, [0.24, 0.32, 0.4, 0.5, 0.64], 'shuffled, not sorted');
  // Different seeds shuffle differently.
  const orders = new Set([1, 2, 3, 4, 5].map((s) => core.stageOneCandidates(0.4, seeded(s)).map((c) => c.sens).join(',')));
  assert.ok(orders.size > 1);
  // High sensitivity: levels above VALORANT's 10 are clamped and duplicates dropped.
  const high = core.stageOneCandidates(8, seeded(2));
  assert.ok(high.every((c) => c.sens <= 10 && c.sens >= core.MIN_SENS));
  assert.equal(new Set(high.map((c) => c.sens)).size, high.length);
  assert.ok(high.some((c) => c.sens === 10), 'clamped to 10');
  // Very low sensitivity still yields valid, unique levels inside the range.
  const low = core.stageOneCandidates(0.012, seeded(3));
  assert.ok(low.length >= 3 && low.every((c) => c.sens >= core.MIN_SENS));
});

test('stage 2: winner plus neighbours, or one step further out at the edges', () => {
  const aggs = (totals) => [0.6, 0.8, 1.0, 1.25, 1.6].map((mult, i) => ({ mult, sens: 0.4 * mult, total: totals[i] }));
  const set = (list) => list.map((c) => c.sens).sort((a, b) => a - b);
  // Interior winner at 1.0x (0.4): re-test 0.4 with 0.32 and 0.5.
  assert.deepEqual(set(core.stageTwoCandidates(0.4, aggs([30, 50, 72, 60, 45]), seeded(1))), [0.32, 0.4, 0.5]);
  // Winner at the lowest level (0.6x): 0.24 re-tested with 0.32 and one step further down (0.24 / 1.6 = 0.15).
  assert.deepEqual(set(core.stageTwoCandidates(0.4, aggs([70, 55, 50, 45, 40]), seeded(1))), [0.15, 0.24, 0.32]);
  // Winner at the highest level (1.6x): 0.64 re-tested with 0.5 and one step further up (0.64 * 1.6 = 1.024 -> 1.024).
  assert.deepEqual(set(core.stageTwoCandidates(0.4, aggs([30, 40, 45, 50, 70]), seeded(1))), [0.5, 0.64, 1.024]);
  // Shuffled order.
  const orders = new Set([1, 2, 3, 4, 5, 6].map((s) => core.stageTwoCandidates(0.4, aggs([30, 50, 72, 60, 45]), seeded(s)).map((c) => c.sens).join(',')));
  assert.ok(orders.size > 1);
  // Edge extrapolation is clamped to VALORANT's range: winning 10 with 9 below leaves [10, 9] (the
  // next step out would be above 10 again, so it is dropped as a duplicate).
  const top = core.stageTwoCandidates(9, [{ mult: 0.6, sens: 5.4, total: 40 }, { mult: 0.8, sens: 7.2, total: 40 }, { mult: 1, sens: 9, total: 40 }, { mult: 1.1111, sens: 10, total: 80 }], seeded(1));
  assert.deepEqual(top.map((c) => c.sens).sort((a, b) => a - b), [9, 10]);
  assert.deepEqual(core.stageTwoCandidates(0.4, [], seeded(1)), []);
});

test('flick targets: distance, radius and bounds follow the task rules', () => {
  const rng = seeded(11);
  for (let i = 0; i < 300; i++) {
    const camYaw = -360 + rng() * 720, camPitch = -30 + rng() * 60;
    const std = core.createFlickTarget(rng, camYaw, camPitch, 'standard');
    assert.equal(std.kind, 'standard');
    assert.equal(std.radius, core.TARGETS.standard.radius);
    // Vertical offsets are flattened to 62% (wider than tall like a screen), so the actual angle is
    // between 0.62x and 1x the sampled spawn distance.
    assert.ok(std.distance >= 8 * 0.62 - 0.2 && std.distance <= 26 + 0.2, 'standard distance ' + std.distance);
    close(std.distance, core.angularDistance(camYaw, camPitch, std.yaw, std.pitch), 1e-6);
    assert.ok(std.pitch >= -89 && std.pitch <= 89);
    const small = core.createFlickTarget(rng, camYaw, camPitch, 'small');
    assert.equal(small.kind, 'small');
    assert.equal(small.radius, core.TARGETS.small.radius);
    assert.ok(small.distance >= 2.5 * 0.62 - 0.2 && small.distance <= 8.5 + 0.2, 'small distance ' + small.distance);
    // Spawn stays on screen for a 16:9 view at 103 degrees horizontal FOV (half vertical ~35 deg).
    const v = core.tangentVector(camYaw, camPitch, std.yaw, std.pitch);
    assert.ok(Math.abs(v.x) < 30 && Math.abs(v.y) < 19, `flick stays in view: ${v.x.toFixed(1)}, ${v.y.toFixed(1)}`);
  }
  // The yaw offset does not jump across the +/-180 seam.
  const seam = core.createFlickTarget(seeded(5), 179, 0, 'standard');
  assert.ok(Math.abs(core.wrapYaw(seam.yaw - 179)) <= 26.01);
});

test('flick target mix: about 30% small, at least one of each kind', () => {
  assert.deepEqual(core.flickKinds(1, seeded(1)), ['standard']);
  for (const [count, small] of [[4, 1], [11, 3], [15, 5], [18, 5]]) {
    for (let seed = 1; seed <= 12; seed++) {
      const kinds = core.flickKinds(count, seeded(seed));
      assert.equal(kinds.length, count);
      assert.equal(kinds.filter((k) => k === 'small').length, small, `count ${count}`);
      assert.ok(kinds.includes('standard'));
    }
  }
  assert.equal(core.flickKinds(11, seeded(2)).join(), core.flickKinds(11, seeded(2)).join(), 'seeded shuffle is reproducible');
  assert.notEqual(core.flickKinds(11, seeded(2)).join(), core.flickKinds(11, seeded(3)).join());
});

const flickTarget = (over = {}) => ({
  hit: true, timeMs: 1000, shots: 1, firstShotHit: true, pathDeg: 12, distanceDeg: 12, overshootDeg: 0, ...over,
});

test('flick score rewards accuracy, first-shot hits, speed and clean paths', () => {
  const perfect = core.scoreFlick(Array.from({ length: 10 }, () => flickTarget({ timeMs: 600 })));
  close(perfect.score, 100, 1e-9);
  assert.equal(perfect.accuracy, 1);
  assert.equal(perfect.firstShot, 1);
  assert.equal(perfect.overshoot, 0);
  close(perfect.efficiency, 1, 1e-9);

  const base = Array.from({ length: 10 }, () => flickTarget({ timeMs: 1200 }));
  const sBase = core.scoreFlick(base).score;
  // Faster is better.
  const faster = core.scoreFlick(base.map((t) => ({ ...t, timeMs: 800 }))).score;
  const slower = core.scoreFlick(base.map((t) => ({ ...t, timeMs: 1800 }))).score;
  assert.ok(faster > sBase && sBase > slower, `${faster} > ${sBase} > ${slower}`);
  // Extra clicks lower accuracy.
  const spam = core.scoreFlick(base.map((t) => ({ ...t, shots: 3, firstShotHit: false }))).score;
  assert.ok(spam < sBase, 'spam scores lower');
  // Overshoot and a longer path lower the control part.
  const overshoot = core.scoreFlick(base.map((t) => ({ ...t, overshootDeg: 6 }))).score;
  const wandering = core.scoreFlick(base.map((t) => ({ ...t, pathDeg: 30 }))).score;
  assert.ok(overshoot < sBase && wandering < sBase, 'overshoot and excess path lower the score');
  close(core.scoreFlick(base.map((t) => ({ ...t, overshootDeg: 3 }))).overshoot, 0.25, 1e-9);
  close(core.scoreFlick(base.map((t) => ({ ...t, pathDeg: 24 }))).efficiency, 0.5, 1e-9);
  // Timed out targets count against first-shot rate and completion.
  const withTimeouts = core.scoreFlick([...base.slice(0, 7), ...Array.from({ length: 3 }, () => flickTarget({ hit: false, timeMs: 5000, shots: 0, firstShotHit: false }))]);
  assert.equal(withTimeouts.hits, 7);
  assert.equal(withTimeouts.firstShot, 0.7);
  assert.ok(withTimeouts.score < sBase);
  // Never hit anything -> 0, no NaN.
  const none = core.scoreFlick(Array.from({ length: 5 }, () => flickTarget({ hit: false, shots: 2, firstShotHit: false })));
  assert.equal(none.score, 0);
  assert.equal(none.medianTimeMs, null);
  assert.equal(core.scoreFlick([]).score, 0);
  // Median time uses hits only and handles even counts.
  const med = core.scoreFlick([flickTarget({ timeMs: 500 }), flickTarget({ timeMs: 700 }), flickTarget({ timeMs: 900 }), flickTarget({ hit: false, timeMs: 5000, shots: 0, firstShotHit: false })]);
  assert.equal(med.medianTimeMs, 700);
  // Score stays inside 0..100 for odd inputs.
  const odd = core.scoreFlick([flickTarget({ pathDeg: 0, distanceDeg: 0, overshootDeg: 999, timeMs: 1 })]);
  assert.ok(odd.score >= 0 && odd.score <= 100 && Number.isFinite(odd.score));
});

test('tracking score: time on target and how close the crosshair stays', () => {
  const radius = 1.25;
  const perfect = core.scoreTrack(Array.from({ length: 100 }, () => 0.1), radius);
  assert.equal(perfect.onTarget, 1);
  close(perfect.precision, 1 - 0.1 / radius / 2, 1e-9);
  assert.ok(perfect.score > 98);
  const missing = core.scoreTrack(Array.from({ length: 100 }, () => radius * 2), radius);
  assert.equal(missing.onTarget, 0);
  assert.equal(missing.precision, 0);
  assert.equal(missing.score, 0);
  // Half the frames at 0.3 radii error (on target), half at 1.3 radii (off): mean error 0.8 radii.
  const half = core.scoreTrack(Array.from({ length: 100 }, (_, i) => (i < 50 ? radius * 0.3 : radius * 1.3)), radius);
  close(half.onTarget, 0.5, 1e-9);
  close(half.meanErrorRel, 0.8, 1e-9);
  close(half.precision, 0.6, 1e-9);
  close(half.score, 100 * (0.65 * 0.5 + 0.35 * 0.6), 1e-9);
  assert.equal(core.scoreTrack([], radius).score, 0);
  assert.equal(core.scoreTrack([NaN, Infinity], radius).frames, 0);
  assert.equal(core.TRACK_RADIUS, radius);
});

test('tracking pattern: strafes inside the view, continuous, reproducible, and stays in bounds', () => {
  for (let seed = 1; seed <= 40; seed++) {
    const rng = seeded(seed);
    const pat = core.createTrackingPattern(rng, 9000);
    assert.equal(pat.durationMs, 9000);
    assert.equal(pat.radius, 1.25);
    assert.ok(pat.keys.length >= 5);
    assert.equal(pat.keys[0].t, 0);
    assert.ok(pat.keys[pat.keys.length - 1].t >= 9000);
    let prev = core.trackingAt(pat, 0);
    close(prev.yaw, pat.keys[0].yaw, 1e-12);
    for (const k of pat.keys) assert.ok(Math.abs(k.yaw) <= 14 + 1e-9, 'within the view: ' + k.yaw);
    // Continuity and bounds across the whole trial at 1 ms steps (path may not jump).
    for (let t = 10; t <= 9000; t += 10) {
      const p = core.trackingAt(pat, t);
      assert.ok(Number.isFinite(p.yaw) && Number.isFinite(p.pitch));
      assert.ok(Math.abs(p.yaw) <= 14.5, 'yaw stays in view: ' + p.yaw);
      assert.ok(Math.abs(p.pitch) < 8, 'pitch wobble stays small: ' + p.pitch);
      assert.ok(Math.abs(p.yaw - prev.yaw) <= 0.8, `no teleport at ${t}ms (${prev.yaw} -> ${p.yaw})`);
      prev = p;
    }
    // Reversal actually happens: direction changes and the target does not stay put.
    const ys = pat.keys.map((k) => k.yaw);
    assert.ok(Math.max(...ys) - Math.min(...ys) > 4, 'target moves enough to track');
    assert.ok(ys.some((y, i) => i > 1 && Math.sign(y - ys[i - 1]) !== Math.sign(ys[i - 1] - ys[i - 2])), 'direction reverses');
    // Clamped at and past the end (the last segment may run past durationMs; sampling stops there).
    assert.deepEqual(core.trackingAt(pat, 999999), core.trackingAt(pat, pat.durationMs));
    assert.deepEqual(core.trackingAt(pat, -50), core.trackingAt(pat, 0));
    // Same seed, same pattern.
    const pat2 = core.createTrackingPattern(seeded(seed), 9000);
    assert.deepEqual(pat2, pat);
  }
});

test('aggregate: averages repeat trials per sensitivity and combines flick + tracking', () => {
  const flick = (score) => ({ score, accuracy: 0.8, firstShot: 0.6, medianTimeMs: 1000, overshoot: 0.2, efficiency: 0.9 });
  const track = (score) => ({ score, onTarget: 0.7, meanErrorDeg: 0.5 });
  const rows = [
    { mult: 1.0, sens: 0.4, stage: 1, flick: flick(60), track: track(50) },
    { mult: 0.8, sens: 0.32, stage: 1, flick: flick(40), track: track(30) },
    { mult: 1.0, sens: 0.4, stage: 2, flick: flick(70), track: track(60) },
    { mult: 1.25, sens: 0.5, stage: 1, flick: flick(50), track: track(40) },
  ];
  const aggs = core.aggregateTrials(rows, 0.4);
  assert.deepEqual(aggs.map((a) => a.sens), [0.32, 0.4, 0.5]);
  const mid = aggs[1];
  assert.equal(mid.trials, 2);
  assert.equal(mid.flick, 65);
  assert.equal(mid.track, 55);
  close(mid.total, core.combine(65, 55), 1e-9);
  close(core.combine(65, 55), 0.55 * 65 + 0.45 * 55, 1e-9);
  assert.equal(mid.mult, 1);
  assert.equal(aggs[0].mult, 0.8);
  assert.equal(aggs[0].trials, 1);
  assert.equal(aggs[0].breakdown.accuracy, 0.8);
  assert.equal(mid.breakdown.onTarget, 0.7);
  // Rows without both tasks or without a sensitivity are ignored; an empty list gives [].
  assert.deepEqual(core.aggregateTrials([{ mult: 1, sens: 0.4, flick: flick(10) }, { mult: 1, sens: 0 }], 0.4), []);
  assert.deepEqual(core.aggregateTrials([], 0.4), []);
});

test('aggregate: longer trials weigh more than short ones', () => {
  const f = (score, targets) => ({ score, targets, accuracy: 0.8, firstShot: 0.6, medianTimeMs: 1000, overshoot: 0.2, efficiency: 0.9 });
  const t = (score) => ({ score, onTarget: 0.7, meanErrorDeg: 0.5 });
  const rows = [
    { mult: 1, sens: 0.4, stage: 1, flick: f(60, 11), track: t(50) }, // short stage-1 trial: 11 targets
    { mult: 1, sens: 0.4, stage: 2, flick: f(80, 15), track: t(70) }, // longer stage-2 trial: 15 targets
  ];
  const [a] = core.aggregateTrials(rows, 0.4);
  close(a.flick, (11 * 60 + 15 * 80) / 26, 1e-9);
  close(a.track, (11 * 50 + 15 * 70) / 26, 1e-9);
  close(a.total, core.combine(a.flick, a.track), 1e-9);
  close(a.breakdown.accuracy, 0.8, 1e-9);
  assert.equal(a.trials, 2);
  // Rows without a target count (minimal records) weigh the same.
  const flat = core.aggregateTrials([
    { mult: 1, sens: 0.4, flick: f(60, 0), track: t(50) },
    { mult: 1, sens: 0.4, flick: f(80, undefined), track: t(70) },
  ], 0.4);
  close(flat[0].flick, 70, 1e-9);
  close(flat[0].track, 60, 1e-9);
});

const agg = (mult, total, sens = Math.round(0.4 * mult * 1000) / 1000) => ({ mult, sens, total, flick: total, track: total, trials: 1 });
const stage1 = (totals) => [0.6, 0.8, 1.0, 1.25, 1.6].map((mult, i) => agg(mult, totals[i]));

test('recommend: picks the best tested level at the edges, with confidence from the margin', () => {
  const low = core.recommend(stage1([80, 60, 50, 45, 40]), 0.4);
  assert.equal(low.recommendedSens, 0.24);
  assert.equal(low.bestSens, 0.24);
  assert.equal(low.interpolated, false);
  assert.equal(low.recommendedMult, 0.6);
  assert.equal(low.confidence, 'high');
  assert.equal(low.margin, 20);
  assert.equal(low.runnerUpSens, 0.32);

  const high = core.recommend(stage1([40, 45, 50, 60, 80]), 0.4);
  assert.equal(high.recommendedSens, 0.64);
  assert.equal(high.recommendedMult, 1.6);
  assert.equal(high.interpolated, false);

  assert.equal(core.recommend(stage1([40, 60, 70, 55, 40]), 0.4).confidence, 'high');   // margin 10
  assert.equal(core.recommend(stage1([40, 62, 70, 68, 40]), 0.4).confidence, 'medium'); // margin 2
  assert.equal(core.recommend(stage1([40, 62, 70, 69.2, 40]), 0.4).confidence, 'low');  // margin 0.8
  assert.equal(core.recommend([], 0.4), null);
  assert.equal(core.recommend(null, 0.4), null);
});

test('recommend: a concave peak between levels moves part-way toward the vertex', () => {
  // Peak at 1.0x (70) with 0.8x = 55 and 1.25x = 60: the vertex sits between 1.0x and 1.25x.
  const r = core.recommend(stage1([35, 55, 70, 60, 40]), 0.4);
  assert.equal(r.bestSens, 0.4);
  assert.equal(r.interpolated, true);
  assert.ok(r.recommendedSens > 0.4 && r.recommendedSens < 0.5, 'between best tested and the higher neighbour: ' + r.recommendedSens);
  assert.ok(r.recommendedSens < r.bestSens * r.vertexMult, 'takes only part of the move to the vertex');
  assert.equal(r.recommendedSens, Math.round(r.recommendedSens * 1000) / 1000);
  close(r.recommendedMult, r.recommendedSens / 0.4, 1e-4);

  // Mirror case: the better neighbour is below, so the recommendation moves down.
  const left = core.recommend(stage1([35, 60, 70, 55, 40]), 0.4);
  assert.ok(left.interpolated && left.recommendedSens < 0.4 && left.recommendedSens > 0.32, 'moves toward the lower neighbour: ' + left.recommendedSens);
  assert.equal(left.recommendedSens, Math.round(left.recommendedSens * 1000) / 1000);

  // Exact parabola y = 70 - 10 * (log2(mult))^2 is symmetric in log space: vertex at 1.0x, no move.
  const symmetric = [0.6, 0.8, 1.0, 1.25, 1.6].map((mult) => agg(mult, 70 - 10 * Math.pow(Math.log2(mult), 2)));
  const s = core.recommend(symmetric, 0.4);
  assert.equal(s.recommendedSens, 0.4);
  assert.equal(s.interpolated, false);
  assert.ok(Math.abs(s.vertexMult - 1) < 1e-6, 'vertex at 1.0x: ' + s.vertexMult);

  // Known vertex: scores 60, 70, 64 at 0.8x, 1.0x, 1.25x (drops more below than above, so the peak
  // sits above 1.0x). The recommendation takes 70% of the way to that vertex.
  const [p0, p1, p2] = [agg(0.8, 60), agg(1.0, 70), agg(1.25, 64)];
  const only3 = core.recommend([p0, p1, p2], 0.4);
  const x1 = Math.log2(0.8), x2 = 0, x3 = Math.log2(1.25);
  const den = (x1 - x2) * (x1 - x3) * (x2 - x3);
  const a = (60 * (x2 - x3) + 70 * (x3 - x1) + 64 * (x1 - x2)) / den;
  const b = (60 * (x3 * x3 - x2 * x2) + 70 * (x1 * x1 - x3 * x3) + 64 * (x2 * x2 - x1 * x1)) / den;
  const vertex = Math.pow(2, -b / (2 * a));
  assert.ok(vertex > 1, 'vertex above 1.0x: ' + vertex);
  const expected = 0.4 * Math.pow(vertex, 0.7);
  close(only3.recommendedSens, Math.round(expected * 1000) / 1000, 1e-9);
  assert.ok(only3.recommendedSens > 0.4 && only3.recommendedSens < 0.5);
  // With 60/70/60 the neighbours are symmetric in log space (0.8 * 1.25 = 1), so the vertex is 1.0x.
  const sym = core.recommend([agg(0.8, 60), agg(1.0, 70), agg(1.25, 60)], 0.4);
  assert.equal(sym.recommendedSens, 0.4);
  assert.equal(sym.interpolated, false);
  close(sym.vertexMult, 1, 1e-9);

  // A tiny move (under half a thousandth) snaps back to the best tested level.
  const flat = core.recommend([agg(0.8, 69.99), agg(1.0, 70), agg(1.25, 69.99)], 0.4);
  assert.equal(flat.recommendedSens, 0.4);
  assert.equal(flat.interpolated, false);
  assert.equal(flat.keptCurrent, true, 'a 0.01 point margin keeps current and says so');
  assert.equal(core.recommend(stage1([40, 60, 70, 55, 40]), 0.4).keptCurrent, false, 'a clear win is not "kept"');

  // Low confidence (margin under 1.5 points) stays on the current sensitivity when it is tied with
  // the top; a concave peak is only interpolated at medium/high confidence.
  const shaky = core.recommend([agg(0.8, 54.2), agg(1.0, 55), agg(1.25, 54.6), agg(1.6, 40)], 0.4);
  assert.equal(shaky.confidence, 'low');
  assert.equal(shaky.keptCurrent, true, 'current 0.4 is the (tied) best level: kept');
  assert.equal(shaky.recommendedSens, 0.4);
  assert.equal(shaky.interpolated, false);
  assert.equal(shaky.vertexMult, 1, 'no vertex is fitted when the margin is under the confidence gate');

  // Medium confidence (margin 1.5 to 4 points) does interpolate toward a one-sided vertex.
  const medium = core.recommend([agg(0.8, 60), agg(1.0, 70), agg(1.25, 68)], 0.4);
  assert.equal(medium.confidence, 'medium');
  assert.equal(medium.interpolated, true);
  assert.ok(medium.recommendedSens > 0.41 && medium.recommendedSens < 0.43, 'interpolated above 1.0x: ' + medium.recommendedSens);
  assert.ok(medium.recommendedSens > 0.4 && medium.recommendedSens < 0.5);

  // Aggregates from aggregateTrials work end to end, including a non-0.4 base sensitivity.
  const rowsFor = (s1sens, totals) => totals.map((total, i) => {
    const mult = [0.6, 0.8, 1.0, 1.25, 1.6][i];
    return {
      mult, sens: Math.round(s1sens * mult * 1000) / 1000, stage: 1,
      flick: { score: total, accuracy: 0.8, firstShot: 0.6, medianTimeMs: 1000, overshoot: 0.1, efficiency: 0.9 },
      track: { score: total, onTarget: 0.7, meanErrorDeg: 0.5 },
    };
  });
  const e2e = core.recommend(core.aggregateTrials(rowsFor(0.25, [40, 55, 72, 65, 45]), 0.25), 0.25);
  assert.ok(e2e.recommendedSens > 0.25 && e2e.recommendedSens <= 0.313, 'recommends near the 0.25-0.313 bracket: ' + e2e.recommendedSens);
  assert.ok(e2e.recommendedSens >= 0.25 && e2e.recommendedSens <= 0.313);
});

test('recommend: low confidence keeps the current sensitivity when it is within noise of the top', () => {
  // Best tested 0.32 (70) beats the current 0.4 (69.2) by 0.8 points: tied, so keep 0.4.
  const sticky = core.recommend(stage1([50, 70, 69.2, 60, 45]), 0.4);
  assert.equal(sticky.confidence, 'low');
  assert.equal(sticky.bestSens, 0.32);
  assert.equal(sticky.keptCurrent, true);
  assert.equal(sticky.recommendedSens, 0.4);
  assert.equal(sticky.recommendedMult, 1);
  assert.equal(sticky.interpolated, false);
  close(sticky.currentGap, 0.8, 1e-9);

  // Current 0.4 is the nominal best but only tied with 0.5 (margin 0.4): still flagged as kept.
  const tiedBest = core.recommend(stage1([50, 68, 70, 69.6, 45]), 0.4);
  assert.equal(tiedBest.confidence, 'low');
  assert.equal(tiedBest.keptCurrent, true);
  assert.equal(tiedBest.recommendedSens, 0.4);

  // ... but when the current level is clearly behind a tied top pair, recommend the best tested level.
  const far = core.recommend(stage1([69.5, 70, 60, 50, 45]), 0.4);
  assert.equal(far.confidence, 'low');
  assert.equal(far.bestSens, 0.32);
  assert.equal(far.keptCurrent, false);
  assert.equal(far.recommendedSens, 0.32);
  assert.equal(far.interpolated, false, 'low confidence never interpolates');
  assert.ok(far.currentGap >= 1.5);

  // Medium confidence is a real (if small) gap: no sticky keep, interpolation may run.
  const medium = core.recommend(stage1([50, 70, 68.4, 60, 45]), 0.4);
  assert.equal(medium.confidence, 'medium');
  assert.equal(medium.keptCurrent, false);

  // Without a tested current level in the list nothing is kept.
  const noCurrent = core.recommend([{ mult: 0.8, sens: 0.32, total: 70.2 }, { mult: 0.9, sens: 0.36, total: 70 }, { mult: 1.1, sens: 0.44, total: 60 }], 0.4);
  assert.equal(noCurrent.confidence, 'low');
  assert.equal(noCurrent.keptCurrent, false);
  assert.equal(noCurrent.recommendedSens, 0.32);
});

test('taskOptima: per-task peaks only from a clear, interior, concave task profile', () => {
  const aggs = [
    { mult: 0.6, sens: 0.24, total: 50, flick: 55, track: 50 },
    { mult: 0.8, sens: 0.32, total: 60, flick: 70, track: 58 },
    { mult: 1.0, sens: 0.4, total: 70, flick: 74, track: 80 },
    { mult: 1.25, sens: 0.5, total: 80, flick: 90, track: 74 },
    { mult: 1.6, sens: 0.64, total: 66, flick: 82, track: 62 },
  ];
  const p = core.taskOptima(aggs, 0.4);
  assert.ok(p.flick && p.track, JSON.stringify(p));
  assert.ok(p.flick.sens > 0.45 && p.flick.sens < 0.56, 'flick peak near 0.5: ' + p.flick.sens);
  assert.ok(p.track.sens > 0.36 && p.track.sens < 0.45, 'tracking peak near 0.4: ' + p.track.sens);
  // Tracking's own top two within 0.6 points: no tracking peak; flick still has one.
  const noisy = aggs.map((a) => ({ ...a, track: a.track === 74 ? 79.4 : a.track }));
  const q = core.taskOptima(noisy, 0.4);
  assert.equal(q.track, null);
  assert.ok(q.flick);
  // Edge winner: not reported (the peak may be outside the tested range).
  const edge = core.taskOptima(aggs.map((a) => ({ ...a, flick: a.mult === 1.6 ? 99 : a.flick })), 0.4);
  assert.equal(edge.flick, null);
  assert.ok(edge.track);
  // Fewer than 3 levels, missing values or bad input: nothing invented.
  assert.deepEqual(core.taskOptima(aggs.slice(0, 2), 0.4), { flick: null, track: null });
  assert.deepEqual(core.taskOptima([], 0.4), { flick: null, track: null });
  const missing = core.taskOptima(aggs.map((a) => ({ ...a, track: undefined })), 0.4);
  assert.equal(missing.track, null);
  assert.ok(missing.flick);
});

test('saved result sanitizer keeps well-formed records and rejects the rest', () => {
  const saved = {
    v: core.VERSION, at: 1700000000000, currentSens: 0.4, dpi: 800, recommendedSens: 0.412, recommendedMult: 1.03,
    confidence: 'high', margin: 6.25, interpolated: true, keptCurrent: false, applied: false,
    aggregates: [{ mult: 1, sens: 0.4, trials: 2, flick: 64, track: 55, total: 59.95, breakdown: { accuracy: 0.8 } }],
  };
  const clean = core.sanitizeSaved(saved);
  assert.deepEqual(clean, saved);
  assert.equal(core.sanitizeSaved({ ...saved, keptCurrent: true }).keptCurrent, true);
  assert.equal(core.sanitizeSaved({ ...saved, keptCurrent: 'yes' }).keptCurrent, true);
  assert.equal(core.sanitizeSaved({ ...saved, keptCurrent: undefined }).keptCurrent, false);
  assert.equal(core.sanitizeSaved(null), null);
  assert.equal(core.sanitizeSaved({ ...saved, v: 'other' }), null);
  assert.equal(core.sanitizeSaved({ ...saved, recommendedSens: NaN }), null);
  assert.equal(core.sanitizeSaved({ ...saved, dpi: 0 }), null);
  assert.equal(core.sanitizeSaved({ ...saved, aggregates: [] }), null);
  assert.equal(core.sanitizeSaved({ ...saved, aggregates: [{ mult: 'x' }] }), null);
  const loose = core.sanitizeSaved({ ...saved, confidence: 'certain', aggregates: [{ ...saved.aggregates[0], trials: 0, breakdown: 'bad' }, { mult: 1.25, sens: 0.5, flick: 50, track: 40, total: 45.5 }] });
  assert.equal(loose.confidence, 'low');
  assert.equal(loose.aggregates[0].trials, 1);
  assert.equal(loose.aggregates[0].breakdown, null);
  assert.equal(loose.aggregates[1].trials, 1);
});

test('wiring: UI script compiles, main.js injects it, and the lobby Tools menu opens it', () => {
  const root = path.join(__dirname, '..');
  const read = (rel) => fs.readFileSync(path.join(root, rel), 'utf8');
  const ui = read('app/sens-finder.js');
  new vm.Script(ui, { filename: 'sens-finder.js' }); // syntax check without running
  assert.match(ui, /__aimSensFinder/);
  const main = read('app/main.js');
  assert.match(main, /sens-finder-core\.js/);
  assert.match(main, /sens-finder\.js/);
  assert.match(main, /\["SENS FINDER", SENS_FINDER_JS\]/);
  // Loaded after PLAYER TOOLS so window.__aimTools exists when it runs, and before LOBBY BAR.
  const order = ['PLAYER TOOLS', 'SENS FINDER', 'LOBBY BAR'].map((n) => main.indexOf('"' + n + '"'));
  assert.ok(order[0] > 0 && order[0] < order[1] && order[1] < order[2], 'UI_SCRIPTS order ' + order.join(','));
  const lobby = read('app/lobby-bar.js');
  assert.match(lobby, /openSensFinder/);
  const tools = read('app/player-tools.js');
  assert.match(tools, /openSensFinder/);
  assert.match(tools, /window\.__aimSensFinder\?\.open\(\)/);
  assert.match(tools, /setSens/);
});

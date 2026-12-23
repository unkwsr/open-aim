/* sens-finder-v1: the math and scoring behind the Sens Finder (sens-finder.js).
   Pure functions only, no DOM: the calibration is tested in Node (scripts/test-sens-finder.cjs).

   How a calibration works:
   - Stage 1 tries five multiples of the player's current sensitivity (0.6x .. 1.6x), in random order.
   - Every level plays two short tasks with the mouse captured (pointer lock):
       Flick: targets pop up around the crosshair; move onto them and click.
       Tracking: keep the crosshair on a strafing target.
   - Stage 2 re-tests the best level and its neighbours (or the next step out when the best sits at an
     edge) with longer trials, then a parabola through the three top levels points at the best sens.
   - All angles use VALORANT's own yaw: 0.07 degrees per mouse count at sensitivity 1, so the numbers
     are real VALORANT / openVaim sensitivities. */
(function (root, factory) {
  if (typeof module === "object" && module.exports) module.exports = factory();
  else root.AimSensFinderCore = factory();
})(typeof globalThis !== "undefined" ? globalThis : this, function () {
  "use strict";

  const VERSION = "sens-finder-v1";
  const YAW_PER_COUNT = 0.07; // degrees turned per mouse count at sensitivity 1 (player-tools.js, native-link.mjs)
  const MIN_SENS = 0.01, MAX_SENS = 10; // VALORANT's own limits
  const STAGE1_MULTS = [0.6, 0.8, 1.0, 1.25, 1.6];
  const EDGE_STEP = 1.6; // stage 2 steps this much further out when the stage 1 winner is the lowest/highest level
  const FLICK_WEIGHT = 0.55, TRACK_WEIGHT = 0.45;
  const RAD = Math.PI / 180;

  // Flick targets: angular radius and spawn distance (degrees) from the crosshair when they appear.
  // Small targets sit close to the crosshair and test fine control; standard targets test real flicks.
  const TARGETS = {
    standard: { radius: 1.25, min: 8, max: 26 },
    small: { radius: 0.75, min: 2.5, max: 8.5 },
  };
  const TRACK_RADIUS = 1.25;
  const TRACK_YAW_LIMIT = 14;

  // Flick score: a 0.6 s clean flick scores 1 on speed, 2.2 s scores 0.
  const FLICK_FAST_MS = 600, FLICK_SLOW_MS = 2200;

  const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
  const round = (v, digits) => { const m = Math.pow(10, digits); return Math.round(v * m) / m; };
  const round3 = (v) => round(v, 3);
  const mean = (list) => list.length ? list.reduce((a, b) => a + b, 0) / list.length : 0;
  function median(list) {
    if (!list.length) return null;
    const s = list.slice().sort((a, b) => a - b);
    const mid = s.length >> 1;
    return s.length % 2 ? s[mid] : (s[mid - 1] + s[mid]) / 2;
  }

  // ---- angles (degrees) ----
  function wrapYaw(yaw) {
    let y = ((yaw + 180) % 360 + 360) % 360 - 180;
    if (y === -180) y = 180;
    return y;
  }
  const clampPitch = (pitch) => clamp(pitch, -89, 89);
  function angularDistance(yaw1, pitch1, yaw2, pitch2) {
    const p1 = pitch1 * RAD, p2 = pitch2 * RAD;
    const c = Math.sin(p1) * Math.sin(p2) + Math.cos(p1) * Math.cos(p2) * Math.cos((yaw2 - yaw1) * RAD);
    return Math.acos(clamp(c, -1, 1)) / RAD;
  }
  // Target offset from an aim direction in degrees, flat on the tangent plane (yaw, pitch).
  function tangentVector(yaw1, pitch1, yaw2, pitch2) {
    const x = wrapYaw(yaw2 - yaw1) * Math.cos(((pitch1 + pitch2) / 2) * RAD);
    const y = pitch2 - pitch1;
    return { x, y, length: Math.hypot(x, y) };
  }

  // ---- sensitivity numbers ----
  const eDPI = (sens, dpi) => sens * dpi;
  const inches360 = (sens, dpi) => 360 / (sens * YAW_PER_COUNT) / dpi; // mouse counts for a full turn -> inches
  const cm360 = (sens, dpi) => inches360(sens, dpi) * 2.54;
  const formatSens = (v) => (Math.round(v * 1000) / 1000).toFixed(3);
  const formatMult = (m) => (Math.round(m * 100) / 100).toFixed(2) + "\u00d7";

  // ---- random numbers ----
  const rand = (rng, lo, hi) => lo + (hi - lo) * rng();
  function shuffle(list, rng) {
    const out = list.slice();
    for (let i = out.length - 1; i > 0; i--) {
      const j = Math.floor(rng() * (i + 1));
      [out[i], out[j]] = [out[j], out[i]];
    }
    return out;
  }

  // ---- candidates ----
  // Stage 1: five multiples of the current sensitivity, random order (values that round to the same
  // sensitivity, or leave VALORANT's range, are skipped).
  function stageOneCandidates(currentSens, rng = Math.random) {
    const out = [], seen = new Set();
    for (const m of STAGE1_MULTS) {
      const sens = round3(clamp(currentSens * m, MIN_SENS, MAX_SENS));
      if (seen.has(sens)) continue;
      seen.add(sens);
      out.push({ mult: round(sens / currentSens, 4), sens });
    }
    return shuffle(out, rng);
  }

  // Stage 2: the stage 1 winner plus its two neighbours, or the inner neighbour and the next step out
  // when the winner is the lowest/highest level. Returns [] if nothing new can be tested.
  function stageTwoCandidates(currentSens, aggregates, rng = Math.random) {
    const sorted = aggregates.slice().sort((a, b) => a.mult - b.mult);
    if (!sorted.length) return [];
    let bi = 0;
    for (let i = 1; i < sorted.length; i++) if (sorted[i].total > sorted[bi].total) bi = i;
    const mults = [sorted[bi].mult];
    if (bi === 0) {
      if (sorted[1]) mults.push(sorted[1].mult);
      mults.push(sorted[0].mult / EDGE_STEP);
    } else if (bi === sorted.length - 1) {
      mults.push(sorted[bi - 1].mult, sorted[bi].mult * EDGE_STEP);
    } else {
      mults.push(sorted[bi - 1].mult, sorted[bi + 1].mult);
    }
    const out = [], seen = new Set();
    for (const m of mults) {
      const sens = round3(clamp(currentSens * m, MIN_SENS, MAX_SENS));
      if (seen.has(sens)) continue;
      seen.add(sens);
      out.push({ mult: round(sens / currentSens, 4), sens });
    }
    return shuffle(out, rng);
  }

  // ---- flick task ----
  function createFlickTarget(rng, camYaw, camPitch, kind) {
    const k = TARGETS[kind === "small" ? "small" : "standard"];
    const distance = rand(rng, k.min, k.max);
    const bearing = rng() * Math.PI * 2;
    const yaw = wrapYaw(camYaw + Math.cos(bearing) * distance);
    const pitch = clampPitch(camPitch + Math.sin(bearing) * distance * 0.62); // wider than tall, like a screen
    return { kind: kind === "small" ? "small" : "standard", yaw, pitch, radius: k.radius, distance: angularDistance(camYaw, camPitch, yaw, pitch) };
  }
  // About 30% small targets (at least one, never all), shuffled.
  function flickKinds(count, rng = Math.random) {
    const n = Math.max(1, Math.round(count));
    if (n === 1) return ["standard"];
    const small = clamp(Math.round(n * 0.3), 1, n - 1);
    const list = Array.from({ length: n }, (_, i) => (i < small ? "small" : "standard"));
    return shuffle(list, rng);
  }

  // targets: [{ hit, timeMs, shots, firstShotHit, pathDeg, distanceDeg, overshootDeg }]
  //   hit           the target was hit before it timed out
  //   timeMs        spawn -> hit shot (timeouts count as not hit)
  //   shots         clicks while this target was up (misses lower accuracy)
  //   firstShotHit  the first click was a hit
  //   pathDeg       total crosshair travel while the target was up
  //   distanceDeg   straight-line angle from the aim point at spawn to the target centre
  //   overshootDeg  how far the crosshair travelled past the target along the way (0 = never passed it)
  function scoreFlick(targets) {
    const list = Array.isArray(targets) ? targets : [];
    const hits = list.filter((t) => t && t.hit);
    const shots = list.reduce((a, t) => a + Math.max(0, Number(t && t.shots) || 0), 0);
    const accuracy = shots ? hits.length / shots : 0;
    const firstShot = list.length ? hits.filter((t) => t.firstShotHit).length / list.length : 0;
    const med = median(hits.map((t) => t.timeMs));
    const speed = med == null ? 0 : clamp((FLICK_SLOW_MS - med) / (FLICK_SLOW_MS - FLICK_FAST_MS), 0, 1);
    const overshoots = hits.map((t) => clamp((Number(t.overshootDeg) || 0) / Math.max(0.5, Number(t.distanceDeg) || 0), 0, 1));
    const efficiencies = hits.map((t) => clamp((Number(t.distanceDeg) || 0) / Math.max(Number(t.distanceDeg) || 0, Number(t.pathDeg) || 0, 0.001), 0, 1));
    const overshoot = mean(overshoots);
    const efficiency = mean(efficiencies);
    const control = hits.length ? clamp(1 - 0.55 * overshoot - 0.25 * (1 - efficiency), 0, 1) : 0;
    const score = 100 * (0.30 * accuracy + 0.25 * firstShot + 0.25 * speed + 0.20 * control);
    return {
      score, accuracy, firstShot, medianTimeMs: med, overshoot, efficiency, speed, control,
      hits: hits.length, targets: list.length, shots,
    };
  }

  // ---- tracking task ----
  // The target strafes left/right between reversals (like A/D peeking) with a small vertical wobble.
  // keys[] are piecewise-linear yaw positions (degrees relative to the aim point at trial start).
  function createTrackingPattern(rng, durationMs) {
    const dur = Math.max(1500, Math.round(durationMs));
    const startYaw = rand(rng, -4, 4);
    const keys = [{ t: 0, yaw: startYaw }];
    let t = 0, yaw = startYaw, dir = rng() < 0.5 ? -1 : 1;
    while (t < dur) {
      const segDur = rand(rng, 380, 1250);
      const speed = rand(rng, 24, 52); // degrees per second
      let next = yaw + dir * speed * segDur / 1000;
      if (Math.abs(next) > TRACK_YAW_LIMIT - 1) { dir = -dir; next = yaw + dir * speed * segDur / 1000; }
      yaw = clamp(next, -TRACK_YAW_LIMIT, TRACK_YAW_LIMIT);
      t += segDur;
      keys.push({ t, yaw });
      if (rng() < 0.72) dir = -dir; // mostly flips, sometimes continues
    }
    return {
      durationMs: dur, radius: TRACK_RADIUS, keys,
      pitch: {
        base: rand(rng, -2.2, 2.2),
        amp1: rand(rng, 0.7, 2.0), freq1: rand(rng, 0.22, 0.45), phase1: rand(rng, 0, Math.PI * 2),
        amp2: rand(rng, 0.3, 0.9), freq2: rand(rng, 0.5, 0.9), phase2: rand(rng, 0, Math.PI * 2),
      },
    };
  }
  function trackingAt(pattern, tMs) {
    const t = clamp(tMs, 0, pattern.durationMs);
    const keys = pattern.keys;
    let lo = 0, hi = keys.length - 1;
    while (lo + 1 < hi) {
      const mid = (lo + hi) >> 1;
      if (keys[mid].t <= t) lo = mid; else hi = mid;
    }
    const a = keys[lo], b = keys[hi];
    const yaw = b.t === a.t ? a.yaw : a.yaw + (b.yaw - a.yaw) * (t - a.t) / (b.t - a.t);
    const s = t / 1000, p = pattern.pitch;
    const pitch = p.base + p.amp1 * Math.sin(2 * Math.PI * p.freq1 * s + p.phase1) + p.amp2 * Math.sin(2 * Math.PI * p.freq2 * s + p.phase2);
    return { yaw, pitch };
  }
  // frames: angular error (degrees) between crosshair and target centre, one sample per rendered frame.
  function scoreTrack(frames, radiusDeg = TRACK_RADIUS) {
    const list = (Array.isArray(frames) ? frames : []).filter((e) => Number.isFinite(e));
    if (!list.length) return { score: 0, onTarget: 0, meanErrorDeg: 0, meanErrorRel: 0, precision: 0, frames: 0 };
    const radius = radiusDeg > 0 ? radiusDeg : TRACK_RADIUS;
    const onTarget = list.filter((e) => e <= radius).length / list.length;
    const meanErrorDeg = mean(list.map((e) => Math.max(0, e)));
    const meanErrorRel = meanErrorDeg / radius;
    const precision = clamp(1 - meanErrorRel / 2, 0, 1); // 0 error = 1, two radii off on average = 0
    const score = 100 * (0.65 * onTarget + 0.35 * precision);
    return { score, onTarget, meanErrorDeg, meanErrorRel, precision, frames: list.length };
  }

  // ---- combined score and recommendation ----
  const combine = (flickScore, trackScore) => FLICK_WEIGHT * flickScore + TRACK_WEIGHT * trackScore;

  function weightedMean(list, weightOf, valueOf) {
    let sum = 0, wsum = 0;
    for (const item of list) {
      const w = Math.max(1, Number(weightOf(item)) || 1);
      sum += w * valueOf(item);
      wsum += w;
    }
    return wsum ? sum / wsum : 0;
  }

  // rows: completed trials [{ mult, sens, stage, flick: scoreFlick(), track: scoreTrack() }]
  // Repeat trials of one sensitivity are weighted by their flick target count (stage 2's longer
  // trials carry more information than stage 1's); rows without a target count weigh the same.
  function aggregateTrials(rows, currentSens) {
    const groups = new Map();
    for (const r of rows || []) {
      if (!r || !r.flick || !r.track || !(r.sens > 0)) continue;
      const total = combine(r.flick.score, r.track.score);
      let g = groups.get(r.sens);
      if (!g) { g = { sens: r.sens, list: [] }; groups.set(r.sens, g); }
      g.list.push({ r, total });
    }
    const out = [];
    for (const g of groups.values()) {
      const trials = g.list.length;
      const weight = (x) => (x.r.flick.targets > 0 ? x.r.flick.targets : 1);
      const wm = (valueOf) => weightedMean(g.list, weight, valueOf);
      out.push({
        sens: g.sens,
        mult: round(currentSens > 0 ? g.sens / currentSens : g.sens, 4),
        trials,
        flick: wm((x) => x.r.flick.score),
        track: wm((x) => x.r.track.score),
        total: wm((x) => x.total),
        breakdown: {
          accuracy: wm((x) => x.r.flick.accuracy),
          firstShot: wm((x) => x.r.flick.firstShot),
          medianTimeMs: wm((x) => x.r.flick.medianTimeMs == null ? FLICK_SLOW_MS : x.r.flick.medianTimeMs),
          overshoot: wm((x) => x.r.flick.overshoot),
          efficiency: wm((x) => x.r.flick.efficiency),
          onTarget: wm((x) => x.r.track.onTarget),
          meanErrorDeg: wm((x) => x.r.track.meanErrorDeg),
        },
      });
    }
    return out.sort((a, b) => a.mult - b.mult);
  }

  // Exact parabola through three levels (sorted by multiplier) in log2-sensitivity space.
  // Returns the vertex only when the middle level is a true interior maximum (concave, finite).
  function parabolaVertex(p0, p1, p2, key) {
    const x1 = Math.log2(p0.mult), x2 = Math.log2(p1.mult), x3 = Math.log2(p2.mult);
    const y1 = p0[key], y2 = p1[key], y3 = p2[key];
    if (![x1, x2, x3, y1, y2, y3].every(Number.isFinite)) return null;
    const den = (x1 - x2) * (x1 - x3) * (x2 - x3);
    if (Math.abs(den) <= 1e-9) return null;
    const a = (y1 * (x2 - x3) + y2 * (x3 - x1) + y3 * (x1 - x2)) / den;
    const b = (y1 * (x3 * x3 - x2 * x2) + y2 * (x1 * x1 - x3 * x3) + y3 * (x2 * x2 - x1 * x1)) / den;
    if (!(a < -1e-6)) return null; // convex or flat: no interior maximum
    const xv = clamp(-b / (2 * a), x1, x3);
    return { a, b, x: xv, mult: Math.pow(2, xv) };
  }

  const INTERPOLATION_TAKE = 0.7;
  const CONFIDENT_MARGIN = 1.5;

  // aggregates: [{ mult, sens, total }] (any order). currentSens gives the final multiplier.
  // - Best tested level by default.
  // - Medium/high confidence (best beats the runner-up by >= 1.5 points) and an interior winner:
  //   a concave parabola through it and its neighbours estimates where the peak sits; only 70% of
  //   the move toward that vertex is taken (aim scores are noisy) and it never leaves the range.
  // - Low confidence (top two within noise): do no harm. If the player's current sensitivity is
  //   among the tied top (within the same margin of the best), keep it instead of sending them to
  //   a level that only "won" by noise.
  function recommend(aggregates, currentSens) {
    const sorted = (aggregates || []).filter((a) => a && Number.isFinite(a.total) && a.mult > 0 && a.sens > 0).sort((a, b) => a.mult - b.mult);
    if (!sorted.length) return null;
    const base = currentSens > 0 ? currentSens : sorted[0].sens / sorted[0].mult;
    const ranked = sorted.slice().sort((a, b) => b.total - a.total);
    const best = ranked[0], second = ranked[1] || null;
    const margin = second ? best.total - second.total : best.total;
    const confidence = margin >= 4 ? "high" : margin >= CONFIDENT_MARGIN ? "medium" : "low";
    const current = sorted.find((a) => Math.abs(a.sens - base) < 0.0005) || null; // the 1.00x level
    const i = sorted.indexOf(best);
    let recMult = best.mult, interpolated = false, vertexMult = best.mult;
    if (confidence !== "low" && i > 0 && i < sorted.length - 1) {
      const v = parabolaVertex(sorted[i - 1], best, sorted[i + 1], "total");
      if (v) {
        vertexMult = v.mult;
        recMult = clamp(best.mult * Math.pow(vertexMult / best.mult, INTERPOLATION_TAKE), sorted[i - 1].mult, sorted[i + 1].mult);
        // A move smaller than 0.4% is noise: stay on the tested level.
        interpolated = Math.abs(recMult - best.mult) / best.mult > 0.004;
        if (!interpolated) recMult = best.mult;
      }
    }
    let recommendedSens = round3(clamp(base * recMult, MIN_SENS, MAX_SENS));
    if (Math.abs(recommendedSens - best.sens) < 0.0005) { recommendedSens = best.sens; interpolated = false; }
    let keptCurrent = false;
    if (confidence === "low" && current && best.total - current.total < CONFIDENT_MARGIN) {
      keptCurrent = true;
      interpolated = false;
      recommendedSens = current.sens;
    }
    return {
      bestSens: best.sens,
      bestMult: round(best.sens / base, 4),
      recommendedSens,
      recommendedMult: round(recommendedSens / base, 4),
      interpolated,
      keptCurrent,
      vertexMult: round(vertexMult, 4),
      confidence,
      margin: round(margin, 2),
      currentGap: current ? round(best.total - current.total, 2) : null,
      runnerUpSens: second ? second.sens : null,
    };
  }

  // Where each task peaks on its own, for the result screen: the same three-level parabola applied
  // to flick and tracking scores separately. Only reported when that task's own top two levels are
  // clear (>= 1.5 points apart) and its best level is interior, so it never invents a peak.
  function taskOptima(aggregates, currentSens) {
    const out = { flick: null, track: null };
    const sorted = (aggregates || []).filter((a) => a && Number.isFinite(a.total) && a.mult > 0 && a.sens > 0).sort((a, b) => a.mult - b.mult);
    if (sorted.length < 3) return out;
    const base = currentSens > 0 ? currentSens : sorted[0].sens / sorted[0].mult;
    for (const key of ["flick", "track"]) {
      const vals = sorted.map((a) => a[key]);
      if (!vals.every((v) => Number.isFinite(v))) continue;
      let bi = 0;
      for (let i = 1; i < vals.length; i++) if (vals[i] > vals[bi]) bi = i;
      if (bi === 0 || bi === sorted.length - 1) continue; // edge winner: the peak may be outside the tested range
      const second = Math.max(...vals.filter((_, i) => i !== bi));
      if (vals[bi] - second < CONFIDENT_MARGIN) continue;
      const v = parabolaVertex(sorted[bi - 1], sorted[bi], sorted[bi + 1], key);
      if (v) out[key] = { mult: round(v.mult, 4), sens: round3(clamp(base * v.mult, MIN_SENS, MAX_SENS)) };
    }
    return out;
  }

  // Saved result in localStorage ("es-sens-finder-v1"): keep only well-formed fields.
  function sanitizeSaved(raw) {
    if (!raw || typeof raw !== "object" || raw.v !== VERSION) return null;
    const num = (v) => typeof v === "number" && Number.isFinite(v);
    if (!num(raw.currentSens) || raw.currentSens <= 0 || !num(raw.recommendedSens) || raw.recommendedSens <= 0 || !num(raw.dpi) || raw.dpi <= 0) return null;
    if (!Array.isArray(raw.aggregates) || !raw.aggregates.length) return null;
    const aggregates = raw.aggregates.filter((a) => a && num(a.mult) && a.mult > 0 && num(a.sens) && a.sens > 0 && num(a.flick) && num(a.track) && num(a.total))
      .map((a) => ({
        mult: a.mult, sens: a.sens, trials: Math.max(1, Math.round(num(a.trials) ? a.trials : 1)),
        flick: a.flick, track: a.track, total: a.total,
        breakdown: a.breakdown && typeof a.breakdown === "object"
          ? Object.fromEntries(["accuracy", "firstShot", "medianTimeMs", "overshoot", "efficiency", "onTarget", "meanErrorDeg"].filter((k) => num(a.breakdown[k])).map((k) => [k, a.breakdown[k]]))
          : null,
      }));
    if (!aggregates.length) return null;
    return {
      v: VERSION,
      at: num(raw.at) ? raw.at : Date.now(),
      currentSens: raw.currentSens,
      dpi: raw.dpi,
      recommendedSens: raw.recommendedSens,
      recommendedMult: num(raw.recommendedMult) ? raw.recommendedMult : raw.recommendedSens / raw.currentSens,
      confidence: ["high", "medium", "low"].includes(raw.confidence) ? raw.confidence : "low",
      margin: num(raw.margin) ? raw.margin : 0,
      interpolated: !!raw.interpolated,
      keptCurrent: !!raw.keptCurrent,
      applied: !!raw.applied,
      aggregates,
    };
  }

  return {
    VERSION, YAW_PER_COUNT, MIN_SENS, MAX_SENS, STAGE1_MULTS, FLICK_WEIGHT, TRACK_WEIGHT, TARGETS, TRACK_RADIUS, CONFIDENT_MARGIN,
    clamp, round, mean, median, wrapYaw, clampPitch, angularDistance, tangentVector,
    eDPI, inches360, cm360, formatSens, formatMult, shuffle,
    stageOneCandidates, stageTwoCandidates,
    createFlickTarget, flickKinds, scoreFlick,
    createTrackingPattern, trackingAt, scoreTrack,
    combine, aggregateTrials, recommend, taskOptima, sanitizeSaved,
  };
});

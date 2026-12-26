import { AimRound, type AimTarget } from "@vaim-coach/contracts";
import { afterEach, describe, expect, it } from "vitest";
import { buildAimProfile, buildBias, dirOf, summarize } from "../src/db/aim-profile.js";
import { compactRound, expandRound, KEEP_DETAILED, MAX_ROUNDS } from "../src/db/aim-retention.js";
import { CoachDb } from "../src/db/database.js";
import { tempPaths } from "./t5-helpers.js";

// Synthetic v2 rounds, made up inline (no fixtures in git). Deterministic pseudo-random values per (round, target).
const DAY = 24 * 60 * 60 * 1000;
const NOW = 1_766_000_000_000;
const rnd = (a: number, b: number) => { const x = Math.sin(a * 12.9898 + b * 78.233) * 43758.5453; return x - Math.floor(x); };
function v2target(i: number, j: number): AimTarget {
  const r = (k: number) => rnd(i * 97 + j, k);
  const dir = Math.floor(r(1) * 360);
  return {
    spawnAngleDeg: 5 + r(2) * 30, reactionMs: 200 + r(3) * 100, firstHitMs: 350 + r(4) * 200, killMs: 500 + r(5) * 300,
    // flicks to the left overshoot more than the rest
    stop: r(6) < (dirOf(dir) === "left" ? 0.6 : 0.25) ? "over" : r(6) < 0.8 ? "on" : "under",
    stopErrDeg: r(7) * 2, straightness: 0.7 + r(8) * 0.3, shots: 2, hits: 1, missErrDeg: r(9) * 2, onTarget: null,
    flickDirDeg: dir, distanceM: 5 + r(10) * 20, movingWhenSeen: r(11) < 0.3, peakSpeedDps: 250 + r(12) * 200,
    onTargetMs: 250 + r(13) * 150, settleMs: 350 + r(14) * 250, corrections: Math.floor(r(15) * 3),
    missYawDeg: 0.3 + (r(16) - 0.5), missPitchDeg: 0.2 + (r(17) - 0.5), headHits: r(18) < 0.5 ? 1 : 0, rushedShots: r(19) < 0.2 ? 1 : 0,
  };
}
const v2round = (i: number, at: number, targets = 40): AimRound => AimRound.parse({
  code: "0123456789abcdef", name: "Gridshot", type: "basic", at, durationMs: 60_000, source: "native",
  score: 1000 + i, shots: 80, hits: 60, headshots: 20, kills: 40, accuracy: 0.75, firstShotHitRate: 0.62, avgKillMs: 600,
  overshootRatio: 0.3, undershootRatio: 0.1, movingShotRatio: 0.05, trackingOnTarget: null, trackingHead: null,
  trackingLagMs: 30 + (i % 7), trackingReacquireMs: 220, accuracyHalves: [0.78, 0.7],
  targets: Array.from({ length: targets }, (_, j) => v2target(i, j)),
});

describe("aim storage: compact form", () => {
  it("drops null keys, quantizes target values, and reads back as the same contract round", () => {
    const r = v2round(1, NOW);
    const text = compactRound(r);
    expect(text).not.toContain(":null"); // no null keys (positional targets keep null placeholders)
    const back = expandRound(JSON.parse(text));
    expect(back.targets[0]?.onTarget).toBeNull(); // required key put back
    expect(back.targets[0]).not.toHaveProperty("nonexistent");
    expect(expandRound({ ...JSON.parse(text), targets: [{ shots: 1, hits: 0, stop: null }] }).targets[0]).toMatchObject({ shots: 1, reactionMs: null }); // pre-v3 object targets
    expect(back.targets[0]?.reactionMs).toBe(Math.round((r.targets[0]?.reactionMs ?? 0) * 10) / 10);
    expect(back.targets[0]?.straightness).toBe(Math.round((r.targets[0]?.straightness ?? 0) * 100) / 100);
    expect(back).toMatchObject({ trackingLagMs: r.trackingLagMs, accuracyHalves: [0.78, 0.7] });
    expect(expandRound(JSON.parse(compactRound(back)))).toEqual(back); // stable
  });
});

describe("aim storage: rollup and caps", () => {
  let t: ReturnType<typeof tempPaths>;
  afterEach(() => t.cleanup());

  it("1,000 detailed rounds end up within the caps; the profile is the same before and after the rollup", { timeout: 60_000 }, async () => {
    t = tempPaths();
    // Clock: newest round now; the oldest 200 are past 90 days.
    const db = await CoachDb.open(t.paths.db, { now: () => NOW });
    try {
      const rounds = Array.from({ length: 1000 }, (_, i) => v2round(i, i < 200 ? NOW - 120 * DAY + i * 60_000 : NOW - (1000 - i) * 60 * 60_000));
      for (let i = 0; i < rounds.length; i += 250) await db.insertAimRounds(rounds.slice(i, i + 250)); // runs retention too
      // Reference: the same rounds as stored (compact), all still detailed.
      const stored = rounds.map((r) => expandRound(JSON.parse(compactRound(r))));
      const s1 = await db.aimStorage();
      expect(s1.rounds).toBe(1000);
      expect(s1.detailed).toBeLessThanOrEqual(KEEP_DETAILED);
      await db.pruneAimRounds();
      const s = await db.aimStorage();
      expect(s.detailed).toBe(KEEP_DETAILED); // the 200 old ones and the 300 beyond the newest 500 are rolled up
      expect(s.rounds).toBeLessThanOrEqual(MAX_ROUNDS);
      const listed = await db.listAimProfileRounds(1000);
      expect(listed.filter((x) => x.round.targets.length === 0 && x.summary !== null)).toHaveLength(500);

      // identical profile with rolled-up rounds in the window
      const all = await db.listAimProfileRounds(1000);
      for (const n of [300, 600, 1000]) expect(buildAimProfile(all, n)).toEqual(buildAimProfile(stored, n));
      expect(buildAimProfile(all, 1000).bias?.line).toMatch(/^Your misses land right and high; flicks to the left overshoot most \(\d+%\)$/);

      // Bytes: a detailed round with 40 v2 targets vs a rolled-up one (round + summary JSON).
      const detailedBytes = compactRound(rounds[999] as AimRound).length;
      const rawBytes = JSON.stringify(rounds[999]).length;
      const rolled = listed[0];
      const rolledBytes = compactRound(rolled?.round as AimRound).length + JSON.stringify(rolled?.summary).length;
      // Measured: 22.4 KB as received → 4.3 KB compact; 0.57 KB rolled up (round + summary). 1,000 rounds ≈ 2.4 MB of JSON.
      expect(detailedBytes).toBeLessThan(rawBytes * 0.25);
      expect(rolledBytes).toBeLessThan(700);
      expect(s.bytes).toBeLessThan(KEEP_DETAILED * 5_000 + 500 * 700);

      // hard cap: oldest deleted first
      expect(await db.pruneAimRounds({ keepDetailed: 500, maxAgeMs: 90 * DAY, maxRounds: 600 })).toEqual({ rolledUp: 0, deleted: 400 });
      const left = await db.listAimRounds(10_000);
      expect(left).toHaveLength(600);
      expect(left[0]?.at).toBe(rounds[400]?.at);
    } finally {
      db.close();
    }
  });
});

describe("bias", () => {
  it("is null below the minimum sample and says where misses land and which direction overshoots", () => {
    expect(buildBias([summarize(v2round(0, NOW, 10))])).toBeNull();
    const b = buildBias([0, 1, 2].map((i) => summarize(v2round(i, NOW + i))));
    expect(b?.missYawDeg).toBeGreaterThan(0.1);
    expect(b?.missPitchDeg).toBeGreaterThan(0.1);
    expect(b?.line).toMatch(/^Your misses land right and high; flicks to the left overshoot most/);
    const centred = buildBias([0, 1, 2].map((i) => summarize({ ...v2round(i, NOW + i), targets: v2round(i, NOW).targets.map((x) => ({ ...x, missYawDeg: 0, missPitchDeg: 0, flickDirDeg: null })) })));
    expect(centred).toMatchObject({ missYawDeg: 0, missPitchDeg: 0, overshootByDir: { left: null, right: null, up: null, down: null }, line: "Your misses land centred" });
  });
});

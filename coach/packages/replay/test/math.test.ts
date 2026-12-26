import { DEFAULT_CONFIG, type Engagement, type MetricValues } from "@vaim-coach/contracts";
import { describe, expect, it } from "vitest";
import { aimError, angleBetween, signedPitch, wrapDeg } from "../src/geometry.js";
import { computeBaseline, pickTop, scoreEngagement, type ScoredEngagement } from "../src/scoring.js";
import { mad, median } from "../src/stats.js";

const NULLS: MetricValues = {
  xhair_yaw_err: null, xhair_pitch_err: null, flick_err: null, overshoot: null,
  t_first_shot: null, t_first_dmg: null, moving_shot_share: null, off_head_share: null, settle_ms: null,
};
function eng(i: number, metrics: Partial<MetricValues>, outcome: Engagement["outcome"] = "lost", round = 1): Engagement {
  return {
    id: `e${i}`, matchId: "m", round, enemyGuid: "1", enemyAgent: null, weapon: null,
    firstSightMs: i, firstShotMs: null, firstDmgMs: null, endMs: i, replayMs: i,
    metrics: { ...NULLS, ...metrics }, firstBullet: "miss", outcome,
  };
}

describe("geometry signs", () => {
  const eye = { x: 0, y: 0, z: 0 };
  it("target to the right (+Y) → yaw_err > 0 = crosshair LEFT", () => {
    expect(aimError(eye, 0, 0, { x: 100, y: 10, z: 0 }).yaw).toBeGreaterThan(0);
    expect(aimError(eye, 0, 0, { x: 100, y: -10, z: 0 }).yaw).toBeLessThan(0);
  });
  it("target above → pitch_err > 0 = crosshair LOW; vrfkit pitch > 180 looks down", () => {
    expect(aimError(eye, 0, 0, { x: 100, y: 0, z: 10 }).pitch).toBeGreaterThan(0);
    expect(signedPitch(350)).toBe(-10);
    // looking 10° down at a level target → crosshair low
    expect(aimError(eye, 0, 350, { x: 100, y: 0, z: 0 }).pitch).toBeCloseTo(10, 6);
  });
  it("wraps across 0/360", () => {
    expect(wrapDeg(350 - 10)).toBe(-20);
    expect(wrapDeg(190)).toBe(-170);
    expect(aimError(eye, 355, 0, { x: 100, y: 100 * Math.tan((5 * Math.PI) / 180), z: 0 }).yaw).toBeCloseTo(10, 6);
    expect(angleBetween(359, 0, 1, 0)).toBeCloseTo(2, 6);
  });
});

describe("stats", () => {
  it("median and MAD", () => {
    expect(median([3, 1, 2])).toBe(2);
    expect(median([4, 1, 2, 3])).toBe(2.5);
    expect(median([])).toBeNull();
    expect(mad([1, 1, 2, 2, 4, 6, 9])).toBe(1);
  });
});

describe("baseline", () => {
  it("is provisional below minSamples and uses config thresholds", () => {
    const b = computeBaseline([eng(1, { flick_err: 9 })], DEFAULT_CONFIG, 5);
    const f = b.metrics.find((m) => m.metric === "flick_err");
    expect(f).toMatchObject({ provisional: true, n: 1, ...DEFAULT_CONFIG.thresholds.provisional.flick_err });
    expect(b.updatedAt).toBe(5);
  });
  it("uses median/MAD of |x| over the last `window` engagements", () => {
    const hist = Array.from({ length: 250 }, (_, i) => eng(i, { xhair_yaw_err: i < 50 ? 1000 : (i % 2 ? -2 : 4) }));
    const b = computeBaseline(hist, DEFAULT_CONFIG, 0);
    const y = b.metrics.find((m) => m.metric === "xhair_yaw_err");
    expect(y).toMatchObject({ provisional: false, n: 200, median: 3, mad: 1 });
  });
});

describe("scoring + top 3", () => {
  const hist = Array.from({ length: 60 }, (_, i) =>
    eng(i, { xhair_yaw_err: i % 2 ? 3 : 5, flick_err: i % 2 ? 1 : 3, t_first_shot: i % 2 ? 300 : 400 }),
  );
  const base = computeBaseline(hist, DEFAULT_CONFIG, 0);
  // yaw: median 4, MAD 1 → z = (|x| − 4) / 1.4826
  it("z, outcome weight and dominant", () => {
    const s = scoreEngagement(eng(1, { xhair_yaw_err: -7.0, flick_err: 2 }), base, DEFAULT_CONFIG);
    expect(s.z.xhair_yaw_err).toBeCloseTo(3 / 1.4826, 6);
    expect(s.dominant).toBe("xhair_yaw_err");
    expect(s.score).toBeCloseTo(1.0 * (3 / 1.4826), 6);
    const won = scoreEngagement(eng(1, { xhair_yaw_err: -7.0 }, "won"), base, DEFAULT_CONFIG);
    expect(won.score).toBeCloseTo(0.3 * (3 / 1.4826), 6);
  });
  it("picks 3 different dominant metrics, then fills by score, ties to the earlier round", () => {
    const S = (id: number, dominant: ScoredEngagement["dominant"], score: number, round = 1): ScoredEngagement => ({
      engagement: eng(id, {}, "lost", round), dominant, score, z: { ...NULLS },
    });
    const top = pickTop([S(1, "flick_err", 9), S(2, "flick_err", 8), S(3, "overshoot", 2), S(4, "t_first_shot", 1)]);
    expect(top.map((t) => t.engagement.id)).toEqual(["e1", "e3", "e4"]);
    const fill = pickTop([S(1, "flick_err", 9), S(2, "flick_err", 8), S(3, "overshoot", 2), S(5, "flick_err", 0)]);
    expect(fill.map((t) => t.engagement.id)).toEqual(["e1", "e2", "e3"]);
    const tie = pickTop([S(7, "flick_err", 5, 4), S(8, "overshoot", 5, 2)], 1);
    expect(tie[0]?.engagement.id).toBe("e8");
  });
});

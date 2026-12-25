import { AimProfile, AimRound, BRIDGE_PROTOCOL, type AimTarget } from "@vaim-coach/contracts";
import { afterEach, describe, expect, it } from "vitest";
import { startCoachData, Operations, type CoachData } from "../src/api/index.js";
import { nullLogger } from "../src/api/log.js";
import { CoachController } from "../src/app/controller.js";
import { biasParams, buildAimProfile, metricLine } from "../src/db/aim-profile.js";
import { checkGenerated, generateDrill, TemplateParams } from "@vaim-coach/drills";
import { CoachDb } from "../src/db/database.js";
import { fakeServices, tempPaths } from "./t5-helpers.js";

// Synthetic rounds, made up inline (no fixtures in git).
const target = (o: Partial<AimTarget> = {}): AimTarget => ({
  spawnAngleDeg: 15, reactionMs: 250, firstHitMs: 400, killMs: 600, stop: "on", stopErrDeg: 0.3, straightness: 0.9,
  shots: 2, hits: 1, missErrDeg: 0.8, onTarget: null, ...o,
});
function round(i: number, o: Partial<AimRound> = {}): AimRound {
  return AimRound.parse({
    code: "0123456789abcdef", name: "Gridshot", type: "basic", at: 1_766_000_000_000 + i * 60_000, durationMs: 60_000, source: "native",
    score: 1000, shots: 80, hits: 60, headshots: 20, kills: 50, accuracy: 0.75, firstShotHitRate: 0.62, avgKillMs: 600,
    overshootRatio: 0.3, undershootRatio: 0.1, movingShotRatio: 0.05, trackingOnTarget: null, trackingHead: null, targets: [target()], ...o,
  });
}

describe("buildAimProfile (pure)", () => {
  it("compares the recent half with the half before, with plain lines", () => {
    const rounds = [
      ...[0, 1, 2, 3].map((i) => round(i, { targets: [target({ reactionMs: 262 })], overshootRatio: 0.55 })),
      ...[4, 5, 6, 7].map((i) => round(i, { targets: [target({ reactionMs: 245 })], overshootRatio: 0.62 })),
    ];
    const p = buildAimProfile(rounds.reverse(), 50); // order does not matter
    expect(AimProfile.parse(p)).toEqual(p);
    expect(p).toMatchObject({ rounds: 8, detailed: 8, firstAt: rounds.at(-1)?.at, lastAt: rounds[0]?.at, drills: [{ code: "0123456789abcdef", rounds: 8 }] });
    const reaction = p.metrics.find((m) => m.metric === "reaction_ms");
    expect(reaction).toMatchObject({ value: 245, previous: 262, n: 8, trend: "better", line: "You react in 245 ms (was 262 ms)" });
    const over = p.metrics.find((m) => m.metric === "overshoot_share");
    expect(over).toMatchObject({ trend: "worse", line: "62% of your flicks stop past the target (was 55%)" });
    // overshoot is far past its reference → the top weakness, trained with micro flicks
    expect(p.weaknesses[0]).toMatchObject({ metric: "overshoot_share", template: "micro_flick" });
    expect(p.weaknesses[0]?.line).toContain("aim for under 35%");
    expect(buildAimProfile(rounds, 50)).toEqual(p); // deterministic
  });

  it("dead band: small changes are 'same'; few rounds have no trend and no weakness", () => {
    const steady = [0, 1, 2, 3].map((i) => round(i, { accuracy: i < 2 ? 0.75 : 0.76 }));
    expect(buildAimProfile(steady).metrics.find((m) => m.metric === "accuracy")?.trend).toBe("same");
    const few = buildAimProfile([round(0, { trackingOnTarget: 0.2 }), round(1, { trackingOnTarget: 0.2 })]);
    expect(few.metrics.find((m) => m.metric === "tracking_on_target")).toMatchObject({ previous: null, trend: null, n: 2 });
    expect(few.weaknesses).toEqual([]);
  });

  it("maps each weakness to its drill template and keeps at most 3", () => {
    const bad = [0, 1, 2, 3, 4, 5].map((i) =>
      round(i, { source: "record", targets: [], movingShotRatio: 0.5, trackingOnTarget: 0.2, firstShotHitRate: 0.2, avgKillMs: 1500, accuracy: 0.3 }),
    );
    const p = buildAimProfile(bad);
    expect(p.detailed).toBe(0);
    expect(p.weaknesses).toHaveLength(3);
    expect(p.weaknesses.map((w) => [w.metric, w.template])).toEqual([
      ["moving_shot_share", "counter_strafe"],
      ["kill_ms", "calibration_flicks"],
      ["first_shot_hit_rate", "micro_flick"],
    ]);
    expect(p.metrics.some((m) => m.metric === "reaction_ms")).toBe(false); // not measured without targets
    expect(buildAimProfile(bad.map((r) => ({ ...r, movingShotRatio: null, avgKillMs: null, firstShotHitRate: null, accuracy: null }))).weaknesses[0])
      .toMatchObject({ metric: "tracking_on_target", template: "tracking" });
  });

  it("v2 metrics: plain lines, direction of better, signed lag by size, fatigue only when large", () => {
    const v2 = (i: number, o: Partial<AimTarget>, r: Partial<AimRound> = {}) => round(i, { targets: [target(o)], ...r });
    const rounds = [
      ...[0, 1].map((i) => v2(i, { peakSpeedDps: 300, settleMs: 500, onTargetMs: 280, corrections: 2, rushedShots: 1 }, { trackingLagMs: -60, trackingReacquireMs: 300, accuracyHalves: [0.8, 0.76] })),
      ...[2, 3].map((i) => v2(i, { peakSpeedDps: 380, settleMs: 520, onTargetMs: 270, corrections: 1, rushedShots: 0 }, { trackingLagMs: 45, trackingReacquireMs: 240, accuracyHalves: [0.8, 0.78] })),
    ];
    const p = buildAimProfile(rounds);
    const m = (name: string) => p.metrics.find((x) => x.metric === name);
    expect(m("flick_speed")).toMatchObject({ value: 380, trend: "better", line: "Your flicks peak at 380°/s (was 300°/s)" });
    expect(m("tracking_lag_ms")).toMatchObject({ value: 45, trend: "better", line: "Your crosshair runs 45 ms behind a moving target (was 60 ms ahead)" });
    expect(m("settle_ms")?.line).toBe("Your crosshair is steady on a target after 520 ms (was 500 ms)");
    expect(m("corrections")).toMatchObject({ value: 1, trend: "better", line: "You make 1.0 small corrections per target (was 2.0)" });
    expect(m("rushed_shot_share")?.line).toBe("0% of your shots are fired before your crosshair is steady (was 50%)");
    expect(m("on_target_ms")?.line).toBe("You get your crosshair on a target in 270 ms (was 280 ms)");
    expect(m("tracking_reacquire_ms")?.line).toBe("You are back on a target 240 ms after it changes direction (was 300 ms)");
    expect(m("fatigue_drop")).toMatchObject({ value: 0.02, line: "Your accuracy drops 2% in the second half of a round (was 4%)" });
    // settle 520 ms vs 400 ms → micro_flick; a small fatigue drop is never a weakness
    expect(p.weaknesses.find((w) => w.metric === "settle_ms")).toMatchObject({ template: "micro_flick", line: expect.stringContaining("aim for under 400 ms") });
    expect(p.weaknesses.some((w) => w.metric === "fatigue_drop")).toBe(false);

    const tired = buildAimProfile([0, 1, 2, 3].map((i) => round(i, { accuracyHalves: [0.8, 0.6], overshootRatio: 0.1 })));
    expect(tired.weaknesses[0]).toMatchObject({ metric: "fatigue_drop", template: "hold_swing", line: "Your accuracy drops 20% in the second half of a round (was 20%); take short breaks and keep playlists short" });
    const lagging = buildAimProfile([0, 1, 2].map((i) => round(i, { trackingLagMs: -90 })));
    expect(lagging.weaknesses.find((w) => w.metric === "tracking_lag_ms")).toMatchObject({ template: "tracking", line: expect.stringContaining("90 ms ahead") });
    const slow = buildAimProfile([0, 1, 2].map((i) => round(i, { targets: [target({ peakSpeedDps: 200, onTargetMs: 450 })] })));
    expect(slow.weaknesses.map((w) => [w.metric, w.template])).toEqual(expect.arrayContaining([["flick_speed", "calibration_flicks"], ["on_target_ms", "calibration_flicks"]]));
  });

  it("weakness params aim the drill at the weak flicks: direction, size band, distance, severity", () => {
    // Flicks to the left overshoot at 20-30°, 15 m; other directions stop on target.
    const flicks = (i: number) => round(i, {
      overshootRatio: null,
      targets: [
        ...[20, 22, 25, 28, 30].map((a) => target({ flickDirDeg: 180, spawnAngleDeg: a, stop: "over", distanceM: 15 })),
        ...[0, 90, 270].flatMap((d) => [8, 12].map((a) => target({ flickDirDeg: d, spawnAngleDeg: a, stop: "on", distanceM: 10 }))),
      ],
    });
    const p = buildAimProfile([0, 1, 2, 3].map(flicks));
    const w = p.weaknesses.find((x) => x.metric === "overshoot_share");
    expect(w?.template).toBe("micro_flick");
    expect(w?.params).toMatchObject({ flickDir: "left", flickMinDeg: 22, flickMaxDeg: 28, distanceM: 15 });
    expect(w?.params?.severity).toBeGreaterThan(0);
    expect(w?.params?.severity).toBeLessThanOrEqual(1);
    // The params are valid create_drill input and give a drill with targets on the left.
    const drill = generateDrill("micro_flick", TemplateParams.parse(w?.params), new Date(0));
    expect(checkGenerated(drill).ok).toBe(true);
    expect(JSON.parse(String(drill.scene.doc)).spawners[0].position.x).toBeLessThan(0);
    expect(buildAimProfile([0, 1, 2, 3].map(flicks))).toEqual(p); // deterministic
  });

  it("no clear weak side → mixed; tracking and reaction weaknesses get their own params", () => {
    const even = (i: number) => round(i, {
      overshootRatio: null, trackingOnTarget: 0.2,
      targets: [0, 90, 180, 270].flatMap((d) => [1, 2, 3].map(() => target({ flickDirDeg: d, stop: "over", reactionMs: 400, distanceM: 20 }))),
    });
    const p = buildAimProfile([0, 1, 2, 3].map(even));
    expect(p.weaknesses.find((x) => x.metric === "overshoot_share")?.params?.flickDir).toBe("mixed");
    expect(p.weaknesses.find((x) => x.metric === "tracking_on_target")?.params).toMatchObject({ strafeChanges: "stopgo" });
    expect(p.weaknesses.find((x) => x.metric === "reaction_ms")?.params).toMatchObject({ distanceM: 20 });
    for (const w of p.weaknesses) expect(TemplateParams.safeParse(w.params).success).toBe(true);
    const lag = buildAimProfile([0, 1, 2, 3].map((i) => round(i, { targets: [], source: "record", trackingReacquireMs: 900 })));
    expect(lag.weaknesses[0]).toMatchObject({ metric: "tracking_reacquire_ms", template: "tracking", params: { strafeChanges: "erratic" } });
  });

  it("miss bias converts aim telemetry signs (+ = right / above) to drill signs (+ = left / low)", () => {
    const bias = { missYawDeg: 1.5, missPitchDeg: -0.8, overshootByDir: { left: null, right: null, up: null, down: null }, line: "x" };
    expect(biasParams(bias)).toEqual({ yawBiasDeg: -1.5, pitchBiasDeg: 0.8 });
    // Crosshair right of the target → drill says "you sat right" and leans the lane left.
    expect(generateDrill("pre_aim_map", biasParams(bias), new Date(0)).item.description).toContain("1.5° right");
    expect(biasParams({ ...bias, missYawDeg: 0.05, missPitchDeg: null })).toEqual({});
  });

  it("only the newest N rounds count; empty history is an empty profile", () => {
    const rounds = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9].map((i) => round(i));
    expect(buildAimProfile(rounds, 5)).toMatchObject({ rounds: 5, firstAt: rounds[5]?.at });
    expect(buildAimProfile([])).toEqual({ rounds: 0, detailed: 0, firstAt: null, lastAt: null, drills: [], metrics: [], weaknesses: [], bias: null });
    expect(metricLine("miss_err_deg", 1.42, null)).toBe("Your misses land 1.4° off the target");
  });
});

describe("aim rounds: DB, get_aim_profile, controller", () => {
  let t: ReturnType<typeof tempPaths>;
  let coach: CoachData | null = null;
  afterEach(async () => { await coach?.stop(); coach = null; t.cleanup(); });

  it("stores rounds idempotently; native replaces record, never the other way round", async () => {
    t = tempPaths();
    const db = await CoachDb.open(t.paths.db);
    try {
      expect(await db.lastAimRoundAt()).toBe(0);
      expect(await db.insertAimRounds([round(0, { source: "record", targets: [] }), round(1)])).toBe(2);
      expect(await db.insertAimRounds([round(0, { source: "record", targets: [] })])).toBe(0);
      expect(await db.insertAimRounds([round(0)])).toBe(1); // upgrade to native
      expect(await db.insertAimRounds([round(1, { source: "record", targets: [] })])).toBe(0);
      const list = await db.listAimRounds(10);
      expect(list.map((r) => [r.at, r.source])).toEqual([[round(0).at, "native"], [round(1).at, "native"]]);
      expect(await db.listAimRounds(1)).toEqual([round(1)]);
      expect(await db.lastAimRoundAt()).toBe(round(1).at);
    } finally {
      db.close();
    }
  });

  it("answers get_aim_profile from the DB (also read-only, as the MCP offline path)", async () => {
    t = tempPaths();
    coach = await startCoachData({ services: fakeServices().services, paths: t.paths, log: nullLogger });
    await coach.db.insertAimRounds([0, 1, 2, 3, 4, 5].map((i) => round(i, { overshootRatio: 0.7 })));
    const p = await coach.ops.call("get_aim_profile", {});
    expect(p).toMatchObject({ rounds: 6, weaknesses: [{ metric: "overshoot_share", template: "micro_flick" }] });
    expect((await coach.ops.call("get_aim_profile", { rounds: 5 })).rounds).toBe(5);
    await expect(coach.ops.call("get_aim_profile", { rounds: 1 })).rejects.toThrow();
    await coach.stop(); coach = null;
    const ro = await CoachDb.open(t.paths.db, { readOnly: true });
    try {
      expect((await new Operations(ro, fakeServices().services, t.paths, nullLogger).call("get_aim_profile", {})).rounds).toBe(6);
    } finally {
      ro.close();
    }
  });

  it("controller stores aimRound and asks the page once per load for the rounds it lacks", async () => {
    t = tempPaths();
    coach = await startCoachData({ services: fakeServices().services, paths: t.paths, log: nullLogger });
    await coach.db.insertAimRounds([round(3)]);
    const posted: unknown[] = [];
    const log = { info: () => undefined, warn: () => undefined, error: () => undefined };
    const c = new CoachController({
      channel: { attached: () => false, features: () => ({}), post: async (b: unknown) => (posted.push(b), 1), request: async () => { throw new Error("no"); }, onMessage: () => () => undefined },
      data: coach, services: {} as never, viewer: { close: () => undefined } as never, log,
    } as unknown as ConstructorParameters<typeof CoachController>[0]);
    const env = { v: BRIDGE_PROTOCOL, id: "p1" } as const;
    const features = { ...env, type: "features" as const, features: { roundHistory: { ok: true, detail: "" }, aimTelemetry: { ok: true, detail: "" } } };
    await c.handle(features);
    await c.handle(features);
    expect(posted).toEqual([{ type: "requestResults", since: round(3).at }]);
    await c.handle({ ...env, type: "hello", adapterVersion: "x", openVaimVersion: null, url: "http://localhost:8000/" });
    await c.handle(features);
    expect(posted).toHaveLength(2);
    await c.handle({ ...env, type: "aimRound", round: round(4) });
    expect((await coach.db.listAimRounds(10)).map((r) => r.at)).toEqual([round(3).at, round(4).at]);
  });
});

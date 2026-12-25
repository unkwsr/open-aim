// @vitest-environment happy-dom
// @vitest-environment-options { "url": "http://localhost:8000/aim" }
/* eslint-disable @typescript-eslint/no-non-null-assertion -- test lookups on a known input */
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { AimRound, BRIDGE_PROTOCOL, CoachToPage, PageToCoach } from "@vaim-coach/contracts";
import { aimTelemetry, listAimRounds, onAimRound, TELEMETRY_EVENT, toAimRound, toTelemetry, WAIT_MS } from "../src/hooks/aim-telemetry.js";
import { RESULT_EVENT, RUNS_KEY } from "../src/hooks/round-history.js";
import { createRuntime } from "../src/runtime.js";
import { installGame } from "./fixtures/game.js";

// A made-up round record in the shape the game builds (accuracy, firstShotHitRate, overshootRatio in percent; avgKillTime in ms).
const record = (over: Record<string, unknown> = {}) => ({
  id: "1766200000000-abc123", createdAt: 1766200000000, shareCode: "0123456789abcdef", sceneHash: "a1b2c3d4e5f60718",
  name: "Gridshot", type: "basic", mapId: null, end: "time", seconds: 60, score: 52000, accuracy: 74.5, avgKillTime: 640,
  firstShotHitRate: 58, overshootRatio: 40, damage: 0, killed: 50, total: null, headshots: 20, shots: 80, ...over,
});
const target = (over: Record<string, unknown> = {}) => ({
  spawnAngleDeg: 12, reactionMs: 240, firstHitMs: 420, killMs: 610, stop: "over", stopErrDeg: 1.2, straightness: 0.9,
  shots: 2, hits: 1, missErrDeg: 0.8, onTarget: null, ...over,
});
const telemetry = (over: Record<string, unknown> = {}) => ({
  v: 1, shareCode: "0123456789abcdef", at: 1766200000000, durationMs: 60000, shots: 80, hits: 60, headshots: 20, kills: 50,
  movingShotRatio: 0.1, trackingOnTarget: null, trackingHead: null, targets: [target(), target({ stop: "under" }), target({ stop: null })], ...over,
});
const fire = (type: string, detail: unknown) => window.dispatchEvent(new CustomEvent(type, { detail }));

beforeEach(() => { installGame(); });
afterEach(() => { vi.useRealTimers(); });

describe("aim telemetry: shapes", () => {
  it("turns a record into a contract AimRound (percent → share, 0 ms kill time → null)", () => {
    const r = AimRound.parse(toAimRound(record()));
    expect(r).toMatchObject({ code: "0123456789abcdef", at: 1766200000000, source: "record", type: "basic", accuracy: 0.745, firstShotHitRate: 0.58, overshootRatio: 0.4, avgKillMs: 640, kills: 50, headshots: 20, shots: 80, durationMs: 60000, targets: [] });
    expect(toAimRound(record({ avgKillTime: 0, shots: 0 }))).toMatchObject({ avgKillMs: null, firstShotHitRate: null, overshootRatio: null });
    expect(toAimRound(record({ id: "legacy-x" }))).toBeNull();
    expect(toAimRound({ id: "bad" })).toBeNull();
  });

  it("checks telemetry by hand: wrong version or shape → null, bad targets dropped, out-of-range values → null", () => {
    expect(toTelemetry({ ...telemetry(), v: 3 })).toBeNull();
    expect(toTelemetry({ ...telemetry(), shareCode: 5 })).toBeNull();
    const t = toTelemetry(telemetry({ movingShotRatio: 4, targets: [target(), target({ stop: "sideways" }), target({ shots: -1 }), "x", target({ straightness: 2 })] }))!;
    expect(t.movingShotRatio).toBeNull();
    expect(t.targets).toHaveLength(2);
    expect(t.targets[1]?.straightness).toBeNull();
    const merged = AimRound.parse(toAimRound(record(), toTelemetry(telemetry())));
    expect(merged).toMatchObject({ source: "native", hits: 60, movingShotRatio: 0.1, undershootRatio: 0.5 });
    expect(merged.targets).toHaveLength(3);
    expect(merged.targets[0]).not.toHaveProperty("flickDirDeg"); // v1 targets stay v1
  });

  it("passes the v2 detail through, checked: signed misses and lag kept, out-of-range values → null", () => {
    const v2 = target({
      flickDirDeg: 180, distanceM: 12.5, movingWhenSeen: true, peakSpeedDps: 420, onTargetMs: 210, settleMs: 330, corrections: 2,
      missYawDeg: -0.6, missPitchDeg: 0.3, headHits: 1, rushedShots: 0,
    });
    const t = toTelemetry(telemetry({
      v: 2, trackingLagMs: -35, trackingReacquireMs: 180, accuracyHalves: [0.8, 0.7],
      targets: [v2, target({ flickDirDeg: 400, corrections: 1.5, movingWhenSeen: "yes", settleMs: -1, missYawDeg: "x" })],
    }))!;
    const r = AimRound.parse(toAimRound(record(), t));
    expect(r).toMatchObject({ trackingLagMs: -35, trackingReacquireMs: 180, accuracyHalves: [0.8, 0.7] });
    expect(r.targets[0]).toMatchObject({ flickDirDeg: 180, distanceM: 12.5, movingWhenSeen: true, peakSpeedDps: 420, onTargetMs: 210, settleMs: 330, corrections: 2, missYawDeg: -0.6, missPitchDeg: 0.3, headHits: 1, rushedShots: 0 });
    expect(r.targets[1]).toMatchObject({ flickDirDeg: null, corrections: null, movingWhenSeen: null, settleMs: null, missYawDeg: null });
    expect(toAimRound(record(), toTelemetry(telemetry({ accuracyHalves: [0.5] })))?.accuracyHalves).toBeNull();
    expect(toTelemetry(telemetry({ v: 3 }))).toBeNull();
  });

  it("lists stored rounds for the backfill, oldest first, skipping deleted ones", () => {
    const rounds = listAimRounds().map((r) => AimRound.parse(r));
    expect(rounds.map((r) => r.at)).toEqual([1766160000000, 1766180000000]);
    expect(listAimRounds(1766170000000)).toHaveLength(1);
    expect(listAimRounds(0, 1).map((r) => r.at)).toEqual([1766180000000]);
  });

  it("probe: ok on the stored list, fails when the list changes shape", () => {
    expect(aimTelemetry.probe()).toMatchObject({ ok: true, detail: expect.stringContaining("readable") });
    localStorage.setItem(RUNS_KEY, "{\"x\":1}");
    expect(aimTelemetry.probe().ok).toBe(false);
    localStorage.setItem(RUNS_KEY, "{oops");
    expect(aimTelemetry.probe()).toMatchObject({ ok: false, detail: expect.stringContaining("probe threw") });
  });
});

describe("aim telemetry: live merge", () => {
  it("merges telemetry that came first (same drill, within 10 s)", () => {
    const got: unknown[] = [];
    const off = onAimRound((r) => got.push(r));
    fire(TELEMETRY_EVENT, telemetry());
    fire(RESULT_EVENT, { record: record(), source: "workshop", eligible: true });
    fire(RESULT_EVENT, { record: record(), source: "workshop", eligible: true }); // same id: once
    off();
    expect(got).toHaveLength(1);
    expect(AimRound.parse(got[0]).source).toBe("native");
  });

  it("waits briefly for telemetry that comes after the record, else sends the record alone", () => {
    vi.useFakeTimers();
    let now = 1_000;
    const got: AimRound[] = [];
    const off = onAimRound((r) => got.push(r), () => now);
    fire(RESULT_EVENT, { record: record() });
    expect(got).toHaveLength(0);
    fire(TELEMETRY_EVENT, telemetry());
    expect(got.map((r) => r.source)).toEqual(["native"]);

    fire(RESULT_EVENT, { record: record({ id: "r-2", createdAt: 1766200100000 }) });
    vi.advanceTimersByTime(WAIT_MS + 1);
    expect(got.map((r) => r.source)).toEqual(["native", "record"]);

    // stale telemetry (other drill, or older than 10 s) is not merged
    fire(TELEMETRY_EVENT, telemetry({ shareCode: "ffffffffffffffff" }));
    fire(TELEMETRY_EVENT, telemetry());
    now += 11_000;
    fire(RESULT_EVENT, { record: record({ id: "r-3", createdAt: 1766200200000 }) });
    vi.advanceTimersByTime(WAIT_MS + 1);
    expect(got.at(-1)?.source).toBe("record");
    off();
  });

  it("never throws into the game", () => {
    const off = onAimRound(() => { throw new Error("boom"); });
    expect(() => { fire(TELEMETRY_EVENT, telemetry()); fire(RESULT_EVENT, { record: record() }); fire(TELEMETRY_EVENT, null); fire(RESULT_EVENT, null); }).not.toThrow();
    off();
  });
});

describe("aim telemetry: bridge", () => {
  it("sends aimRound live and backfills stored rounds on requestResults", async () => {
    const sent: PageToCoach[] = [];
    const rt = createRuntime({ send: (json) => (sent.push(PageToCoach.parse(JSON.parse(json))), true) });
    await new Promise((r) => setTimeout(r, 0));
    expect(sent.find((m) => m.type === "features")).toMatchObject({ features: { aimTelemetry: { ok: true } } });
    fire(TELEMETRY_EVENT, telemetry());
    fire(RESULT_EVENT, { record: record() });
    expect(sent.filter((m) => m.type === "aimRound").map((m) => m.type === "aimRound" && m.round.source)).toEqual(["native"]);
    await rt.receive(CoachToPage.parse({ v: BRIDGE_PROTOCOL, id: "c-1", type: "requestResults", since: 1766170000000 }));
    const backfill = sent.filter((m) => m.type === "aimRound").slice(1);
    expect(backfill.map((m) => m.type === "aimRound" && m.round.at)).toEqual([1766180000000]);
    rt.dispose();
  });
});

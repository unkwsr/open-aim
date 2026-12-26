import { join } from "node:path";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { CoachDb } from "../src/db/database.js";
import { MIGRATIONS } from "../src/db/schema.js";
import { MATCH, aiDrill, analysis, tempPaths } from "./t5-helpers.js";

const SHA = "a".repeat(64);
let t: ReturnType<typeof tempPaths>;
let db: CoachDb;
beforeEach(async () => {
  t = tempPaths();
  db = await CoachDb.open(t.paths.db);
});
afterEach(() => {
  db.close();
  t.cleanup();
});

describe("CoachDb", () => {
  it("migrates once and reopens cleanly", async () => {
    expect(await db.schemaVersion()).toBe(MIGRATIONS.length);
    db.close();
    db = await CoachDb.open(t.paths.db);
    expect(await db.schemaVersion()).toBe(MIGRATIONS.length);
  });

  it("registers a .vrf once per content hash and tracks status", async () => {
    const a = await db.registerFile({ sha256: SHA, sourcePath: "C:/a.vrf", fileSize: 10 });
    const b = await db.registerFile({ sha256: SHA, sourcePath: "C:/copy.vrf", fileSize: 10 });
    expect([a.created, b.created]).toEqual([true, false]);
    expect(await db.countInFlight()).toBe(1);
    await db.setFileStatus(SHA, "waiting_for_parser", "new patch", "m1");
    expect(await db.getFile(SHA)).toMatchObject({ status: "waiting_for_parser", matchId: "m1", statusDetail: "new patch" });
    expect(await db.countInFlight()).toBe(0);
  });

  it("stores an analysis and round-trips it through the contracts", async () => {
    await db.registerFile({ sha256: SHA, sourcePath: "C:/a.vrf", fileSize: 10 });
    await db.saveAnalysis(analysis(MATCH, SHA));
    expect(await db.getFile(SHA)).toMatchObject({ matchId: MATCH, status: "done" });
    expect((await db.getReplay(MATCH))?.score).toBe("13-9");
    expect((await db.getReport(MATCH))?.clips).toHaveLength(3);
    expect((await db.listClips({ status: "unreviewed" })).map((c) => c.rank)).toEqual([1, 2, 3]);
    expect(await db.getBaseline()).toEqual([{ metric: "xhair_yaw_err", median: 6, mad: 2, n: 3, provisional: true }]);
    const recent = await db.recentMetricValues(10);
    expect(recent).toHaveLength(3);
    expect(recent[0]?.t_first_shot).toBe(410);
    const cmp = await db.metricComparison();
    expect(cmp.find((m) => m.metric === "xhair_yaw_err")).toMatchObject({ median: 12, baseline: 6, n: 3 });
    expect(await db.topWeaknesses()).toHaveLength(3);
  });

  it("keeps reviews across re-analysis", async () => {
    await db.saveAnalysis(analysis());
    const clip = await db.markReviewed(`${MATCH}-c1`, "aim higher");
    expect(clip).toMatchObject({ status: "reviewed", note: "aim higher" });
    expect(clip?.reviewedAt).toBeTypeOf("number");
    await db.markReviewed(`${MATCH}-c1`, ""); // empty note keeps the old one
    await db.saveAnalysis(analysis());
    expect(await db.getClip(`${MATCH}-c1`)).toMatchObject({ status: "reviewed", note: "aim higher" });
    expect((await db.counts()).unreviewed).toBe(2);
    expect(await db.markReviewed("nope", "")).toBeNull();
  });

  it("dedupes round results and reports truncation", async () => {
    const r = (at: number) => ({ code: "abcd1234", name: null, at, score: 50, accuracy: 0.5, durationMs: 60_000, playlistId: null, playlistRunId: null });
    expect(await db.insertRoundResults([r(1), r(2), r(3)])).toBe(3);
    expect(await db.insertRoundResults([r(3)])).toBe(0);
    expect(await db.listRoundResults(2, 1)).toMatchObject({ results: [{ at: 3 }], truncated: true });
    expect((await db.counts()).lastTrainedAt).toBe(3);
  });

  it("records AI writes with undo snapshots", async () => {
    const snap = { id: "u1", at: 5, kind: "drill" as const, op: "create" as const, targetId: "abcdef0123456789", targetName: "AI · Micro flick", before: null, after: { x: 1 } };
    await db.recordDrill({ drill: aiDrill(), template: "micro_flick", params: {}, snapshot: snap });
    expect((await db.listCreatedDrills())[0]?.code).toBe("abcdef0123456789");
    expect(await db.listUndoSnapshots()).toEqual([snap]);
    await expect(db.recordDrill({ drill: aiDrill("abcdef0123456789", "Mine"), template: null, params: {}, snapshot: null })).rejects.toThrow();
    await db.markUndone("drill", "abcdef0123456789");
    expect(await db.listCreatedDrills()).toEqual([]);
  });

  it("serves reads read-only once the writer is closed", async () => {
    await db.saveAnalysis(analysis());
    db.close();
    const ro = await CoachDb.open(t.paths.db, { readOnly: true });
    expect(await ro.listClips()).toHaveLength(3);
    await expect(ro.markReviewed(`${MATCH}-c1`, "")).rejects.toThrow(/read-only/);
    ro.close();
    db = await CoachDb.open(join(t.paths.db));
  });
});

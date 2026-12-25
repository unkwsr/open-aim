import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { CarryOver } from "@vaim-coach/contracts";
import { buildCarryOver, templateOfRound } from "../src/db/carry-over.js";
import { CoachDb, type CarryOverInput } from "../src/db/database.js";
import { aiDrill, analysis, tempPaths } from "./t5-helpers.js";

const DAY = 86_400_000;
const T0 = 1_766_000_000_000;
const at = (day: number) => T0 + day * DAY;

/** A match on `day` whose three engagements all have |crosshair yaw error| = yaw. */
function match(day: number, yaw: number) {
  const a = analysis(`m${day}`, null, at(day));
  return { ...a, engagements: a.engagements.map((e) => ({ ...e, metrics: { ...e.metrics, xhair_yaw_err: yaw } })) };
}
const rounds = (code: string, name: string | null, day: number, n: number) =>
  Array.from({ length: n }, (_, i) => ({ code, name, at: at(day) + 1000 + i, score: 50, accuracy: 0.5, durationMs: 60_000, playlistId: null, playlistRunId: null }));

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

describe("carry-over from the database", () => {
  it("shows nothing below three matches", async () => {
    await db.saveAnalysis(match(1, 12));
    await db.saveAnalysis(match(2, 8));
    await db.insertRoundResults(rounds("PREAIM1", "Ascent Pre-aim Easy", 1, 20));
    expect(buildCarryOver(await db.carryOverInput())).toEqual([]);
  });

  it("puts trained drill types first and counts rounds between matches", async () => {
    for (const [day, yaw] of [[1, 12], [2, 12], [3, 12], [4, 8], [5, 8], [6, 8]] as const) await db.saveAnalysis(match(day, yaw));
    await db.insertRoundResults([
      ...rounds("PREAIM1", "Ascent Pre-aim Easy", 0, 5), // before m1
      ...rounds("PREAIM1", "Ascent Pre-aim Easy", 3, 10), // between m3 and m4
      ...rounds("PREAIM2", "Bind pre aim hard", 5, 15), // between m5 and m6
      ...rounds("abcdef0123456789", "AI · Micro flick", 5, 4), // Coach-made flick drill
      ...rounds("abcdef0123456789", "AI · Micro flick", 6, 9), // after the last match: not counted yet
      ...rounds("GRID", "Gridshot", 4, 30), // unknown drill type
    ]);
    await db.recordDrill({ drill: aiDrill(), template: "micro_flick", params: {}, snapshot: null });

    const out = buildCarryOver(await db.carryOverInput());
    expect(out.map((c) => CarryOver.parse(c))).toHaveLength(2);
    const [aim, flick] = out;
    expect(aim).toMatchObject({ metric: "xhair_yaw_err", template: "pre_aim_map", trend: "better", recent: 3 });
    expect(aim?.line).toBe("Crosshair placement: better in your last 3 matches, after 25 pre-aim rounds");
    expect(aim?.matches.map((m) => [m.median, m.rounds])).toEqual([[12, 5], [12, 0], [12, 0], [8, 10], [8, 0], [8, 15]]);
    expect(flick?.template).toBe("micro_flick");
    expect(flick?.line).toBe("Overshoot: about the same in your last 3 matches, after 4 flick rounds");
  });

  it("with no training shows only the top weakness, so the gap is visible", async () => {
    for (const [day, yaw] of [[1, 8], [2, 8], [3, 12]] as const) await db.saveAnalysis(match(day, yaw));
    const out = buildCarryOver(await db.carryOverInput());
    expect(out.map((c) => c.line)).toEqual(["Crosshair placement: worse in your last match, no pre-aim rounds before it"]);
  });

  it("reads a database opened read-only", async () => {
    for (const day of [1, 2, 3]) await db.saveAnalysis(match(day, 10));
    db.close();
    db = await CoachDb.open(t.paths.db, { readOnly: true });
    expect((await db.carryOverInput()).matches).toHaveLength(3);
  });
});

describe("buildCarryOver", () => {
  const input = (medians: (number | null)[], roundsPer: number[] = []): CarryOverInput => ({
    matches: medians.map((_, i) => ({ matchId: `m${i}`, at: at(i) })),
    medians: medians.flatMap((m, i) => (m === null ? [] : [{ matchId: `m${i}`, metric: "flick_err", median: m, n: 5 }])),
    dominants: [{ metric: "flick_err", count: 2 }, { metric: "not_a_metric", count: 9 }],
    rounds: roundsPer.flatMap((n, i) => (n ? [{ matchId: `m${i}`, code: "X", name: null, template: "micro_flick", n }] : [])),
  });

  it("rolls rounds of a match without the metric into the next match", () => {
    const [c] = buildCarryOver(input([3, null, 3, 2, 2], [0, 7, 0, 1, 0]));
    expect(c?.matches.map((m) => m.rounds)).toEqual([0, 7, 1, 0]);
    expect(c?.line).toBe("Flick accuracy: better in your last 2 matches, after 1 flick round");
  });

  it("is deterministic and ignores matches with too few engagements", () => {
    const i = input([3, 3, 3]);
    i.medians[0] = { ...i.medians[0]!, n: 2 }; // eslint-disable-line @typescript-eslint/no-non-null-assertion
    expect(buildCarryOver(i)).toEqual([]);
    expect(buildCarryOver(input([3, 3, 3]))).toEqual(buildCarryOver(input([3, 3, 3])));
  });

  it("knows drill types from Coach's record or the lobby's naming", () => {
    expect(templateOfRound({ name: "anything", template: "hold_swing" })).toBe("hold_swing");
    expect(templateOfRound({ name: "Haven PreAim Hard", template: null })).toBe("pre_aim_map");
    expect(templateOfRound({ name: "Split flashes", template: "bogus" })).toBe("anti_flash");
    expect(templateOfRound({ name: "Gridshot", template: null })).toBeNull();
  });
});

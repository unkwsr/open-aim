import type { Clip, Engagement } from "@vaim-coach/contracts";
import { PovMatch } from "@vaim-coach/viewer";
import { describe, expect, it } from "vitest";
import { mistakesFor, mistakesOf } from "../src/viewer/mistakes.js";
import { povMatch } from "../src/viewer/pov-scene.js";
import type { ViewerMatchData } from "../src/viewer/service.js";

// Four rounds of 20 s. I die in every one: in a ranked duel, from out of view, flashed, and in an unranked duel.
// In round 3 I also win a duel badly (a clip I survived).
const ROUND = 20_000;
const row = (guid: number, time_ms: number) => ({ time_ms, character_net_guid: guid, pos_x: guid * 100, pos_y: 0, pos_z: 100, yaw: 0, pitch: 0 });
const die = (time_ms: number, by = "foe") => ({ time_ms, victim_subject: "me", damager_subject: by, impact: null, bone: null, killed: true });
const fight = (id: string, round: number, firstSightMs: number, endMs: number, outcome: Engagement["outcome"]) => ({ id, matchId: "m", round, enemyGuid: "2", enemyAgent: "Sova", weapon: "Vandal", firstSightMs, endMs, outcome }) as Engagement;
const clip = (id: string, engagementId: string, round: number, rank: number, line: string) => ({ id, matchId: "m", engagementId, round, rank, line, status: "unreviewed" }) as Clip;

const data = {
  match: {
    match_id: "m", map: "Ascent",
    players: [{ subject: "me", character_net_guids: [1], agent: "Jett", team: "a" }, { subject: "foe", character_net_guids: [2], agent: "Sova", team: "b" }],
    rounds: [0, 1, 2, 3].map((round) => ({ round, start_ms: round * ROUND, end_ms: (round + 1) * ROUND })),
    movement: Array.from({ length: 4 * ROUND / 100 }, (_, i) => i * 100).flatMap((t) => [row(1, t), row(2, t)]),
    shots: [],
    damage: [die(8000), die(ROUND + 9000), die(2 * ROUND + 7000), die(3 * ROUND + 15_000)],
    debuffs: [
      { kind: "blind", character_net_guid: 1, start_ms: 2 * ROUND + 5500, end_ms: 2 * ROUND + 7200 },
      { kind: "concuss", character_net_guid: 2, start_ms: ROUND + 8000, end_ms: ROUND + 9500 }, // the enemy's, not mine
    ],
    zones: [],
  },
  meSubject: "me", eyeZ: 60, headZ: 60,
  engagements: [fight("e0", 0, 6500, 8000, "lost"), fight("e3a", 3, 4000, 5000, "won"), fight("e3b", 3, 14_000, 15_000, "lost")],
} as ViewerMatchData;
const clips = [clip("c1", "e0", 0, 2, "R1 0:06 · crosshair 9° left of Sova's peek · lost"), clip("c2", "e3a", 3, 1, "R4 0:04 · slow first shot on Sova · won")];
const VIEWER = { speeds: [0.5, 1], loopPreMs: 1500 } as Parameters<typeof povMatch>[0]["viewer"];

describe("mistakesOf", () => {
  const all = mistakesOf(data, clips);

  it("lists every death and every clip in match order, each once, and says why", () => {
    expect(all.map((m) => ({ id: m.id, died: m.died, debuff: m.debuff, unseen: m.unseen }))).toEqual([
      { id: "c1", died: true, debuff: null, unseen: false },
      { id: "death-1-9000", died: true, debuff: null, unseen: true },
      { id: "death-2-7000", died: true, debuff: "blind", unseen: false },
      { id: "c2", died: false, debuff: null, unseen: false },
      { id: "e3b", died: true, debuff: null, unseen: false },
    ]);
    expect(all.map((m) => m.line)).toEqual([
      "R1 0:06 · crosshair 9° left of Sova's peek · lost",
      "R2 0:09 · Sova killed you from out of view · lost",
      "R3 0:07 · Flashed when Sova killed you · lost",
      "R4 0:04 · slow first shot on Sova · won",
      "R4 0:15 · Duel with Sova · lost",
    ]);
  });

  it("is the same list every time", () => {
    expect(mistakesOf(data, [...clips].reverse())).toEqual(all);
  });

  it("picks the three most fatal: the ranked death, the one never seen, the lost duel; not the flash, not the fight I won", () => {
    expect(mistakesFor("fatal", all).map((m) => m.id)).toEqual(["c1", "death-1-9000", "e3b"]);
    expect(mistakesFor("mistakes", all)).toEqual(all);
    expect(mistakesFor("fatal", all.slice(0, 2))).toHaveLength(2);
  });
});

describe("match player modes", () => {
  const build = (mode?: "mistakes" | "fatal" | "video", d = data, c = clips) => povMatch({ data: d, clips: c, startClipId: null, ...(mode ? { mode } : {}), viewer: VIEWER, assets: { rig: null, files: {} } }).match;
  const tops = (m: PovMatch) => m.marks.filter((x) => x.top).map((x) => x.id);

  it("pins every mistake in the whole match and in 'every mistake', three in 'most fatal'", () => {
    for (const mode of [undefined, "video", "mistakes"] as const) {
      const m = build(mode);
      expect(PovMatch.parse(m)).toEqual(m);
      expect(m.mode).toBe(mode ?? "video");
      expect(tops(m)).toEqual(["c1", "death-1-9000", "death-2-7000", "c2", "e3b"]);
    }
    const fatal = build("fatal");
    expect(fatal.mode).toBe("fatal");
    expect(tops(fatal)).toEqual(["c1", "death-1-9000", "e3b"]);
    expect(fatal.marks).toHaveLength(5); // the other two are still on the timeline
  });

  it("marks deaths, flashes and unseen kills, ends a death at the death, and lets only clips be saved", () => {
    const m = build("mistakes");
    const mark = (id: string) => m.marks.find((x) => x.id === id);
    expect(mark("c1")).toMatchObject({ clip: true, died: true, from: 5000, sight: 6500, to: 8000 });
    expect(mark("death-1-9000")).toMatchObject({ clip: false, died: true, unseen: true, enemy: "foe", enemyAgent: "Sova", sight: ROUND + 8000, to: ROUND + 9000 });
    expect(mark("death-2-7000")).toMatchObject({ debuff: "blind", unseen: false });
    expect(mark("c2")).toMatchObject({ clip: true, died: false });
    for (const x of m.marks) expect(x.from <= x.sight && x.sight <= x.to).toBe(true);
  });

  it("falls back to the whole match when a mode has nothing to step through", () => {
    const clean = { ...data, match: { ...data.match, damage: [] } } as ViewerMatchData;
    const m = build("fatal", clean, []);
    expect(m.mode).toBe("video");
    expect(tops(m)).toEqual([]);
    expect(m.marks).toHaveLength(3);
  });
});

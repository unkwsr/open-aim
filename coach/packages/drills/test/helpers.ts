import { WeaknessReport, type DrillRef, type MetricName } from "@vaim-coach/contracts";

export const NOW = new Date("2026-12-19T12:00:00Z");

export function report(clips: [MetricName, number][], extra: Partial<WeaknessReport> = {}): WeaknessReport {
  return WeaknessReport.parse({
    version: 1,
    match: { matchId: "m1", map: "Haven", mode: null, agent: null, score: null, playedAt: null, engagements: 20 },
    metrics: [],
    bias: { yawMeanDeg: 3, pitchMeanDeg: 1.5, text: "you sit left / low" },
    clips: clips.map(([dominant, z], i) => ({
      id: `c${i}`, round: i + 1, t_round: "0:30", t_replay_ms: 1000, enemy_agent: null, weapon: null,
      dominant, value: 1, z, outcome: "lost", line: "x",
    })),
    ...extra,
  });
}

const ref = (code: string, name: string, mapId: string | null, type: DrillRef["type"], ai = false): DrillRef => ({ code, name, mapId, type, ai });

/** A lobby like openVaim's: map pre-aims (type "aim"), flash holds, arena drills. */
export const CATALOG: DrillRef[] = [
  ref("aaaa000000000001", "Haven — A long attack pre-aim (easy)", "triad", "aim"),
  ref("aaaa000000000002", "Haven — A long attack pre-aim (hard)", "triad", "aim"),
  ref("aaaa000000000003", "Easy-Haven — A site hold vs. flashes", "triad", "flash"),
  ref("aaaa000000000004", "Ascent — B main attack pre-aim (easy)", "ascent", "aim"),
  ref("aaaa000000000005", "BOT TRACKING", null, "basic"),
  ref("aaaa000000000006", "AI · Old pre-aim", "triad", "basic", true),
];

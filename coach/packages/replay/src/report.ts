import {
  Clip,
  ClipSummary,
  METRIC_NAMES,
  WeaknessReport,
  type Baseline,
  type Engagement,
  type MetricComparison,
  type MetricName,
} from "@vaim-coach/contracts";
import type { MatchData } from "./ingest/types.js";
import type { ScoredEngagement } from "./scoring.js";
import { mean, median } from "./stats.js";

/** m:ss since round start. */
export function fmtRoundTime(ms: number): string {
  const s = Math.max(0, Math.floor(ms / 1000));
  return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`;
}

const who = (agent: string | null) => agent ?? "the enemy";
const poss = (agent: string | null) => (agent ? `${agent}'s` : "the enemy's");
const deg = (v: number) => `${Math.round(Math.abs(v))}°`;

/** Deterministic clip text (no LLM), e.g. `R7 1:23 · crosshair 12° left of Jett's peek · lost`. */
export function clipLine(e: Engagement, dominant: MetricName): string {
  const v = e.metrics[dominant] ?? 0;
  const a = e.enemyAgent;
  let what: string;
  switch (dominant) {
    case "xhair_yaw_err":
      what = `crosshair ${deg(v)} ${v > 0 ? "left" : "right"} of ${poss(a)} peek`;
      break;
    case "xhair_pitch_err":
      what = `crosshair ${deg(v)} ${v > 0 ? "low" : "high"} on ${poss(a)} peek`;
      break;
    case "flick_err":
      what = `first shot ${deg(v)} off ${who(a)}`;
      break;
    case "overshoot":
      what = `overshot ${who(a)} by ${deg(v)}`;
      break;
    case "t_first_shot":
      what = `first shot ${Math.round(v)} ms after seeing ${who(a)}`;
      break;
    case "t_first_dmg":
      what = `first damage ${Math.round(v)} ms after seeing ${who(a)}`;
      break;
    case "moving_shot_share":
      what = `${Math.round(v * 100)}% of shots on the move vs ${who(a)}`;
      break;
    case "off_head_share":
      what = `crosshair off head level ${Math.round(v * 100)}% of the time vs ${who(a)}`;
      break;
    case "settle_ms":
      what = `aim settled on ${who(a)} after ${Math.round(v)} ms`;
      break;
  }
  // Rounds are 0-based in the data, 1-based in the game.
  return `R${e.round + 1} ${fmtRoundTime(e.firstSightMs)} · ${what} · ${e.outcome}`;
}

const round = (v: number, digits: number) => Math.round(v * 10 ** digits) / 10 ** digits;
const rn = (v: number | null, digits = 2) => (v === null ? null : round(v, digits));

export function toClipSummary(s: ScoredEngagement): ClipSummary {
  const e = s.engagement;
  const d = s.dominant;
  if (!d) throw new Error(`engagement ${e.id} has no dominant metric`);
  return ClipSummary.parse({
    id: e.id,
    round: e.round,
    t_round: fmtRoundTime(e.firstSightMs),
    t_replay_ms: e.replayMs,
    enemy_agent: e.enemyAgent,
    weapon: e.weapon,
    dominant: d,
    value: e.metrics[d] ?? 0,
    z: round(s.z[d] ?? 0, 1),
    outcome: e.outcome,
    line: clipLine(e, d),
  });
}

/** "you sit left 3.2°, low 1.1°" from mean signed first-sight errors. */
export function biasText(yaw: number, pitch: number): string {
  const parts: string[] = [];
  if (Math.abs(yaw) >= 1) parts.push(`${yaw > 0 ? "left" : "right"} ${Math.abs(yaw).toFixed(1)}°`);
  if (Math.abs(pitch) >= 1) parts.push(`${pitch > 0 ? "low" : "high"} ${Math.abs(pitch).toFixed(1)}°`);
  return parts.length ? `you sit ${parts.join(", ")}` : "no clear directional bias";
}

export interface ReportMeta {
  mode?: string | null;
  myAgent?: string | null;
  score?: string | null;
  playedAt?: number | null;
}

export function buildReport(
  match: MatchData,
  engagements: readonly Engagement[],
  baseline: Baseline,
  top: readonly ScoredEngagement[],
  meta: ReportMeta = {},
): WeaknessReport {
  const metrics: MetricComparison[] = METRIC_NAMES.map((m) => {
    const xs = engagements.map((e) => e.metrics[m]).filter((v): v is number => v !== null).map(Math.abs);
    const b = baseline.metrics.find((x) => x.metric === m);
    return {
      metric: m,
      median: rn(median(xs)),
      baseline: b ? round(b.median, 2) : null,
      n: xs.length,
      provisional: b?.provisional ?? true,
    };
  });
  const yaw = round(mean(engagements.map((e) => e.metrics.xhair_yaw_err).filter((v): v is number => v !== null)) ?? 0, 1);
  const pitch = round(mean(engagements.map((e) => e.metrics.xhair_pitch_err).filter((v): v is number => v !== null)) ?? 0, 1);
  return WeaknessReport.parse({
    version: 1,
    match: {
      matchId: match.match_id,
      map: match.map,
      mode: meta.mode ?? null,
      agent: meta.myAgent ?? null,
      score: meta.score ?? null,
      playedAt: meta.playedAt ?? null,
      engagements: engagements.length,
    },
    metrics,
    bias: { yawMeanDeg: yaw, pitchMeanDeg: pitch, text: biasText(yaw, pitch) },
    clips: top.map(toClipSummary),
  });
}

/** Full Clip rows for the data layer (new clips start unreviewed). */
export function toClips(top: readonly ScoredEngagement[]): Clip[] {
  return top.map((s, i) =>
    Clip.parse({
      ...toClipSummary(s),
      matchId: s.engagement.matchId,
      engagementId: s.engagement.id,
      score: round(s.score, 3),
      rank: i + 1,
      status: "unreviewed",
      note: null,
      reviewedAt: null,
    }),
  );
}

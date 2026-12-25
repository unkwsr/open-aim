// Trainer vs match ("does training carry over?"). Deterministic: same rows → same lines (README.md rule 4).
import { CarryOver, DrillTemplate, METRIC_NAMES, TEMPLATE_FOR_METRIC, type MetricName } from "@vaim-coach/contracts";
import type { CarryOverInput } from "./database.js";

/** Fewer matches with the metric than this = too little data, nothing is shown. */
export const MIN_MATCHES = 3;
/** A match counts for a metric when it has at least this many measured engagements. */
export const MIN_ENGAGEMENTS = 3;
/** Recent vs earlier within ±10 % = "about the same". */
export const SAME_BAND = 0.1;

const LABEL: Record<MetricName, string> = {
  xhair_yaw_err: "Crosshair placement",
  xhair_pitch_err: "Crosshair height",
  off_head_share: "Head-level aim",
  flick_err: "Flick accuracy",
  overshoot: "Overshoot",
  settle_ms: "Settling on target",
  moving_shot_share: "Shooting while moving",
  t_first_shot: "First-shot speed",
  t_first_dmg: "Time to first damage",
};

const NOUN: Record<DrillTemplate, string> = {
  pre_aim_map: "pre-aim",
  micro_flick: "flick",
  counter_strafe: "counter-strafe",
  hold_swing: "hold",
  calibration_flicks: "calibration",
  anti_flash: "anti-flash",
  tracking: "tracking",
};

/** Drill type of a trainer round: what Coach wrote (drills_created), else the lobby's own naming (as plan.ts picks them). */
export function templateOfRound(r: { name: string | null; template: string | null }): DrillTemplate | null {
  const t = DrillTemplate.safeParse(r.template);
  if (t.success) return t.data;
  const name = r.name ?? "";
  if (/pre[- ]?aim/i.test(name)) return "pre_aim_map";
  if (/flash/i.test(name)) return "anti_flash";
  if (/tracking/i.test(name)) return "tracking";
  return null;
}

const median = (xs: readonly number[]): number => {
  const s = [...xs].sort((a, b) => a - b);
  const m = s.length >> 1;
  return s.length % 2 ? (s[m] ?? 0) : ((s[m - 1] ?? 0) + (s[m] ?? 0)) / 2;
};
const round3 = (x: number) => Math.round(x * 1000) / 1000;

type Point = CarryOver["matches"][number];

/** Matches that measured `metric` (oldest first); rounds of skipped matches roll into the next counted one. */
function seriesFor(input: CarryOverInput, metric: MetricName, roundsOf: Map<string, number>): Point[] {
  const med = new Map(input.medians.filter((m) => m.metric === metric && m.n >= MIN_ENGAGEMENTS).map((m) => [m.matchId, m.median]));
  const out: Point[] = [];
  let carry = 0;
  for (const m of input.matches) {
    carry += roundsOf.get(m.matchId) ?? 0;
    const v = med.get(m.matchId);
    if (v === undefined) continue;
    out.push({ at: m.at, median: round3(v), rounds: carry });
    carry = 0;
  }
  return out.slice(-10);
}

function describe(metric: MetricName, template: DrillTemplate, matches: Point[]): CarryOver {
  const recent = Math.min(3, Math.floor(matches.length / 2));
  const before = median(matches.slice(0, -recent).map((p) => p.median));
  const now = median(matches.slice(-recent).map((p) => p.median));
  const change = before === 0 ? (now === 0 ? 0 : -1) : (before - now) / before;
  const trend = change >= SAME_BAND ? "better" : change <= -SAME_BAND ? "worse" : "same";
  const rounds = matches.slice(-recent).reduce((s, p) => s + p.rounds, 0);
  const when = recent === 1 ? "your last match" : `your last ${recent} matches`;
  const word = trend === "same" ? "about the same" : trend;
  const after = rounds
    ? `after ${rounds} ${NOUN[template]} round${rounds === 1 ? "" : "s"}`
    : `no ${NOUN[template]} rounds before ${recent === 1 ? "it" : "them"}`;
  return CarryOver.parse({ metric, template, line: `${LABEL[metric]}: ${word} in ${when}, ${after}`, trend, recent, matches });
}

/**
 * At most two metrics: drill types you trained most come first, then the weakness your clips show most.
 * When nothing was trained, only the top weakness is shown (that is the gap). Too little data → [].
 */
export function buildCarryOver(input: CarryOverInput): CarryOver[] {
  if (input.matches.length < MIN_MATCHES) return [];
  const byTemplate = new Map<DrillTemplate, Map<string, number>>();
  for (const r of input.rounds) {
    const t = templateOfRound(r);
    if (!t) continue;
    const m = byTemplate.get(t) ?? new Map<string, number>();
    m.set(r.matchId, (m.get(r.matchId) ?? 0) + r.n);
    byTemplate.set(t, m);
  }
  const dom = new Map(input.dominants.map((d) => [d.metric, d.count]));
  const domOf = (m: MetricName) => dom.get(m) ?? 0;

  const templates = [...new Set(METRIC_NAMES.map((m) => TEMPLATE_FOR_METRIC[m]))];
  const picks = templates.flatMap((template) => {
    const roundsOf = byTemplate.get(template) ?? new Map<string, number>();
    const trained = [...roundsOf.values()].reduce((s, n) => s + n, 0);
    const candidates = METRIC_NAMES.filter((m) => TEMPLATE_FOR_METRIC[m] === template)
      .map((metric) => ({ metric, series: seriesFor(input, metric, roundsOf) }))
      .filter((c) => c.series.length >= MIN_MATCHES)
      .sort((a, b) => domOf(b.metric) - domOf(a.metric)); // stable: METRIC_NAMES order on ties
    const best = candidates[0];
    if (!best || (trained === 0 && domOf(best.metric) === 0)) return [];
    return [{ template, trained, weight: domOf(best.metric), ...best }];
  });
  picks.sort((a, b) => b.trained - a.trained || b.weight - a.weight);
  const anyTrained = picks.some((p) => p.trained > 0);
  return picks.slice(0, anyTrained ? 2 : 1).map((p) => describe(p.metric, p.template, p.series));
}

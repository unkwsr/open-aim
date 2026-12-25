// Trainer aim profile (get_aim_profile). Deterministic: same rounds → same profile and lines (README.md rule 4).
// Each metric is one value per round (target-level data → the round's median), then the median of the newer half
// of those rounds vs the older half. Weaknesses = the metrics furthest on the wrong side of a reference value.
// Bias sums signed misses and per-direction overshoots over all detailed targets in the window. Both read only a
// RoundSummary per round, so a round Coach rolled up (targets emptied, summary stored) counts exactly as before.
import { AimMetricName, AimProfile, type AimMetric, type AimRound, type AimTarget, type DrillTemplate } from "@vaim-coach/contracts";
import { TemplateParams } from "@vaim-coach/drills";

/** Below this many rounds with a metric, it is shown but never named a weakness. */
export const MIN_ROUNDS = 3;
/** Recent vs previous needs this many rounds with the metric (two per half). */
export const MIN_SPLIT = 4;

type Unit = "ms" | "share" | "deg" | "dps" | "count";
interface Spec {
  unit: Unit;
  /** "abs" = closer to 0 is better either way (signed metrics like tracking lag). */
  better: "lower" | "higher" | "abs";
  /**
   * Reference for a solid trainer player (not pro level). Picked from openVaim's own result screens and common
   * aim-trainer benchmarks; a constant here because config has no trainer section. Only used to rank weaknesses.
   */
  ref: number;
  template: DrillTemplate;
  /** Plain sentence; `{v}` is the formatted value (its size, for signed metrics). */
  text: string;
  /** Sentence for a negative value of a signed metric. */
  textNeg?: string;
  /** Only named a weakness from this value on (e.g. fatigue: small drops are normal). */
  weakFrom?: number;
  /** What the weakness line says after "; " (default "aim for under/over <ref>"). */
  advice?: string;
}

const SPECS: Record<AimMetricName, Spec> = {
  reaction_ms: { unit: "ms", better: "lower", ref: 250, template: "hold_swing", text: "You react in {v}" },
  kill_ms: { unit: "ms", better: "lower", ref: 600, template: "calibration_flicks", text: "A kill takes you {v}" },
  first_shot_hit_rate: { unit: "share", better: "higher", ref: 0.6, template: "micro_flick", text: "Your first shot hits {v} of the time" },
  accuracy: { unit: "share", better: "higher", ref: 0.65, template: "micro_flick", text: "You hit {v} of your shots" },
  headshot_share: { unit: "share", better: "higher", ref: 0.4, template: "pre_aim_map", text: "{v} of your kills are headshots" },
  overshoot_share: { unit: "share", better: "lower", ref: 0.35, template: "micro_flick", text: "{v} of your flicks stop past the target" },
  undershoot_share: { unit: "share", better: "lower", ref: 0.35, template: "micro_flick", text: "{v} of your flicks stop short of the target" },
  flick_straightness: { unit: "share", better: "higher", ref: 0.85, template: "micro_flick", text: "Your flicks are {v} straight" },
  miss_err_deg: { unit: "deg", better: "lower", ref: 1, template: "micro_flick", text: "Your misses land {v} off the target" },
  tracking_on_target: { unit: "share", better: "higher", ref: 0.6, template: "tracking", text: "You stay on a moving target {v} of the time" },
  moving_shot_share: { unit: "share", better: "lower", ref: 0.15, template: "counter_strafe", text: "{v} of your shots are fired while moving" },
  // aim-detail-v2. References: a solid player is on a fresh target in ~300 ms and steady ~400 ms after it appears,
  // needs about one small correction, peaks around 350°/s on a typical 10-30° flick, fires under 15 % of shots
  // still swinging, trails a strafing target by under 40 ms and is back on it within 250 ms of a direction change.
  on_target_ms: { unit: "ms", better: "lower", ref: 300, template: "calibration_flicks", text: "You get your crosshair on a target in {v}" },
  settle_ms: { unit: "ms", better: "lower", ref: 400, template: "micro_flick", text: "Your crosshair is steady on a target after {v}" },
  corrections: { unit: "count", better: "lower", ref: 1, template: "micro_flick", text: "You make {v} small corrections per target" },
  flick_speed: { unit: "dps", better: "higher", ref: 350, template: "calibration_flicks", text: "Your flicks peak at {v}" },
  rushed_shot_share: { unit: "share", better: "lower", ref: 0.15, template: "micro_flick", text: "{v} of your shots are fired before your crosshair is steady" },
  tracking_lag_ms: { unit: "ms", better: "abs", ref: 40, template: "tracking", text: "Your crosshair runs {v} behind a moving target", textNeg: "Your crosshair runs {v} ahead of a moving target" },
  tracking_reacquire_ms: { unit: "ms", better: "lower", ref: 250, template: "tracking", text: "You are back on a target {v} after it changes direction" },
  // Accuracy first half − second half of a round. A drop of up to ~5 points is normal; from 10 points on it is
  // named, with rest advice rather than more aim work.
  fatigue_drop: {
    unit: "share", better: "lower", ref: 0.05, weakFrom: 0.1, template: "hold_swing",
    text: "Your accuracy drops {v} in the second half of a round", textNeg: "Your accuracy rises {v} in the second half of a round",
    advice: "take short breaks and keep playlists short",
  },
};
export const AIM_TEMPLATE: Readonly<Record<AimMetricName, DrillTemplate>> = Object.fromEntries(
  Object.entries(SPECS).map(([k, s]) => [k, s.template]),
) as Record<AimMetricName, DrillTemplate>;
/** Metric order (the contract enum order; stored summaries index into it, so it only ever grows at the end). */
const METRICS = AimMetricName.options;

/** Changes inside this band are "same": 5 % of the value (at least 10 ms / 0.1° / 10°/s / 0.2) for numbers, 3 points for shares. */
function same(unit: Unit, a: number, b: number): boolean {
  const d = Math.abs(a - b);
  if (unit === "share") return d < 0.03;
  const floor = unit === "ms" ? 10 : unit === "dps" ? 10 : unit === "count" ? 0.2 : 0.1;
  return d < Math.max(floor, 0.05 * Math.abs(b));
}

const median = (xs: readonly number[]): number | null => {
  if (!xs.length) return null;
  const s = [...xs].sort((a, b) => a - b);
  const m = s.length >> 1;
  return s.length % 2 ? (s[m] ?? null) : ((s[m - 1] ?? 0) + (s[m] ?? 0)) / 2;
};
const picked = (r: AimRound, pick: (t: AimTarget) => number | null | undefined) =>
  r.targets.map(pick).filter((x): x is number => x !== null && x !== undefined);
const ofTargets = (r: AimRound, pick: (t: AimTarget) => number | null | undefined) => median(picked(r, pick));
const meanOf = (xs: readonly number[]) => (xs.length ? xs.reduce((a, b) => a + b, 0) / xs.length : null);
const shareOfStops = (r: AimRound, stop: "over" | "under"): number | null => {
  const s = r.targets.filter((t) => t.stop !== null);
  return s.length ? s.filter((t) => t.stop === stop).length / s.length : null;
};
function rushedShare(r: AimRound): number | null {
  let rushed = 0, shots = 0;
  for (const t of r.targets) if (t.rushedShots !== null && t.rushedShots !== undefined) { rushed += t.rushedShots; shots += t.shots; }
  return shots ? Math.min(1, rushed / shots) : null;
}

/** One value per round for each metric (null = the round didn't measure it). */
function valueOf(m: AimMetricName, r: AimRound): number | null {
  switch (m) {
    case "reaction_ms": return ofTargets(r, (t) => t.reactionMs);
    case "kill_ms": return ofTargets(r, (t) => t.killMs) ?? r.avgKillMs;
    case "first_shot_hit_rate": return r.firstShotHitRate;
    case "accuracy": return r.accuracy;
    case "headshot_share": return r.headshots !== null && r.kills ? Math.min(1, r.headshots / r.kills) : null;
    case "overshoot_share": return r.overshootRatio ?? shareOfStops(r, "over");
    case "undershoot_share": return r.undershootRatio ?? shareOfStops(r, "under");
    case "flick_straightness": return ofTargets(r, (t) => t.straightness);
    case "miss_err_deg": return ofTargets(r, (t) => t.missErrDeg);
    case "tracking_on_target": return r.trackingOnTarget ?? ofTargets(r, (t) => t.onTarget);
    case "moving_shot_share": return r.movingShotRatio;
    case "on_target_ms": return ofTargets(r, (t) => t.onTargetMs);
    case "settle_ms": return ofTargets(r, (t) => t.settleMs);
    case "corrections": return meanOf(picked(r, (t) => t.corrections)); // small integers: a median is too coarse
    case "flick_speed": return ofTargets(r, (t) => t.peakSpeedDps);
    case "rushed_shot_share": return rushedShare(r);
    case "tracking_lag_ms": return r.trackingLagMs ?? null;
    case "tracking_reacquire_ms": return r.trackingReacquireMs ?? null;
    case "fatigue_drop": {
      const h = r.accuracyHalves;
      return h && h[0] !== null && h[1] !== null ? h[0] - h[1] : null;
    }
  }
}

// ── per-round summary (also what a rolled-up round keeps) ───────────────────

export type Dir = "right" | "up" | "left" | "down";
const DIRS: readonly Dir[] = ["right", "up", "left", "down"];
/** 45° sectors around right (0°), up (90°), left (180°) and down (270°). */
export function dirOf(deg: number): Dir {
  const d = ((deg % 360) + 360) % 360;
  return d < 45 || d >= 315 ? "right" : d < 135 ? "up" : d < 225 ? "left" : "down";
}

/**
 * Everything the profile needs from one round: its metric values and the sums behind the bias. Detailed rounds
 * are summarised on the fly; rounds Coach rolled up (targets emptied) keep this stored, so the profile is the same.
 */
export interface RoundSummary {
  /** Metric values in METRICS order (append-only), quantized; null = not measured, trailing nulls dropped. */
  v: (number | null)[];
  /** Signed miss sums: [sum of yaw, targets with yaw, sum of pitch, targets with pitch]. */
  m: [number, number, number, number];
  /** Flicks by direction: [overshoots, flicks with a stop and a direction]. */
  d: Record<Dir, [number, number]>;
}

/** Rounding used for stored values: 1 decimal for ms/deg/counts, 4 for shares (round-level), 2 for target ratios. */
export const q1 = (x: number) => Math.round(x * 10) / 10;
export const q2 = (x: number) => Math.round(x * 100) / 100;
const round4 = (x: number) => Math.round(x * 10_000) / 10_000;
const quantize = (m: AimMetricName, x: number) => (SPECS[m].unit === "share" ? round4(x) : q1(x));

export function summarize(r: AimRound): RoundSummary {
  const v = METRICS.map((m) => {
    const x = valueOf(m, r);
    return x !== null && Number.isFinite(x) ? quantize(m, x) : null;
  });
  while (v.length && v[v.length - 1] === null) v.pop();
  const s: RoundSummary = { v, m: [0, 0, 0, 0], d: { right: [0, 0], up: [0, 0], left: [0, 0], down: [0, 0] } };
  for (const t of r.targets) {
    if (typeof t.missYawDeg === "number") { s.m[0] += t.missYawDeg; s.m[1]++; }
    if (typeof t.missPitchDeg === "number") { s.m[2] += t.missPitchDeg; s.m[3]++; }
    if (t.stop !== null && typeof t.flickDirDeg === "number") {
      const b = s.d[dirOf(t.flickDirDeg)];
      b[1]++;
      if (t.stop === "over") b[0]++;
    }
  }
  s.m[0] = q2(s.m[0]); s.m[2] = q2(s.m[2]);
  return s;
}

export function formatValue(unit: Unit, v: number): string {
  if (unit === "ms") return `${Math.round(v)} ms`;
  if (unit === "deg") return `${v.toFixed(1)}°`;
  if (unit === "dps") return `${Math.round(v)}°/s`;
  if (unit === "count") return v.toFixed(1);
  return `${Math.round(v * 100)}%`;
}

/** Line for a metric: "You react in 245 ms (was 262 ms)". Signed metrics say which way, with the size. */
export function metricLine(m: AimMetricName, value: number, previous: number | null): string {
  const s = SPECS[m];
  const signed = s.textNeg !== undefined;
  const fmt = (x: number) => formatValue(s.unit, signed ? Math.abs(x) : x);
  const base = (value < 0 && s.textNeg ? s.textNeg : s.text).replace("{v}", fmt(value));
  const was = previous === null ? "" : signed && Math.sign(previous) !== Math.sign(value) && previous !== 0
    ? ` (was ${fmt(previous)} ${m === "fatigue_drop" ? (previous < 0 ? "up" : "down") : previous < 0 ? "ahead" : "behind"})`
    : ` (was ${fmt(previous)})`;
  const line = base + was;
  return line.charAt(0).toUpperCase() + line.slice(1);
}

/** Distance from "perfect" in the direction that counts (|x| for signed metrics). */
const score = (s: Spec, x: number) => (s.better === "abs" ? Math.abs(x) : x);

function metric(m: AimMetricName, sums: readonly RoundSummary[]): AimMetric | null {
  const i = METRICS.indexOf(m);
  const vals = sums.map((r) => r.v[i]).filter((x): x is number => typeof x === "number" && Number.isFinite(x));
  if (!vals.length) return null;
  const s = SPECS[m];
  const split = vals.length >= MIN_SPLIT ? Math.floor(vals.length / 2) : 0;
  const value = median(vals.slice(split)) ?? 0;
  const previous = split ? median(vals.slice(0, split)) : null;
  let trend: AimMetric["trend"] = null;
  if (previous !== null) {
    const a = score(s, value), b = score(s, previous);
    trend = same(s.unit, a, b) ? "same" : (a < b) === (s.better !== "higher") ? "better" : "worse";
  }
  return { metric: m, value: round4(value), previous: previous === null ? null : round4(previous), n: vals.length, trend, line: metricLine(m, value, previous) };
}

/** How far a metric sits on the wrong side of its reference (0 = at or better than it), plus a little for getting worse. */
export function badness(m: AimMetric): number {
  if (m.value === null) return 0;
  const s = SPECS[m.metric];
  if (s.weakFrom !== undefined && m.value < s.weakFrom) return 0;
  const v = score(s, m.value);
  const off = s.better === "higher" ? (s.ref - v) / s.ref : (v - s.ref) / s.ref;
  return Math.max(0, off) + (m.trend === "worse" ? 0.1 : 0);
}

function goal(m: AimMetricName): string {
  const s = SPECS[m];
  return s.advice ?? `aim for ${s.better === "higher" ? "over" : "under"} ${formatValue(s.unit, s.ref)}`;
}

// ── bias: where misses land, which flick direction overshoots ───────────────

/** Bias needs this many targets with a signed miss (or flicks in one direction) in the window. */
export const BIAS_MIN_TARGETS = 30;
/** Per direction, overshoot share needs this many flicks. */
export const BIAS_MIN_DIR = 10;
/** Mean misses within this many degrees of the centre count as centred. */
export const BIAS_DEAD_DEG = 0.1;

export function buildBias(sums: readonly RoundSummary[]): NonNullable<AimProfile["bias"]> | null {
  const m = [0, 0, 0, 0];
  const d: Record<Dir, [number, number]> = { right: [0, 0], up: [0, 0], left: [0, 0], down: [0, 0] };
  for (const s of sums) {
    for (let i = 0; i < 4; i++) m[i] = (m[i] ?? 0) + (s.m[i] ?? 0);
    for (const k of DIRS) { d[k][0] += s.d[k][0]; d[k][1] += s.d[k][1]; }
  }
  const [ys = 0, yn = 0, ps = 0, pn = 0] = m;
  const yaw = yn >= BIAS_MIN_TARGETS ? Math.round((ys / yn) * 100) / 100 : null;
  const pitch = pn >= BIAS_MIN_TARGETS ? Math.round((ps / pn) * 100) / 100 : null;
  const by = Object.fromEntries(DIRS.map((k) => [k, d[k][1] >= BIAS_MIN_DIR ? round4(d[k][0] / d[k][1]) : null])) as Record<Dir, number | null>;
  const flicks = DIRS.reduce((a, k) => a + d[k][1], 0);
  if (yaw === null && pitch === null && flicks < BIAS_MIN_TARGETS) return null;

  const parts: string[] = [];
  if (yaw !== null || pitch !== null) {
    const side = [
      yaw !== null && Math.abs(yaw) >= BIAS_DEAD_DEG ? (yaw > 0 ? "right" : "left") : null,
      pitch !== null && Math.abs(pitch) >= BIAS_DEAD_DEG ? (pitch > 0 ? "high" : "low") : null,
    ].filter((x) => x !== null);
    parts.push(side.length ? `Your misses land ${side.join(" and ")}` : "Your misses land centred");
  }
  const worst = DIRS.filter((k) => by[k] !== null).sort((a, b) => (by[b] ?? 0) - (by[a] ?? 0) || DIRS.indexOf(a) - DIRS.indexOf(b))[0];
  if (worst !== undefined && (by[worst] ?? 0) > 0) {
    const clause = `flicks to the ${worst} overshoot most (${formatValue("share", by[worst] ?? 0)})`;
    parts.push(parts.length ? clause : clause.charAt(0).toUpperCase() + clause.slice(1));
  }
  if (!parts.length) return null;
  return { missYawDeg: yaw, missPitchDeg: pitch, overshootByDir: by, line: parts.join("; ").slice(0, 200) };
}

// ── drill params: aim the drill at what the data says is weak ───────────────

type Params = Record<string, string | number | boolean>;
type Bias = NonNullable<AimProfile["bias"]>;

/**
 * Per-target "this flick shows the weakness" test for metrics measured on targets (null = not measured). The
 * weak direction and flick size come from these targets, so the drill repeats exactly the flicks that go wrong.
 */
const BAD_TARGET: Partial<Record<AimMetricName, (t: AimTarget) => boolean | null>> = {
  overshoot_share: (t) => (t.stop === null ? null : t.stop === "over"),
  undershoot_share: (t) => (t.stop === null ? null : t.stop === "under"),
  settle_ms: (t) => (typeof t.settleMs === "number" ? t.settleMs > SPECS.settle_ms.ref : null),
  corrections: (t) => (typeof t.corrections === "number" ? t.corrections > SPECS.corrections.ref : null),
  flick_straightness: (t) => (t.straightness === null ? null : t.straightness < SPECS.flick_straightness.ref),
  on_target_ms: (t) => (typeof t.onTargetMs === "number" ? t.onTargetMs > SPECS.on_target_ms.ref : null),
  flick_speed: (t) => (typeof t.peakSpeedDps === "number" ? t.peakSpeedDps < SPECS.flick_speed.ref : null),
  kill_ms: (t) => (t.killMs === null ? null : t.killMs > SPECS.kill_ms.ref),
  first_shot_hit_rate: (t) => (t.shots > 0 ? t.hits < t.shots : null),
  accuracy: (t) => (t.shots > 0 ? t.hits < t.shots : null),
  miss_err_deg: (t) => (t.missErrDeg === null ? null : t.missErrDeg > SPECS.miss_err_deg.ref),
  rushed_shot_share: (t) => (typeof t.rushedShots === "number" ? t.rushedShots > 0 : null),
};
/** A weak direction / size band needs this many weak flicks. */
export const PARAM_MIN_BAD = 5;
/** A direction is "the weak side" when its weak share beats the overall share by this much (absolute and ×). */
const DIR_MARGIN = 0.05, DIR_RATIO = 1.2;

const quantile = (xs: readonly number[], q: number): number | null => {
  if (!xs.length) return null;
  const s = [...xs].sort((a, b) => a - b);
  const i = (s.length - 1) * q, lo = Math.floor(i), hi = Math.ceil(i);
  return (s[lo] ?? 0) + ((s[hi] ?? 0) - (s[lo] ?? 0)) * (i - lo);
};
const clampTo = (x: number, lo: number, hi: number) => Math.min(hi, Math.max(lo, x));
const half = (x: number) => Math.round(x * 2) / 2;

/** Weak direction from per-direction shares: the worst one, only if it clearly stands out. */
function weakDir(by: Record<Dir, number | null>, overall: number | null): Dir | null {
  const k = DIRS.filter((d) => by[d] !== null).sort((a, b) => (by[b] ?? 0) - (by[a] ?? 0) || DIRS.indexOf(a) - DIRS.indexOf(b))[0];
  if (k === undefined) return null;
  const top = by[k] ?? 0, base = overall ?? 0;
  return top > 0 && top >= base + DIR_MARGIN && top >= base * DIR_RATIO ? k : null;
}

/** Flick direction, flick size band and distance for a flick weakness, from the window's detailed targets. */
function flickParams(m: AimMetricName, targets: readonly AimTarget[], bias: Bias | null): Params {
  const out: Params = {};
  const bad = BAD_TARGET[m];
  const judged = bad ? targets.map((t) => ({ t, b: bad(t) })).filter((x): x is { t: AimTarget; b: boolean } => x.b !== null) : [];
  const weak = judged.filter((x) => x.b).map((x) => x.t);
  // Direction: per-direction weak share over flicks with a direction.
  const n: Record<Dir, [number, number]> = { right: [0, 0], up: [0, 0], left: [0, 0], down: [0, 0] };
  for (const { t, b } of judged) {
    if (typeof t.flickDirDeg !== "number") continue;
    const c = n[dirOf(t.flickDirDeg)];
    c[1]++;
    if (b) c[0]++;
  }
  const withDir = DIRS.reduce((a, d) => a + n[d][1], 0);
  let dir: Dir | null = null;
  if (weak.length >= PARAM_MIN_BAD && withDir) {
    const by = Object.fromEntries(DIRS.map((d) => [d, n[d][1] >= BIAS_MIN_DIR ? n[d][0] / n[d][1] : null])) as Record<Dir, number | null>;
    dir = weakDir(by, DIRS.reduce((a, d) => a + n[d][0], 0) / withDir);
  } else if (m === "overshoot_share" && bias) {
    // Rolled-up rounds keep only overshoot counts per direction.
    const shares = DIRS.map((d) => bias.overshootByDir[d]).filter((x): x is number => x !== null);
    dir = weakDir(bias.overshootByDir, meanOf(shares));
  }
  out.flickDir = dir ?? "mixed";
  // Size band: the middle half of the weak flicks' sizes (in the weak direction when there is one).
  const sized = weak.filter((t) => dir === null || (typeof t.flickDirDeg === "number" && dirOf(t.flickDirDeg) === dir));
  const angles = (sized.length >= PARAM_MIN_BAD ? sized : weak).map((t) => t.spawnAngleDeg).filter((x): x is number => x !== null && x > 0);
  if (angles.length >= PARAM_MIN_BAD) {
    const lo = clampTo(half(quantile(angles, 0.25) ?? 0), 1, 59), hi = clampTo(half(quantile(angles, 0.75) ?? 0), lo + 1, 90);
    out.flickMinDeg = lo;
    out.flickMaxDeg = hi;
  }
  const dist = median(weak.map((t) => t.distanceM).filter((x): x is number => typeof x === "number" && x > 0));
  if (dist !== null && weak.length >= PARAM_MIN_BAD) out.distanceM = clampTo(half(dist), 3, 40);
  return out;
}

/** Aim telemetry: + = crosshair right / above. Drill params (replay §6): yawBiasDeg > 0 = LEFT, pitchBiasDeg > 0 = LOW. */
export function biasParams(bias: Bias | null): Params {
  const out: Params = {};
  if (bias?.missYawDeg != null && Math.abs(bias.missYawDeg) >= BIAS_DEAD_DEG) out.yawBiasDeg = clampTo(q2(-bias.missYawDeg), -90, 90);
  if (bias?.missPitchDeg != null && Math.abs(bias.missPitchDeg) >= BIAS_DEAD_DEG) out.pitchBiasDeg = clampTo(q2(-bias.missPitchDeg), -90, 90);
  return out;
}

/** create_drill params for one weakness. Deterministic; always valid TemplateParams (else {} → severity only). */
export function weaknessParams(m: AimMetric, targets: readonly AimTarget[], bias: Bias | null): Params {
  const s = SPECS[m.metric];
  const off = Math.max(0, badness({ ...m, trend: null }));
  const p: Params = { severity: q2(Math.min(1, off)) };
  const dist = (pick: (t: AimTarget) => boolean) =>
    median(targets.filter(pick).map((t) => t.distanceM).filter((x): x is number => typeof x === "number" && x > 0));
  switch (s.template) {
    case "micro_flick":
    case "calibration_flicks":
      Object.assign(p, flickParams(m.metric, targets, bias));
      if (m.metric === "miss_err_deg" || m.metric === "first_shot_hit_rate" || m.metric === "accuracy") Object.assign(p, biasParams(bias));
      break;
    case "hold_swing": {
      const d = dist(() => true);
      if (d !== null) p.distanceM = clampTo(half(d), 5, 30);
      if (m.metric === "fatigue_drop") p.durationS = 45; // short rounds: the fix is rest, not volume
      break;
    }
    case "tracking": {
      const d = dist((t) => t.movingWhenSeen === true || t.onTarget !== null);
      if (d !== null) p.distanceM = clampTo(half(d), 3, 40);
      if (m.metric === "tracking_reacquire_ms") p.strafeChanges = "erratic"; // many direction changes to re-acquire
      else if (m.metric === "tracking_lag_ms") {
        // Behind: a steady run at running speed to match; ahead: stop-go, where running ahead gets punished.
        p.strafeChanges = (m.value ?? 0) < 0 ? "stopgo" : "smooth";
        p.targetSpeed = 5.4;
      } else p.strafeChanges = "stopgo";
      break;
    }
    case "pre_aim_map":
      p.headOnly = true;
      Object.assign(p, biasParams(bias));
      break;
    default:
      break;
  }
  return TemplateParams.safeParse(p).success ? p : { severity: p.severity ?? 0.5 };
}

/** A round as the profile reads it: the round, plus its stored summary when Coach rolled it up. */
export interface ProfileRound { round: AimRound; summary: RoundSummary | null }

/** The profile of the newest `limit` rounds (rounds in any order). */
export function buildAimProfile(all: readonly (AimRound | ProfileRound)[], limit = 50): AimProfile {
  const items = all
    .map((x): ProfileRound => ("round" in x ? x : { round: x, summary: null }))
    .sort((a, b) => a.round.at - b.round.at || (a.round.code < b.round.code ? -1 : a.round.code > b.round.code ? 1 : 0))
    .slice(-limit);
  const rounds = items.map((x) => x.round);
  const sums = items.map((x) => x.summary ?? summarize(x.round));
  const metrics = METRICS.map((m) => metric(m, sums)).filter((x): x is AimMetric => x !== null);
  const bias = buildBias(sums);
  const targets = rounds.flatMap((r) => r.targets);

  const byCode = new Map<string, { code: string; name: string | null; rounds: number; last: number }>();
  for (const r of rounds) {
    const d = byCode.get(r.code) ?? { code: r.code, name: r.name, rounds: 0, last: 0 };
    d.rounds++; d.last = r.at; d.name = r.name ?? d.name;
    byCode.set(r.code, d);
  }
  const drills = [...byCode.values()]
    .sort((a, b) => b.rounds - a.rounds || b.last - a.last || (a.code < b.code ? -1 : 1))
    .slice(0, 10)
    .map(({ code, name, rounds: n }) => ({ code, name, rounds: n }));

  const weaknesses = metrics
    .filter((m) => m.n >= MIN_ROUNDS)
    .map((m) => ({ m, bad: badness(m) }))
    .filter((x) => x.bad > 0)
    .sort((a, b) => b.bad - a.bad || a.m.metric.localeCompare(b.m.metric))
    .slice(0, 3)
    .map(({ m }) => ({
      metric: m.metric,
      line: `${m.line}; ${goal(m.metric)}`.slice(0, 200),
      template: SPECS[m.metric].template,
      params: weaknessParams(m, targets, bias),
    }));

  return AimProfile.parse({
    rounds: rounds.length,
    detailed: rounds.filter((r) => r.source === "native").length,
    firstAt: rounds[0]?.at ?? null,
    lastAt: rounds.at(-1)?.at ?? null,
    drills,
    metrics,
    weaknesses,
    bias,
  });
}

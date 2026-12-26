import { z } from "zod";
import { RiotId } from "./common.js";
import { MetricName, type MetricName as MetricNameT } from "./metrics.js";
import { UiMotion } from "./bridge.js";

const perMetric = <T extends z.ZodType>(v: T) =>
  z.object(Object.fromEntries(MetricName.options.map((m) => [m, v])) as Record<MetricNameT, T>);

export const MetricWeights = perMetric(z.number().nonnegative());
export type MetricWeights = z.infer<typeof MetricWeights>;

/** Thresholds used while the baseline is provisional (< minSamples): the "typical |x|" and its spread. */
export const ProvisionalThreshold = z.object({ median: z.number().nonnegative(), mad: z.number().positive() });
export const ProvisionalThresholds = perMetric(ProvisionalThreshold);
export type ProvisionalThresholds = z.infer<typeof ProvisionalThresholds>;

export const CoachConfig = z.object({
  schemaVersion: z.literal(1),
  /** The player Coach analyses ("me"). null until the user sets it. */
  riotId: RiotId.nullable(),
  engagement: z.object({
    /** View-cone half angle in degrees. Default ≈ half of VALORANT's 103° horizontal FOV. */
    viewConeHalfAngleDeg: z.number().positive().max(90),
    maxRangeCm: z.number().positive(),
    /** Candidate confirmed if a shot or damage between us happens within this window. */
    confirmWindowMs: z.number().int().positive(),
    /** Engagement ends after this long with no shots or damage. */
    quietEndMs: z.number().int().positive(),
    /** Teammate kill within this window after my death = traded. */
    tradeWindowMs: z.number().int().positive(),
    /** 2D wall check from where players walked this match (an enemy behind a wall is not "seen"). */
    wallCheck: z.boolean(),
  }),
  thresholds: z.object({
    /** yaw_err must cross zero by more than this to count as an overshoot. */
    overshootDeg: z.number().nonnegative(),
    /** Run speed with a gun out (cm/s); the moving-shot cut-off is a share of it. */
    runSpeedCmS: z.number().positive(),
    /** A shot counts as moving above this share of run speed (VALORANT's accuracy dead zone ≈ 25%). */
    movingSpeedShare: z.number().min(0).max(1),
    /** Vertical crosshair error (deg) still counted as head level. */
    headLevelDeg: z.number().positive(),
    /** Crosshair error (deg) at which aim counts as settled on the enemy. */
    settleDeg: z.number().positive(),
    /** Time-to-damage at or above this (ms) is left out of the baseline, as Leetify does: not a duel reaction. */
    ttdMaxMs: z.number().int().positive(),
    provisional: ProvisionalThresholds,
  }),
  weights: z.object({
    metrics: MetricWeights,
    outcome: z.object({
      lost: z.number().nonnegative(),
      traded: z.number().nonnegative(),
      won: z.number().nonnegative(),
      disengaged: z.number().nonnegative(),
    }),
  }),
  baseline: z.object({
    window: z.number().int().positive(),
    minSamples: z.number().int().positive(),
  }),
  report: z.object({
    topClips: z.number().int().min(1).max(10),
    maxTokens: z.number().int().positive(),
  }),
  vrfkit: z.object({
    timeoutMs: z.number().int().positive(),
    memCapMb: z.number().int().positive(),
  }),
  viewer: z.object({
    loopPreMs: z.number().int().nonnegative(),
    loopPostMs: z.number().int().nonnegative(),
    speeds: z.array(z.number().positive()).min(1),
  }),
  demos: z.object({
    /** null = default %LOCALAPPDATA%\VALORANT\Saved\Demos. */
    folder: z.string().nullable(),
    autoConvert: z.boolean(),
  }),
  /** null = auto-detect (registry / default install dir), else ask once. */
  openVaimPath: z.string().nullable(),
  ui: z.object({
    /** Restyle openVaim's own screens at runtime (never touches its files). */
    skin: z.boolean(),
    motion: UiMotion,
  }),
});
export type CoachConfig = z.infer<typeof CoachConfig>;

export const DEFAULT_CONFIG: CoachConfig = {
  schemaVersion: 1,
  riotId: null,
  engagement: {
    viewConeHalfAngleDeg: 51.5,
    maxRangeCm: 5000,
    confirmWindowMs: 3000,
    quietEndMs: 1500,
    tradeWindowMs: 3000,
    wallCheck: true,
  },
  thresholds: {
    overshootDeg: 1.5,
    runSpeedCmS: 540,
    movingSpeedShare: 0.25,
    headLevelDeg: 1.5,
    settleDeg: 2,
    ttdMaxMs: 1000,
    provisional: {
      xhair_yaw_err: { median: 4, mad: 3 },
      xhair_pitch_err: { median: 2, mad: 1.5 },
      flick_err: { median: 3, mad: 2 },
      overshoot: { median: 0.5, mad: 1 },
      t_first_shot: { median: 350, mad: 120 },
      t_first_dmg: { median: 450, mad: 150 },
      moving_shot_share: { median: 0.1, mad: 0.1 },
      off_head_share: { median: 0.3, mad: 0.2 },
      settle_ms: { median: 250, mad: 100 },
    },
  },
  weights: {
    metrics: {
      xhair_yaw_err: 1.0,
      xhair_pitch_err: 1.0,
      flick_err: 0.8,
      overshoot: 0.7,
      t_first_shot: 0.8,
      t_first_dmg: 0.5,
      moving_shot_share: 0.9,
      off_head_share: 0.8,
      settle_ms: 0.6,
    },
    outcome: { lost: 1.0, traded: 0.7, won: 0.3, disengaged: 0.3 },
  },
  baseline: { window: 200, minSamples: 30 },
  report: { topClips: 3, maxTokens: 600 },
  vrfkit: { timeoutMs: 120_000, memCapMb: 2048 },
  viewer: { loopPreMs: 2000, loopPostMs: 1000, speeds: [0.25, 0.5, 1] },
  demos: { folder: null, autoConvert: true },
  openVaimPath: null,
  ui: { skin: true, motion: "full" },
};

/** Parse a user config file, filling missing sections from defaults. */
export function parseConfig(input: unknown): CoachConfig {
  const raw = (input && typeof input === "object" ? input : {}) as Record<string, unknown>;
  const merged = deepMerge(DEFAULT_CONFIG as unknown as Record<string, unknown>, raw);
  return CoachConfig.parse(merged);
}

function deepMerge(base: Record<string, unknown>, over: Record<string, unknown>): Record<string, unknown> {
  const out: Record<string, unknown> = { ...base };
  for (const [k, v] of Object.entries(over)) {
    const b = base[k];
    out[k] =
      v && typeof v === "object" && !Array.isArray(v) && b && typeof b === "object" && !Array.isArray(b)
        ? deepMerge(b as Record<string, unknown>, v as Record<string, unknown>)
        : v;
  }
  return out;
}

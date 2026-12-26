import { z } from "zod";

/**
 * Scored engagement metrics.
 * Signs (§6): xhair_yaw_err > 0 = crosshair LEFT of target; xhair_pitch_err > 0 = crosshair LOW.
 */
export const MetricName = z.enum([
  "xhair_yaw_err",
  "xhair_pitch_err",
  "flick_err",
  "overshoot",
  "t_first_shot",
  "t_first_dmg",
  "moving_shot_share",
  "off_head_share",
  "settle_ms",
]);
export type MetricName = z.infer<typeof MetricName>;
export const METRIC_NAMES = MetricName.options;

export const MetricUnit = z.enum(["deg", "ms", "share"]);
export type MetricUnit = z.infer<typeof MetricUnit>;

export const METRIC_UNITS: Record<MetricName, MetricUnit> = {
  xhair_yaw_err: "deg",
  xhair_pitch_err: "deg",
  flick_err: "deg",
  overshoot: "deg",
  t_first_shot: "ms",
  t_first_dmg: "ms",
  moving_shot_share: "share",
  off_head_share: "share",
  settle_ms: "ms",
};

export const FirstBullet = z.enum(["head", "body", "leg", "miss"]);
export type FirstBullet = z.infer<typeof FirstBullet>;

/** traded = a teammate killed the enemy ≤ tradeWindowMs after I died. */
export const Outcome = z.enum(["won", "lost", "traded", "disengaged"]);
export type Outcome = z.infer<typeof Outcome>;

/** Metric values for one engagement. null = not measurable (e.g. no shot fired). */
export const MetricValues = z.object({
  xhair_yaw_err: z.number().nullable(),
  xhair_pitch_err: z.number().nullable(),
  flick_err: z.number().nullable(),
  /** Magnitude of the overshoot in deg; 0 when yaw_err did not change sign beyond the threshold. */
  overshoot: z.number().nonnegative().nullable(),
  t_first_shot: z.number().nonnegative().nullable(),
  t_first_dmg: z.number().nonnegative().nullable(),
  moving_shot_share: z.number().min(0).max(1).nullable(),
  /** Share of my aim samples from first sight to the first shot with |pitch error| above the head-level band. */
  off_head_share: z.number().min(0).max(1).nullable(),
  /** ms from first sight until the crosshair settles on the enemy (near and no longer turning); null if it never does. */
  settle_ms: z.number().nonnegative().nullable(),
});
export type MetricValues = z.infer<typeof MetricValues>;

/** Rolling robust baseline for one metric (median + MAD of |x| over the last N engagements). */
export const MetricBaseline = z.object({
  metric: MetricName,
  median: z.number(),
  mad: z.number().nonnegative(),
  n: z.number().int().nonnegative(),
  /** true when n < config.baseline.minSamples; config thresholds are used instead. */
  provisional: z.boolean(),
});
export type MetricBaseline = z.infer<typeof MetricBaseline>;

export const Baseline = z.object({
  updatedAt: z.number().int().nonnegative(),
  metrics: z.array(MetricBaseline),
});
export type Baseline = z.infer<typeof Baseline>;

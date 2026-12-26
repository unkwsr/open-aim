import {
  METRIC_NAMES,
  type Baseline,
  type Engagement,
  type MetricBaseline,
  type MetricName,
} from "@vaim-coach/contracts";
import type { Settings } from "./settings.js";
import { mad, median } from "./stats.js";

/** MAD → σ for normally distributed data. */
const MAD_TO_SIGMA = 1.4826;

/**
 * Rolling median + MAD of |x| per metric over the last `window` engagements
 * (history first, oldest → newest, then this match). A metric with fewer
 * than `baseline_min_n` values is provisional and scores against the config
 * thresholds instead.
 */
export function computeBaseline(history: readonly Engagement[], cfg: Settings, updatedAt: number): Baseline {
  const recent = history.slice(-cfg.baseline.window);
  const metrics: MetricBaseline[] = METRIC_NAMES.map((m) => {
    const xs = recent.map((e) => e.metrics[m]).filter((v): v is number => v !== null).map(Math.abs);
    const provisional = xs.length < cfg.baseline.minSamples;
    const fallback = cfg.thresholds.provisional[m];
    return {
      metric: m,
      n: xs.length,
      median: provisional ? fallback.median : (median(xs) ?? fallback.median),
      mad: provisional ? fallback.mad : (mad(xs) ?? fallback.mad),
      provisional,
    };
  });
  return { updatedAt, metrics };
}

export interface ScoredEngagement {
  engagement: Engagement;
  score: number;
  dominant: MetricName | null;
  /** z of each metric (null when not measured) */
  z: Record<MetricName, number | null>;
}

export function zScore(value: number, b: MetricBaseline, cfg: Settings): number {
  // A MAD of 0 (all identical) would divide by zero; fall back to the provisional spread.
  const spread = b.mad > 0 ? b.mad : cfg.thresholds.provisional[b.metric].mad;
  const sigma = MAD_TO_SIGMA * spread;
  return (Math.abs(value) - b.median) / sigma;
}

/**
 *   z_m        = (|x_m| − median|x_m|) / (1.4826 · MAD_m)
 *   clip_score = outcome_w · Σ_m w_m · max(0, z_m)
 *   dominant   = argmax_m w_m · max(0, z_m)
 */
export function scoreEngagement(e: Engagement, baseline: Baseline, cfg: Settings): ScoredEngagement {
  const byMetric = new Map(baseline.metrics.map((b) => [b.metric, b]));
  const z = {} as Record<MetricName, number | null>;
  let sum = 0;
  let dominant: MetricName | null = null;
  let best = 0;
  for (const m of METRIC_NAMES) {
    const v = e.metrics[m];
    const b = byMetric.get(m);
    if (v === null || !b) {
      z[m] = null;
      continue;
    }
    const zm = zScore(v, b, cfg);
    z[m] = zm;
    const term = cfg.weights.metrics[m] * Math.max(0, zm);
    sum += term;
    if (term > best) {
      best = term;
      dominant = m;
    }
  }
  return { engagement: e, score: cfg.weights.outcome[e.outcome] * sum, dominant, z };
}

/**
 * Top N by score with different dominant metrics (3 different lessons), then
 * filled by score if fewer distinct ones exist. Ties go to the earlier round,
 * then the earlier time. Engagements with score 0 are never picked.
 */
export function pickTop(scored: readonly ScoredEngagement[], n = 3): ScoredEngagement[] {
  const ranked = scored
    .filter((s) => s.score > 0 && s.dominant !== null)
    .sort(
      (a, b) =>
        b.score - a.score ||
        a.engagement.round - b.engagement.round ||
        a.engagement.replayMs - b.engagement.replayMs ||
        a.engagement.id.localeCompare(b.engagement.id),
    );
  const picked: ScoredEngagement[] = [];
  const seen = new Set<MetricName>();
  for (const s of ranked) {
    if (picked.length >= n) break;
    if (s.dominant && !seen.has(s.dominant)) {
      picked.push(s);
      seen.add(s.dominant);
    }
  }
  for (const s of ranked) {
    if (picked.length >= n) break;
    if (!picked.includes(s)) picked.push(s);
  }
  return picked.sort((a, b) => ranked.indexOf(a) - ranked.indexOf(b));
}

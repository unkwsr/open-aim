// Aim round storage, kept small and bounded.
// - Compact JSON: targets stored as positional arrays (TARGET_KEYS), values quantized (1 decimal for
//   ms/deg/m/deg·s⁻¹, 2 for ratios), null/undefined dropped on write and put back (as null) on read where the
//   contract requires the key.
// - Rollup: only the newest KEEP_DETAILED rounds that are also under DETAIL_MAX_AGE_MS old keep their targets.
//   Older ones keep every round-level field plus a RoundSummary (the metric values and bias sums the profile uses).
// - Hard cap: MAX_ROUNDS rounds in all, oldest deleted first.
// Measured (aim-retention.test.ts, a native round with 40 v2 targets): 22.4 KB as received → 4.3 KB compact;
// rolled up (round + summary) 0.57 KB. Worst case ≈ 500 × 4.3 KB + 19,500 × 0.57 KB ≈ 13 MB of JSON (less on disk:
// DuckDB compresses).
import { AimRound, AimTarget } from "@vaim-coach/contracts";
import { q1, q2 } from "./aim-profile.js";

export const KEEP_DETAILED = 500;
export const DETAIL_MAX_AGE_MS = 90 * 24 * 60 * 60 * 1000;
export const MAX_ROUNDS = 20_000;
/** Retention runs after this many stored rounds (and once at startup). */
export const PRUNE_EVERY = 50;

export interface RetentionLimits { keepDetailed: number; maxAgeMs: number; maxRounds: number }
export const RETENTION: RetentionLimits = { keepDetailed: KEEP_DETAILED, maxAgeMs: DETAIL_MAX_AGE_MS, maxRounds: MAX_ROUNDS };

const RATIO_KEYS = new Set(["straightness", "onTarget"]);
/**
 * Stored target = array of values in this order (null where unmeasured, trailing nulls dropped), so key names are
 * not repeated per target. Append-only: a new contract field goes at the end and old rows still read.
 */
export const TARGET_KEYS = Object.keys(AimTarget.shape) as (keyof AimTarget)[];

/** One target as stored: quantized values, positional. */
function compactTarget(t: AimTarget): unknown[] {
  const out = TARGET_KEYS.map((k) => {
    const v = t[k];
    if (v === null || v === undefined) return null;
    return typeof v === "number" && !Number.isInteger(v) ? (RATIO_KEYS.has(k) ? q2(v) : q1(v)) : v;
  });
  while (out.length && out[out.length - 1] === null) out.pop();
  return out;
}

/** The round as stored (JSON text): targets positional and quantized, null keys dropped. */
export function compactRound(r: AimRound): string {
  const out: Record<string, unknown> = {};
  for (const [k, v] of Object.entries(r)) if (v !== null && v !== undefined) out[k] = v;
  out["targets"] = r.targets.map(compactTarget);
  return JSON.stringify(out);
}

/** Keys the contract requires (nullable but not optional): put back as null when the compact form dropped them. */
const required = (shape: Record<string, { safeParse(v: unknown): { success: boolean } }>) =>
  Object.keys(shape).filter((k) => !shape[k]?.safeParse(undefined).success);
const ROUND_REQUIRED = required(AimRound.shape);
const TARGET_REQUIRED = required(AimTarget.shape);
const fill = (o: Record<string, unknown>, keys: readonly string[]) => {
  for (const k of keys) if (!(k in o)) o[k] = null;
  return o;
};

function expandTarget(t: unknown): Record<string, unknown> {
  if (!Array.isArray(t)) return fill({ ...(t as Record<string, unknown>) }, TARGET_REQUIRED); // rows from before v3
  const o: Record<string, unknown> = {};
  TARGET_KEYS.forEach((k, i) => { if (t[i] !== null && t[i] !== undefined) o[k] = t[i]; });
  return fill(o, TARGET_REQUIRED);
}

/** A stored round back as a contract AimRound. */
export function expandRound(raw: unknown): AimRound {
  const o = { ...(raw as Record<string, unknown>) };
  fill(o, ROUND_REQUIRED);
  o["targets"] = Array.isArray(o["targets"]) ? o["targets"].map(expandTarget) : [];
  return AimRound.parse(o);
}

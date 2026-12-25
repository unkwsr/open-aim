import type { Calibration as CalibrationContract } from "@vaim-coach/contracts";
import type { MatchData } from "./ingest/types.js";
import { median } from "./stats.js";
import { INTERNAL } from "./settings.js";
import type { Track } from "./tracks.js";

export interface Calibration {
  /** Eye height above the pawn origin, cm. */
  eye_z: number;
  /** Head height above the pawn origin, standing / crouched, cm. */
  head_z_standing: number;
  head_z_crouched: number;
  eye_samples: number;
  head_samples: number;
  source: "data" | "default" | "mixed";
}


/**
 * Data-driven offsets:
 *  - eye  = median(damage.origin.z − shooter_pos.z) over my damage events
 *  - head = median(impact.z − victim_pos.z) over head hits, all players
 * Only the vertical component is used: the horizontal origin offset rotates
 * with the view and is a few cm, below what the cone or the metrics resolve.
 */
export function calibrate(
  match: MatchData,
  tracks: Map<string, Track>,
  me: string,
): Calibration {
  const eye: number[] = [];
  const head: number[] = [];
  for (const d of match.damage) {
    if (d.damager_subject === me && d.origin) {
      const p = tracks.get(me)?.at(d.time_ms);
      if (p) eye.push(d.origin.z - p.pos.z);
    }
    if (d.victim_subject && d.impact && isHead(d.bone)) {
      const p = tracks.get(d.victim_subject)?.at(d.time_ms);
      if (p) head.push(d.impact.z - p.pos.z);
    }
  }
  const min = INTERNAL.minCalibrationSamples;
  const eyeZ = (eye.length >= min ? median(eye) : null) ?? INTERNAL.defaultEyeZ;

  let standing: number = INTERNAL.defaultHeadZ;
  let crouched: number = INTERNAL.defaultHeadZ;
  if (head.length >= min) {
    const [lo, hi] = twoMeans(head);
    const mLo = median(lo) ?? standing;
    const mHi = median(hi) ?? standing;
    if (lo.length >= min && hi.length >= min && mHi - mLo >= INTERNAL.crouchSplitCm) {
      standing = mHi;
      crouched = mLo;
    } else {
      standing = crouched = median(head) ?? standing;
    }
  }
  const eyeData = eye.length >= min;
  const headData = head.length >= min;
  return {
    eye_z: eyeZ,
    head_z_standing: standing,
    head_z_crouched: crouched,
    eye_samples: eye.length,
    head_samples: head.length,
    source: eyeData && headData ? "data" : eyeData || headData ? "mixed" : "default",
  };
}

/** Contract shape for the data layer (offsets as [x, y, z] cm). */
export function calibrationContract(matchId: string, c: Calibration): CalibrationContract {
  return {
    matchId,
    eyeOffset: [0, 0, c.eye_z],
    headOffsetStanding: [0, 0, c.head_z_standing],
    headOffsetCrouched: c.head_z_crouched === c.head_z_standing ? null : [0, 0, c.head_z_crouched],
    samples: { eye: c.eye_samples, head: c.head_samples },
  };
}

export function isHead(bone: string | null): boolean {
  return bone !== null && /head|neck/i.test(bone);
}

/** 1-D k-means with k=2; returns [lower cluster, upper cluster]. */
function twoMeans(values: number[]): [number[], number[]] {
  const s = [...values].sort((a, b) => a - b);
  let c0 = s[0] ?? 0;
  let c1 = s[s.length - 1] ?? 0;
  let lo: number[] = [];
  let hi: number[] = [];
  for (let iter = 0; iter < 20; iter++) {
    lo = [];
    hi = [];
    for (const v of s) (Math.abs(v - c0) <= Math.abs(v - c1) ? lo : hi).push(v);
    const n0 = lo.length ? lo.reduce((a, b) => a + b, 0) / lo.length : c0;
    const n1 = hi.length ? hi.reduce((a, b) => a + b, 0) / hi.length : c1;
    if (n0 === c0 && n1 === c1) break;
    c0 = n0;
    c1 = n1;
  }
  return [lo, hi];
}

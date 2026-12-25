/** Positions of a whole match as one float32 block: rows of t, x, y, z, yaw, pitch per player, sorted by time. */
import type { Vec3 } from "@vaim-coach/contracts";
import type { Pose } from "../interp.js";

export const ROW = 6;
/** No pose across a longer hole: the pawn was not replicated. */
const MAX_GAP_MS = 250;

const wrap = (a: number) => {
  const r = ((a % 360) + 360) % 360;
  return r > 180 ? r - 360 : r;
};

export interface MotionRange {
  guid: string;
  /** First row and number of rows in the block. */
  from: number;
  rows: number;
}

export class Motion {
  private readonly ranges: Map<string, MotionRange>;

  constructor(
    private readonly v: Float32Array,
    ranges: MotionRange[],
  ) {
    for (const r of ranges) if ((r.from + r.rows) * ROW > v.length) throw new Error("motion data is cut short");
    this.ranges = new Map(ranges.map((r) => [r.guid, r]));
  }

  poseAt(guid: string, t: number): Omit<Pose, "alive"> | null {
    const r = this.ranges.get(guid);
    if (!r) return null;
    const { v } = this;
    let lo = r.from;
    let hi = r.from + r.rows - 1;
    let i = -1;
    while (lo <= hi) {
      const mid = (lo + hi) >> 1;
      if ((v[mid * ROW] ?? Infinity) <= t) {
        i = mid;
        lo = mid + 1;
      } else hi = mid - 1;
    }
    if (i < 0) return null;
    const at = (row: number, k: number) => v[row * ROW + k] ?? 0;
    const last = i + 1 >= r.from + r.rows;
    const gap = last ? Infinity : at(i + 1, 0) - at(i, 0);
    if (gap > MAX_GAP_MS && t - at(i, 0) > MAX_GAP_MS / 2) return null;
    const f = gap > MAX_GAP_MS || gap === 0 ? 0 : (t - at(i, 0)) / gap;
    const j = last ? i : i + 1;
    const mix = (k: number) => at(i, k) + (at(j, k) - at(i, k)) * f;
    const turn = (k: number) => at(i, k) + wrap(at(j, k) - at(i, k)) * f;
    const pos: Vec3 = [mix(1), mix(2), mix(3)];
    return { pos, yaw: turn(4), pitch: wrap(turn(5)) };
  }
}

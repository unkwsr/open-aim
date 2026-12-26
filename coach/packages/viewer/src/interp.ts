import type { AimRays, RoundTrack, TrackSample, Vec3 } from "@vaim-coach/contracts";

export interface Pose {
  pos: Vec3;
  /** deg, grows to the right */
  yaw: number;
  /** deg, as stored in the track */
  pitch: number;
  alive: boolean;
}

const wrap = (a: number) => {
  const r = (((a % 360) + 360) % 360);
  return r > 180 ? r - 360 : r;
};
const lerp = (a: number, b: number, f: number) => a + (b - a) * f;
const lerpAngle = (a: number, b: number, f: number) => a + wrap(b - a) * f;

/** Index of the last element with t <= time, or -1. */
export function floorIndex<T extends { t: number }>(list: readonly T[], time: number): number {
  let lo = 0;
  let hi = list.length - 1;
  let ans = -1;
  while (lo <= hi) {
    const mid = (lo + hi) >> 1;
    if ((list[mid]?.t ?? Infinity) <= time) {
      ans = mid;
      lo = mid + 1;
    } else hi = mid - 1;
  }
  return ans;
}

/** Per-player, time-sorted samples of one round with interpolated lookups. */
export class TrackIndex {
  private readonly byGuid = new Map<string, TrackSample[]>();
  private readonly rays: AimRays[];

  constructor(
    track: RoundTrack,
    rays: readonly AimRays[] = [],
    private readonly maxGapMs = 250,
  ) {
    for (const s of track.samples) {
      let list = this.byGuid.get(s.guid);
      if (!list) this.byGuid.set(s.guid, (list = []));
      list.push(s);
    }
    for (const list of this.byGuid.values()) list.sort((a, b) => a.t - b.t);
    this.rays = [...rays].sort((a, b) => a.t - b.t);
  }

  /**
   * Pose at `t`, linearly interpolated. null before the first sample, after the
   * last one + maxGap, or inside a gap longer than maxGap (pawn not replicated).
   */
  poseAt(guid: string, t: number): Pose | null {
    const list = this.byGuid.get(guid);
    if (!list) return null;
    const i = floorIndex(list, t);
    const a = list[i];
    if (!a) return null;
    const b = list[i + 1];
    if (!b) return t - a.t <= this.maxGapMs ? { pos: a.pos, yaw: a.yaw, pitch: a.pitch, alive: a.alive } : null;
    const gap = b.t - a.t;
    if (gap > this.maxGapMs) {
      return t - a.t <= this.maxGapMs / 2 ? { pos: a.pos, yaw: a.yaw, pitch: a.pitch, alive: a.alive } : null;
    }
    const f = gap === 0 ? 0 : (t - a.t) / gap;
    return {
      pos: [lerp(a.pos[0], b.pos[0], f), lerp(a.pos[1], b.pos[1], f), lerp(a.pos[2], b.pos[2], f)],
      yaw: ((lerpAngle(a.yaw, b.yaw, f) % 360) + 360) % 360,
      pitch: lerpAngle(a.pitch, b.pitch, f),
      alive: a.alive && (f < 1 || b.alive),
    };
  }

  /** Nearest aim/head ray within `toleranceMs`, else null. */
  raysAt(t: number, toleranceMs = 100): AimRays | null {
    const i = floorIndex(this.rays, t);
    const cands = [this.rays[i], this.rays[i + 1]].filter((r): r is AimRays => !!r);
    let best: AimRays | null = null;
    for (const r of cands) if (Math.abs(r.t - t) <= toleranceMs && (!best || Math.abs(r.t - t) < Math.abs(best.t - t))) best = r;
    return best;
  }
}

/**
 * Signed aim error from the two rays signs:
 * yaw > 0 = crosshair LEFT of the head, pitch > 0 = crosshair LOW.
 */
export function rayError(r: AimRays): { yaw: number; pitch: number } {
  const dx = r.enemyHead[0] - r.eye[0];
  const dy = r.enemyHead[1] - r.eye[1];
  const dz = r.enemyHead[2] - r.eye[2];
  const tYaw = (Math.atan2(dy, dx) * 180) / Math.PI;
  const tPitch = (Math.atan2(dz, Math.hypot(dx, dy)) * 180) / Math.PI;
  const [ax, ay, az] = r.aimDir;
  const aYaw = (Math.atan2(ay, ax) * 180) / Math.PI;
  const aPitch = (Math.atan2(az, Math.hypot(ax, ay)) * 180) / Math.PI;
  return { yaw: wrap(tYaw - aYaw), pitch: tPitch - aPitch };
}

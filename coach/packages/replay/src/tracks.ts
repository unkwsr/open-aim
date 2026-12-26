import { lerpAngle, wrapDeg } from "./geometry.js";
import type { MatchData, MovementRow, Vec3 } from "./ingest/types.js";

export interface Pose {
  pos: Vec3;
  yaw: number;
  /** raw vrfkit pitch ([0,360), >180 = down) */
  pitch: number;
  hspeed: number;
}

/** Column-oriented, time-sorted movement of one player. */
export class Track {
  readonly t: Float64Array;
  private readonly x: Float64Array;
  private readonly y: Float64Array;
  private readonly z: Float64Array;
  private readonly yaw: Float64Array;
  private readonly pitch: Float64Array;
  private readonly hs: Float64Array;

  constructor(rows: MovementRow[]) {
    const sorted = [...rows].sort((a, b) => a.time_ms - b.time_ms);
    const n = sorted.length;
    this.t = new Float64Array(n);
    this.x = new Float64Array(n);
    this.y = new Float64Array(n);
    this.z = new Float64Array(n);
    this.yaw = new Float64Array(n);
    this.pitch = new Float64Array(n);
    this.hs = new Float64Array(n);
    sorted.forEach((r, i) => {
      this.t[i] = r.time_ms;
      this.x[i] = r.pos_x;
      this.y[i] = r.pos_y;
      this.z[i] = r.pos_z;
      this.yaw[i] = r.yaw;
      this.pitch[i] = r.pitch;
      this.hs[i] = Math.hypot(r.vel_x, r.vel_y);
    });
  }

  get length(): number {
    return this.t.length;
  }

  /** Index of the last sample with t <= time, or -1. */
  private floor(time: number): number {
    let lo = 0;
    let hi = this.t.length - 1;
    let ans = -1;
    while (lo <= hi) {
      const mid = (lo + hi) >> 1;
      if ((this.t[mid] ?? 0) <= time) {
        ans = mid;
        lo = mid + 1;
      } else hi = mid - 1;
    }
    return ans;
  }

  /**
   * Pose at `time`, linearly interpolated. Returns null outside the track or
   * across a gap longer than `maxGapMs` (pawn not replicated, e.g. dead).
   */
  at(time: number, maxGapMs = 250): Pose | null {
    const i = this.floor(time);
    if (i < 0) return null;
    if (this.t[i] === time || i === this.t.length - 1) {
      if (time - (this.t[i] ?? 0) > maxGapMs) return null;
      return this.sample(i);
    }
    const j = i + 1;
    const t0 = (this.t[i] ?? 0);
    const t1 = (this.t[j] ?? 0);
    if (t1 - t0 > maxGapMs) return time - t0 <= maxGapMs / 2 ? this.sample(i) : null;
    const f = (time - t0) / (t1 - t0);
    const l = (a: Float64Array) => (a[i] ?? 0) + ((a[j] ?? 0) - (a[i] ?? 0)) * f;
    return {
      pos: { x: l(this.x), y: l(this.y), z: l(this.z) },
      yaw: ((lerpAngle((this.yaw[i] ?? 0), (this.yaw[j] ?? 0), f) % 360) + 360) % 360,
      pitch: ((lerpAngle(wrapDeg((this.pitch[i] ?? 0)), wrapDeg((this.pitch[j] ?? 0)), f) % 360) + 360) % 360,
      hspeed: l(this.hs),
    };
  }

  private sample(i: number): Pose {
    return {
      pos: { x: (this.x[i] ?? 0), y: (this.y[i] ?? 0), z: (this.z[i] ?? 0) },
      yaw: (this.yaw[i] ?? 0),
      pitch: (this.pitch[i] ?? 0),
      hspeed: (this.hs[i] ?? 0),
    };
  }

  /** Sample times within [from, to]. */
  timesBetween(from: number, to: number): number[] {
    const out: number[] = [];
    let i = Math.max(0, this.floor(from));
    for (; i < this.t.length && (this.t[i] ?? 0) <= to; i++) if ((this.t[i] ?? 0) >= from) out.push((this.t[i] ?? 0));
    return out;
  }
}

/** subject → Track, merging all of a player's pawns. */
export function buildTracks(match: MatchData): Map<string, Track> {
  const owner = new Map<number, string>();
  for (const p of match.players) for (const g of p.character_net_guids) owner.set(g, p.subject);
  const rows = new Map<string, MovementRow[]>();
  for (const r of match.movement) {
    const s = owner.get(r.character_net_guid);
    if (!s) continue;
    let list = rows.get(s);
    if (!list) rows.set(s, (list = []));
    list.push(r);
  }
  const out = new Map<string, Track>();
  for (const [s, list] of rows) out.set(s, new Track(list));
  return out;
}

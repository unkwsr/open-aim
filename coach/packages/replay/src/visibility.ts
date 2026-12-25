import type { MatchData, SpottedEvent, Vec3 } from "./ingest/types.js";
import { Walls } from "./raycast.js";
import type { Settings } from "./settings.js";

/**
 * Can `viewer` see `target` at time t? true / false / null (unknown).
 *
 * Two sources, best first:
 * 1. The game's own death reveal (`SoundTheAlarm.SpottedCharactersOnDeath`):
 *    when I die, the game lists the enemies I had in sight. Positive evidence
 *    only, and only at the moment of my death.
 * 2. Walls, best first: a 3D raycast against the map's collision triangles
 *    (`walls`, replay cm) when the caller has them. Else a 2D occupancy grid
 *    of every spot any player stood on this match: a line that crosses a long
 *    stretch nobody ever walked runs through a wall (no height, a cheap filter).
 * 3. Smokes: a line through a standing smoke is not seen.
 *    The idea comes from vrf-replay's radar-grid sight model (own code).
 */
export interface Visibility {
  seen(t: number, viewer: string, target: Vec3, targetSubject: string): boolean | null;
}

export const VIS = {
  /** Grid cell size (cm). */
  cellCm: 50,
  /** A line blocked by at least this much never-walked ground (cm) is behind a wall. */
  minWallRunCm: 150,
  /** Below this many walked cells the match is too sparse to trust the grid (≈ 500 m²). */
  minWalkedCells: 2000,
  /** Share of a smoke's radius that really blocks the view. */
  smokeCore: 0.9,
  /** A death reveal belongs to a death within this window (ms). */
  alarmWindowMs: 200,
} as const;

/** Every 2D cell (cellCm) any pawn stood on, grown by one cell. */
export class WalkGrid {
  private readonly cells = new Set<number>();
  readonly walked: number;

  constructor(points: Iterable<{ x: number; y: number }>, readonly cellCm: number = VIS.cellCm) {
    const raw = new Set<number>();
    for (const p of points) raw.add(this.key(Math.floor(p.x / cellCm), Math.floor(p.y / cellCm)));
    this.walked = raw.size;
    for (const k of raw) {
      const [i, j] = this.unkey(k);
      for (let di = -1; di <= 1; di++) for (let dj = -1; dj <= 1; dj++) this.cells.add(this.key(i + di, j + dj));
    }
  }

  private key(i: number, j: number): number {
    // Maps fit in ±1,000,000 cm; offset into a positive 2^16 grid.
    return (i + 32768) * 65536 + (j + 32768);
  }

  private unkey(k: number): [number, number] {
    return [Math.floor(k / 65536) - 32768, (k % 65536) - 32768];
  }

  walkable(x: number, y: number): boolean {
    return this.cells.has(this.key(Math.floor(x / this.cellCm), Math.floor(y / this.cellCm)));
  }

  /** Longest run (cm) of never-walked ground on the segment a → b. */
  longestGap(a: { x: number; y: number }, b: { x: number; y: number }): number {
    const len = Math.hypot(b.x - a.x, b.y - a.y);
    const step = this.cellCm / 2;
    const n = Math.max(1, Math.ceil(len / step));
    let run = 0;
    let best = 0;
    for (let i = 0; i <= n; i++) {
      const f = i / n;
      if (this.walkable(a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f)) run = 0;
      else best = Math.max(best, (run += len / n));
    }
    return best;
  }

  blocked(a: { x: number; y: number }, b: { x: number; y: number }, minRunCm: number = VIS.minWallRunCm): boolean {
    return this.longestGap(a, b) >= minRunCm;
  }
}

/** Does the line a→b pass through the smoke ball? Slightly smaller than drawn: the edge can be seen through. */
export function throughSmoke(a: Vec3, b: Vec3, s: { x: number; y: number; z: number; size: number }): boolean {
  const d = { x: b.x - a.x, y: b.y - a.y, z: b.z - a.z };
  const len2 = d.x * d.x + d.y * d.y + d.z * d.z;
  const f = len2 ? Math.min(1, Math.max(0, ((s.x - a.x) * d.x + (s.y - a.y) * d.y + (s.z - a.z) * d.z) / len2)) : 0;
  return Math.hypot(a.x + d.x * f - s.x, a.y + d.y * f - s.y, a.z + d.z * f - s.z) < s.size * VIS.smokeCore;
}

export interface VisibilityInput {
  match: MatchData;
  /** subject → their eye position at t (null when not replicated). */
  eyeAt: (subject: string, t: number) => Vec3 | null;
  /** subjects whose deaths the death reveal is attributed to, and their death times. */
  deaths: Map<string, number[]>;
  cfg: Settings;
  /** Map collision triangles (9 numbers each, replay cm, Z up). Missing or empty: walk grid. */
  walls?: Float32Array | null | undefined;
}

export function buildVisibility({ match, eyeAt, deaths, cfg, walls }: VisibilityInput): Visibility {
  const guidOwner = new Map<number, string>();
  for (const p of match.players) for (const g of p.character_net_guids) guidOwner.set(g, p.subject);

  const ray = cfg.engagement.wallCheck && walls && walls.length >= 9 ? new Walls(walls) : null;
  const grid = cfg.engagement.wallCheck && !ray ? new WalkGrid(match.movement.map((r) => ({ x: r.pos_x, y: r.pos_y }))) : null;
  const useGrid = grid !== null && grid.walked >= VIS.minWalkedCells;

  const smokes = (match.zones ?? []).filter((z) => z.kind === "smoke");

  // A reveal is attributed to a death only when exactly one death is that close to it.
  const allDeaths = [...deaths.entries()].flatMap(([s, ts]) => ts.map((t) => ({ s, t })));
  const reveals = new Map<string, { t: number; seen: Set<string> }[]>();
  for (const ev of match.spotted ?? []) {
    const near = allDeaths.filter((d) => Math.abs(d.t - ev.time_ms) <= VIS.alarmWindowMs);
    const only = near.length === 1 ? near[0] : undefined;
    if (!only) continue;
    const seen = new Set(ev.characters.flatMap((g) => guidOwner.get(g) ?? []));
    let list = reveals.get(only.s);
    if (!list) reveals.set(only.s, (list = []));
    list.push({ t: only.t, seen });
  }

  return {
    seen(t, viewer, target, targetSubject) {
      for (const r of reveals.get(viewer) ?? []) {
        if (Math.abs(r.t - t) <= VIS.alarmWindowMs && r.seen.has(targetSubject)) return true;
      }
      const eye = eyeAt(viewer, t);
      if (!eye) return null;
      if (smokes.some((s) => t >= s.start_ms && t < s.end_ms && throughSmoke(eye, target, s))) return false;
      if (ray) return !ray.blocked(eye, target);
      if (!useGrid || !grid) return null;
      return !grid.blocked(eye, target);
    },
  };
}

/** Parse the death-reveal rows (fields.parquet) into one event per RPC. */
export function groupSpotted(rows: { time_ms: number; packet_id: number; guid: number | null }[]): SpottedEvent[] {
  const by = new Map<string, SpottedEvent>();
  for (const r of rows) {
    if (r.guid === null || !Number.isFinite(r.guid) || r.guid <= 0) continue;
    const k = `${r.time_ms}:${r.packet_id}`;
    let ev = by.get(k);
    if (!ev) by.set(k, (ev = { time_ms: r.time_ms, characters: [] }));
    if (!ev.characters.includes(r.guid)) ev.characters.push(r.guid);
  }
  return [...by.values()].sort((a, b) => a.time_ms - b.time_ms);
}

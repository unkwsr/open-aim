/**
 * Synthetic match builder for unit tests. Everything is generated from simple
 * motion scripts so the expected answers can be worked out by hand.
 */
import type { DamageEvent, MatchData, MovementRow, PlayerInfo, ShotEvent } from "../src/ingest/types.js";

export const ME = "me-00000000";
export const MATE = "mate-0000000";
export const E1 = "enemy1-00000";
export const E2 = "enemy2-00000";

export const EYE_Z = 70;
export const HEAD_Z = 62;

export interface Pose {
  x: number;
  y: number;
  z?: number;
  yaw?: number;
  pitch?: number;
  vx?: number;
  vy?: number;
}

export type Script = (t: number) => Pose | null;

const GUID: Record<string, number> = { [ME]: 101, [MATE]: 102, [E1]: 201, [E2]: 202 };

export class MatchBuilder {
  readonly movement: MovementRow[] = [];
  readonly damage: DamageEvent[] = [];
  readonly shots: ShotEvent[] = [];
  readonly rounds: { round: number; start_ms: number; end_ms: number | null }[] = [];
  private readonly agents: Record<string, string> = { [ME]: "Sova", [MATE]: "Sage", [E1]: "Jett", [E2]: "Reyna" };

  constructor(readonly stepMs = 16) {}

  round(round: number, start: number, end: number): this {
    this.rounds.push({ round, start_ms: start, end_ms: end });
    return this;
  }

  /** Sample a motion script for one player over [from, to). */
  move(subject: string, from: number, to: number, script: Script): this {
    const guid = GUID[subject];
    if (guid === undefined) throw new Error(`unknown subject ${subject}`);
    for (let t = from; t < to; t += this.stepMs) {
      const p = script(t);
      if (!p) continue;
      this.movement.push({
        time_ms: t,
        character_net_guid: guid,
        pos_x: p.x,
        pos_y: p.y,
        pos_z: p.z ?? 0,
        yaw: (((p.yaw ?? 0) % 360) + 360) % 360,
        pitch: (((p.pitch ?? 0) % 360) + 360) % 360,
        vel_x: p.vx ?? 0,
        vel_y: p.vy ?? 0,
        vel_z: 0,
      });
    }
    return this;
  }

  shot(subject: string, t: number, count = 1, weapon = "Vandal"): this {
    this.shots.push({ time_ms: t, subject, weapon_name: weapon, count });
    return this;
  }

  /** Damage with origin = shooter eye, impact = victim head/body. */
  hit(
    from: string,
    to: string,
    t: number,
    opts: { bone?: string; killed?: boolean; fromPos: Pose; toPos: Pose; weapon?: string },
  ): this {
    const bone = opts.bone ?? "Head";
    const head = /head/i.test(bone);
    this.damage.push({
      time_ms: t,
      victim_subject: to,
      damager_subject: from,
      weapon_name: opts.weapon ?? "Vandal",
      origin: { x: opts.fromPos.x, y: opts.fromPos.y, z: (opts.fromPos.z ?? 0) + EYE_Z },
      impact: { x: opts.toPos.x, y: opts.toPos.y, z: (opts.toPos.z ?? 0) + (head ? HEAD_Z : 20) },
      bone,
      damage: head ? 160 : 40,
      killed: opts.killed ?? false,
    });
    return this;
  }

  build(matchId = "synthetic-1"): MatchData {
    const players: PlayerInfo[] = Object.keys(GUID).map((s) => ({
      subject: s,
      character_net_guids: [GUID[s] ?? 0],
      agent: this.agents[s] ?? null,
      team: null,
    }));
    return {
      match_id: matchId,
      map: "Ascent",
      build: "release-13.11",
      players,
      rounds: [...this.rounds],
      movement: [...this.movement].sort((a, b) => a.time_ms - b.time_ms),
      damage: [...this.damage].sort((a, b) => a.time_ms - b.time_ms),
      shots: [...this.shots].sort((a, b) => a.time_ms - b.time_ms),
    };
  }
}

/** Yaw (deg) from a to b. */
export function yawTo(a: Pose, b: Pose): number {
  return (Math.atan2(b.y - a.y, b.x - a.x) * 180) / Math.PI;
}

/**
 * The standard 3-round synthetic match used across tests.
 *  R1: I see Jett (E1) right of my crosshair, overshoot, then headshot kill → won
 *  R2: Reyna (E2) seen at 2.0 s, my first shot at 2.6 s, she kills me, Sage trades 1.35 s later → traded
 *  R3: I shoot Jett while running, she kills me → lost
 * Plus calibration-only head hits on the teammate's victims (enough samples).
 */
export function standardMatch(): MatchData {
  const b = new MatchBuilder();
  const meAt: Pose = { x: 0, y: 0 };
  const mateAt: Pose = { x: -500, y: -500 };

  // ── R1: 0 .. 20 000 ────────────────────────────────────────────────
  b.round(1, 0, 20_000);
  const j1: Pose = { x: 1500, y: 150, z: 0 }; // right of +X
  const targetYaw = yawTo(meAt, j1); // ≈ 5.71°
  b.move(ME, 0, 20_000, (t) => {
    // 0..1000 looking at yaw 0; 1000..1200 flick right past the target to +4° beyond; 1200..1300 settle.
    let yaw = 0;
    if (t >= 1000 && t < 1200) yaw = ((t - 1000) / 200) * (targetYaw + 4);
    else if (t >= 1200 && t < 1300) yaw = targetYaw + 4 - ((t - 1200) / 100) * 4;
    else if (t >= 1300) yaw = targetYaw;
    return { ...meAt, yaw };
  });
  // Jett hidden behind me until 1000, then on the peek spot until she dies at 1310.
  b.move(E1, 0, 1311, (t) => (t < 1000 ? { x: -2000, y: 0 } : j1));
  b.move(E2, 0, 20_000, () => ({ x: -3000, y: 2000 }));
  b.move(MATE, 0, 20_000, () => mateAt);
  b.shot(ME, 1300);
  b.hit(ME, E1, 1310, { killed: true, fromPos: meAt, toPos: j1 });

  // ── R2: 20 000 .. 40 000 ───────────────────────────────────────────
  b.round(2, 20_000, 40_000);
  const r2 = 20_000;
  const reyna: Pose = { x: 0, y: 1200, z: 0 }; // yaw 90
  // Holding yaw 80; Reyna peeks at 2.0 s (yaw 90); I turn onto her over 200 ms and shoot at 2.6 s.
  b.move(ME, r2, r2 + 2650, (t) => ({ ...meAt, yaw: 80 + Math.min(1, Math.max(0, t - r2 - 2000) / 200) * 10 }));
  b.move(E2, r2, r2 + 4000, (t) => (t < r2 + 2000 ? { x: 3000, y: -5000 } : reyna));
  b.move(E1, r2, r2 + 20_000, () => ({ x: 4000, y: -4000 }));
  b.move(MATE, r2, r2 + 20_000, () => mateAt);
  b.shot(ME, r2 + 2600);
  b.hit(E2, ME, r2 + 2650, { killed: true, fromPos: reyna, toPos: meAt });
  b.hit(MATE, E2, r2 + 4000, { killed: true, fromPos: mateAt, toPos: reyna });

  // ── R3: 40 000 .. 60 000 ───────────────────────────────────────────
  b.round(3, 40_000, 60_000);
  const r3 = 40_000;
  const j3: Pose = { x: -1200, y: 0, z: 0 }; // yaw 180
  b.move(ME, r3, r3 + 5200, (t) => {
    const running = t >= r3 + 4000;
    return { x: 0, y: running ? (t - r3 - 4000) * 0.4 : 0, yaw: t < r3 + 3000 ? 0 : 178, vy: running ? 400 : 0 };
  });
  b.move(E1, r3, r3 + 20_000, (t) => (t < r3 + 4000 ? { x: -3000, y: 3000 } : j3));
  b.move(E2, r3, r3 + 20_000, () => ({ x: 6000, y: -6000 }));
  b.move(MATE, r3, r3 + 20_000, () => mateAt);
  for (const dt of [4200, 4400, 4600, 4800]) b.shot(ME, r3 + dt);
  b.hit(ME, E1, r3 + 4810, { bone: "Leg_L", fromPos: { x: 0, y: 324 }, toPos: j3 });
  b.hit(E1, ME, r3 + 5000, { killed: true, fromPos: j3, toPos: { x: 0, y: 400 } });

  // Calibration samples: extra head hits by me (eye) and on enemies (head), no kills.
  for (let i = 0; i < 6; i++) {
    const t = 60_000 + i * 100;
    b.move(ME, t, t + 50, () => meAt);
    b.move(E2, t, t + 50, () => ({ x: 6000, y: 6000 }));
    b.hit(ME, E2, t + 16, { fromPos: meAt, toPos: { x: 6000, y: 6000 } });
  }
  return b.build();
}

/** Axis-aligned box as 12 triangles (replay cm). */
export function box(lo: [number, number, number], hi: [number, number, number]): number[] {
  const c = (i: number): [number, number, number] => [i & 1 ? hi[0] : lo[0], i & 2 ? hi[1] : lo[1], i & 4 ? hi[2] : lo[2]];
  const faces = [[0, 1, 3, 2], [4, 5, 7, 6], [0, 1, 5, 4], [2, 3, 7, 6], [0, 2, 6, 4], [1, 3, 7, 5]];
  return faces.flatMap(([a = 0, b = 0, d = 0, e = 0]) => [...c(a), ...c(b), ...c(d), ...c(a), ...c(d), ...c(e)]);
}

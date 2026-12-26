import { GameLook, ReplayMode, Vec3 as Vec3Schema, z, type Vec3 } from "@vaim-coach/contracts";

/**
 * 3D match player (viewer v2). The page gets no path and no network, only these two messages and the file names
 * Coach serves. Every time is replay ms. PovSetup is there at once, so the map loads while Coach reads the match.
 */
export const PovSetup = z.object({
  look: GameLook,
  speeds: z.array(z.number().positive()).min(1),
  /** Files of the map. */
  files: z.array(z.string()),
});
export type PovSetup = z.infer<typeof PovSetup>;

const Ms = z.number();
export const PovMark = z.object({
  id: z.string(),
  /** A mistake this view steps through (pinned on the timeline); the rest are just fights. */
  top: z.boolean(),
  reviewed: z.boolean(),
  /** A stored clip: "Got it" can be saved for it. */
  clip: z.boolean().default(false),
  /** I died in it; `to` is then the death. */
  died: z.boolean().default(false),
  /** Flashed or stunned going into it. */
  debuff: z.enum(["blind", "concuss"]).nullable().default(null),
  /** The enemy killed me without my having them in sight. */
  unseen: z.boolean().default(false),
  line: z.string(),
  enemy: z.string(),
  enemyAgent: z.string().nullable(),
  /** Where to start watching, first sight, end of the fight. */
  from: Ms,
  sight: Ms,
  to: Ms,
});
export type PovMark = z.infer<typeof PovMark>;

export const PovMatch = z.object({
  /**
   * "video": the whole match plays through. "mistakes" / "fatal": only the `top` marks play, in match order; each
   * stops at its end and offers to play it again as a drill. In those two, "set" (POST) drills all of them in a row.
   */
  mode: ReplayMode.default("video"),
  startId: z.string(),
  me: z.string(),
  players: z.array(z.object({ guid: z.string(), agent: z.string().nullable(), team: z.enum(["ally", "enemy"]) })),
  rounds: z.array(z.object({ round: z.number().int(), start: Ms, end: Ms })).min(1),
  marks: z.array(PovMark),
  /** Rows of motion.bin, see motion.ts. */
  motion: z.array(z.object({ guid: z.string(), from: z.number().int().nonnegative(), rows: z.number().int().nonnegative() })),
  /** Own shots with their gun. */
  shots: z.array(z.object({ t: Ms, weapon: z.string().nullable() })),
  damage: z.array(z.object({ t: Ms, from: z.string().nullable(), to: z.string(), kill: z.boolean() })),
  /** Own flashes and concussions. */
  debuffs: z.array(z.object({ kind: z.enum(["blind", "concuss"]), from: Ms, to: Ms })),
  /** Smokes (ball, radius) and wall pieces (width) in replay cm, standing on z. */
  zones: z.array(z.object({ kind: z.enum(["smoke", "wall"]), size: z.number().positive(), pos: Vec3Schema, yaw: z.number(), from: Ms, to: Ms })),
  /** Eye and head height above the pawn origin, cm (replay calibration). */
  eyeZ: z.number(),
  headZ: z.number(),
  files: z.array(z.string()),
  /** openVaim agent rig, opaque here: adapter-openvaim reads it, models.ts draws it. null = plain bodies. */
  rig: z.unknown(),
});
export type PovMatch = z.infer<typeof PovMatch>;

/** Pawn origin above the floor when standing (measured on three maps), metres. */
export const ORIGIN_M = 1.003;
const DEG = Math.PI / 180;

/** Replay (UE cm, left-handed, Z up) -> map space (m, Y up). Checked: puts players on the floor on every map. */
export const toMap = (p: Vec3): Vec3 => [p[1] / 100, p[2] / 100, 0 - p[0] / 100];

/** A piece of Sage's wall, metres (approximate), and its turn for a replay yaw (three.js). */
export const WALL_M = { height: 3, depth: 0.8 };
export const wallTurn = (yaw: number) => Math.PI - yaw * DEG;

/** Camera turn for a replay view angle (three.js, order YXZ). */
export const cameraTurn = (yaw: number, pitch: number) => ({ x: pitch * DEG, y: -yaw * DEG });

/** Unit view direction in replay space. */
export const aimDir = (yaw: number, pitch: number): Vec3 => [Math.cos(pitch * DEG) * Math.cos(yaw * DEG), Math.cos(pitch * DEG) * Math.sin(yaw * DEG), Math.sin(pitch * DEG)];

/** VALORANT's 103° is horizontal at 16:9; three.js wants vertical degrees. Narrower pictures lose their sides. */
export const verticalFov = (aspect = 16 / 9, horizontal = 103) => (2 * Math.atan(Math.tan((horizontal / 2) * DEG) / Math.max(aspect, 16 / 9))) / DEG;

/** The gun in hand at `t`: the one fired next in this round, else the last one fired in it or before it. */
export function gunAt(shots: PovMatch["shots"], round: { start: number; end: number }, t: number): string | null {
  const mine = shots.filter((s) => s.weapon !== null && s.t >= round.start && s.t < round.end);
  return (mine.find((s) => s.t >= t - 300) ?? mine.at(-1) ?? shots.findLast((s) => s.weapon !== null && s.t < round.start))?.weapon ?? null;
}

/** openVaim run/walk clip for a ground speed (m/s) and direction relative to the view (0 = ahead, +90 = right). */
export function motionFor(speed: number, relDeg: number, has: (name: string) => boolean): string {
  if (speed < 0.4) return "stand:vandal";
  const run = speed > 4;
  const a = ((relDeg % 360) + 360) % 360;
  const side = run ? ["", "E", "S", "W"][Math.round(a / 90) % 4] : ["", "NE", "E", "SE", "S", "SW", "W", "NW"][Math.round(a / 45) % 8];
  const name = `${run ? "run" : "walk"}${side}:vandal`;
  return has(name) ? name : "walk:vandal";
}

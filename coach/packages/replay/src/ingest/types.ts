import { z } from "zod";

/**
 * Normalised, in-memory view of one vrfkit export. Internal to `replay`:
 * the analysis functions are pure over this shape, so tests can build it
 * synthetically and ingest can build it from Parquet.
 *
 * Coordinates: Unreal, left-handed, Z-up, cm. Yaw/pitch in degrees as vrfkit
 * writes them: [0, 360), pitch > 180 = looking down.
 */

export const MovementRow = z.object({
  time_ms: z.number(),
  character_net_guid: z.number().int(),
  pos_x: z.number(),
  pos_y: z.number(),
  pos_z: z.number(),
  yaw: z.number(),
  pitch: z.number(),
  vel_x: z.number(),
  vel_y: z.number(),
  vel_z: z.number(),
});
export type MovementRow = z.infer<typeof MovementRow>;

export const Vec3 = z.object({ x: z.number(), y: z.number(), z: z.number() });
export type Vec3 = z.infer<typeof Vec3>;

/** One row of vrfkit `tools/extract_damage_events.py` output (subset we use). */
export const DamageEvent = z.object({
  time_ms: z.number(),
  victim_subject: z.string().nullable(),
  damager_subject: z.string().nullable(),
  weapon_name: z.string().nullable(),
  origin: Vec3.nullable(),
  impact: Vec3.nullable(),
  bone: z.string().nullable(),
  damage: z.number().nullable(),
  killed: z.boolean(),
});
export type DamageEvent = z.infer<typeof DamageEvent>;

/** A magazine decrease (≈ shot) from `extract_gunfight_state.py`. `count` > 1 when one write covers several bullets. */
export const ShotEvent = z.object({
  time_ms: z.number(),
  subject: z.string(),
  weapon_name: z.string().nullable(),
  count: z.number().int().positive(),
});
export type ShotEvent = z.infer<typeof ShotEvent>;

export const RoundInfo = z.object({
  round: z.number().int().nonnegative(),
  start_ms: z.number(),
  end_ms: z.number().nullable(),
  /** vrfkit rounds.parquet: "Red" / "Blue" won, and which colour attacked. Missing on older parser packs. */
  winning_team: z.string().nullish(),
  attacker_team: z.string().nullish(),
  /** Pawn GUIDs of who planted / defused the spike this round. */
  planter_guid: z.number().int().nullish(),
  defuser_guid: z.number().int().nullish(),
});
export type RoundInfo = z.infer<typeof RoundInfo>;

export const PlayerInfo = z.object({
  subject: z.string(),
  /** Every pawn GUID this player had (reconnects give a second one). */
  character_net_guids: z.array(z.number().int()),
  /** Agent display name when known (valorant-api lookup happens outside replay). */
  agent: z.string().nullable(),
  /** Team id when known; otherwise inferred from damage (identity.ts). */
  team: z.string().nullable(),
});
export type PlayerInfo = z.infer<typeof PlayerInfo>;

/**
 * The game's death reveal (`SoundTheAlarm.SpottedCharactersOnDeath` in
 * fields.parquet): when a player dies, the characters they had in sight.
 * The RPC does not name who died; visibility.ts joins it to deaths by time.
 */
export const SpottedEvent = z.object({
  time_ms: z.number(),
  /** Character pawn NetGUIDs (same space as movement's character_net_guid). */
  characters: z.array(z.number().int()),
});
export type SpottedEvent = z.infer<typeof SpottedEvent>;

/** A flash/blind or concussion on one player, from the game's own per-player state in fields.parquet. */
export const Debuff = z.object({
  kind: z.enum(["blind", "concuss"]),
  character_net_guid: z.number().int(),
  start_ms: z.number(),
  end_ms: z.number(),
});
export type Debuff = z.infer<typeof Debuff>;

/** Something standing in the way for a while: a smoke (ball of `size` cm radius) or a wall piece (`size` cm wide). */
export const Zone = z.object({
  kind: z.enum(["smoke", "wall"]),
  size: z.number(),
  x: z.number(),
  y: z.number(),
  /** The floor it was placed on. */
  z: z.number(),
  yaw: z.number(),
  start_ms: z.number(),
  end_ms: z.number(),
});
export type Zone = z.infer<typeof Zone>;

export const MatchData = z.object({
  match_id: z.string(),
  map: z.string().nullable(),
  build: z.string().nullable(),
  players: z.array(PlayerInfo),
  rounds: z.array(RoundInfo),
  movement: z.array(MovementRow),
  damage: z.array(DamageEvent),
  shots: z.array(ShotEvent),
  /** Absent when the export has no fields.parquet or the build lacks the route. */
  spotted: z.array(SpottedEvent).optional(),
  /** Absent/empty when the export has no such fields. */
  debuffs: z.array(Debuff).optional(),
  /** Smokes and walls of the agents in zones.ts; absent/empty when the export has no actors. */
  zones: z.array(Zone).optional(),
});
export type MatchData = z.infer<typeof MatchData>;

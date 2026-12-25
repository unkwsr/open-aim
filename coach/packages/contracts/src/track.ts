import { z } from "zod";
import { Id, MatchId, Vec3 } from "./common.js";
import { ClipSummary } from "./replay.js";

/**
 * Viewer data. The viewer gets data only through these.
 * Positions are VALORANT world cm; the viewer maps them to the minimap.
 */
export const TrackPlayer = z.object({
  guid: z.string(),
  agent: z.string().nullable(),
  team: z.enum(["ally", "enemy"]),
  isMe: z.boolean(),
});
export type TrackPlayer = z.infer<typeof TrackPlayer>;

export const TrackSample = z.object({
  /** Round-relative ms. */
  t: z.number().nonnegative(),
  guid: z.string(),
  pos: Vec3,
  yaw: z.number(),
  pitch: z.number(),
  alive: z.boolean(),
});
export type TrackSample = z.infer<typeof TrackSample>;

export const TrackEvent = z.object({
  t: z.number().nonnegative(),
  kind: z.enum(["shot", "damage", "kill"]),
  from: z.string(),
  to: z.string().nullable(),
  bone: z.enum(["head", "body", "leg"]).nullable(),
});
export type TrackEvent = z.infer<typeof TrackEvent>;

export const EngagementTick = z.object({
  engagementId: Id,
  clipId: Id.nullable(),
  t: z.number().nonnegative(),
  endT: z.number().nonnegative(),
  /** true for the top-3 clips (drawn red). */
  top: z.boolean(),
});
export type EngagementTick = z.infer<typeof EngagementTick>;

/** Aim ray vs head ray at a given time (two rays drawn in the viewer). */
export const AimRays = z.object({
  t: z.number().nonnegative(),
  eye: Vec3,
  aimDir: Vec3,
  enemyHead: Vec3,
});
export type AimRays = z.infer<typeof AimRays>;

export const RoundTrack = z.object({
  matchId: MatchId,
  map: z.string().nullable(),
  round: z.number().int().nonnegative(),
  durationMs: z.number().nonnegative(),
  players: z.array(TrackPlayer),
  samples: z.array(TrackSample),
  events: z.array(TrackEvent),
  ticks: z.array(EngagementTick),
});
export type RoundTrack = z.infer<typeof RoundTrack>;

export const ClipTrack = z.object({
  clip: ClipSummary,
  track: RoundTrack,
  rays: z.array(AimRays),
  loop: z.object({ fromT: z.number().nonnegative(), toT: z.number().nonnegative() }),
});
export type ClipTrack = z.infer<typeof ClipTrack>;

/** valorant-api.com map transform; axis order must be checked against a known spawn. */
export const MinimapTransform = z.object({
  mapId: z.string(),
  xMultiplier: z.number(),
  yMultiplier: z.number(),
  xScalarToAdd: z.number(),
  yScalarToAdd: z.number(),
  imageUrl: z.string().nullable(),
});
export type MinimapTransform = z.infer<typeof MinimapTransform>;

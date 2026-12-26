import { z } from "zod";
import { Deg, EpochMs, Id, MatchId, Vec3 } from "./common.js";
import { FirstBullet, MetricName, MetricValues, Outcome } from "./metrics.js";

// ── Replays ────────────────────────────────────────────────────────────────

export const ReplayStatus = z.enum([
  "queued",
  "converting",
  /** vrfkit has no transform for this VALORANT build yet. */
  "waiting_for_parser",
  "ingesting",
  "analyzing",
  "done",
  "failed",
]);
export type ReplayStatus = z.infer<typeof ReplayStatus>;

export const Replay = z.object({
  matchId: MatchId,
  /** Original .vrf path (may be gone after Act end; Parquet is kept forever). */
  sourcePath: z.string(),
  sourceSha256: z.string().nullable(),
  status: ReplayStatus,
  statusDetail: z.string().nullable(),
  gameBuild: z.string().nullable(),
  map: z.string().nullable(),
  mode: z.string().nullable(),
  playedAt: EpochMs.nullable(),
  addedAt: EpochMs,
  analyzedAt: EpochMs.nullable(),
  /** e.g. "13-9". */
  score: z.string().nullable(),
  rounds: z.number().int().nonnegative().nullable(),
  /** Playing time, first round start to last round end. */
  durationMs: z.number().int().positive().nullable().optional(),
});
export type Replay = z.infer<typeof Replay>;

export const Player = z.object({
  matchId: MatchId,
  characterNetGuid: z.string(),
  subject: z.string().nullable(),
  riotId: z.string().nullable(),
  agent: z.string().nullable(),
  team: z.string().nullable(),
  isMe: z.boolean(),
});
export type Player = z.infer<typeof Player>;

/** Data-driven offsets calibration). */
export const Calibration = z.object({
  matchId: MatchId,
  eyeOffset: Vec3,
  headOffsetStanding: Vec3,
  headOffsetCrouched: Vec3.nullable(),
  samples: z.object({ eye: z.number().int(), head: z.number().int() }),
});
export type Calibration = z.infer<typeof Calibration>;

// ── Engagements ────────────────────────────────────────────────────────────

export const Engagement = z.object({
  id: Id,
  matchId: MatchId,
  round: z.number().int().nonnegative(),
  enemyGuid: z.string(),
  enemyAgent: z.string().nullable(),
  weapon: z.string().nullable(),
  /** Round-relative ms (vrfkit timestamp resets each round). */
  firstSightMs: z.number().nonnegative(),
  firstShotMs: z.number().nonnegative().nullable(),
  firstDmgMs: z.number().nonnegative().nullable(),
  endMs: z.number().nonnegative(),
  /** Absolute replay time of first sight, for jumping in VALORANT's own replay viewer. */
  replayMs: z.number().nonnegative(),
  metrics: MetricValues,
  firstBullet: FirstBullet,
  outcome: Outcome,
});
export type Engagement = z.infer<typeof Engagement>;

// ── Clips ──────────────────────────────────────────────────────────────────

export const ClipStatus = z.enum(["unreviewed", "reviewed"]);
export type ClipStatus = z.infer<typeof ClipStatus>;

/** Compact clip as shown to Claude and the panel. */
export const ClipSummary = z.object({
  id: Id,
  round: z.number().int().nonnegative(),
  /** "m:ss" within the round. */
  t_round: z.string().regex(/^\d+:\d{2}$/),
  t_replay_ms: z.number().nonnegative(),
  enemy_agent: z.string().nullable(),
  weapon: z.string().nullable(),
  dominant: MetricName,
  value: z.number(),
  z: z.number(),
  outcome: Outcome,
  /** Template text, never LLM: "R7 1:23 · crosshair 12° left of Jett's peek · lost". */
  line: z.string().max(160),
});
export type ClipSummary = z.infer<typeof ClipSummary>;

export const Clip = ClipSummary.extend({
  matchId: MatchId,
  engagementId: Id,
  score: z.number().nonnegative(),
  rank: z.number().int().positive(),
  status: ClipStatus,
  note: z.string().max(2000).nullable(),
  reviewedAt: EpochMs.nullable(),
});
export type Clip = z.infer<typeof Clip>;

// ── WeaknessReport ─────────────────────────────────────────────────────────

export const MetricComparison = z.object({
  metric: MetricName,
  median: z.number().nullable(),
  baseline: z.number().nullable(),
  n: z.number().int().nonnegative(),
  provisional: z.boolean(),
});
export type MetricComparison = z.infer<typeof MetricComparison>;

export const DirectionalBias = z.object({
  /** Mean signed yaw error. > 0 = you sit LEFT. */
  yawMeanDeg: Deg,
  /** Mean signed pitch error. > 0 = you sit LOW. */
  pitchMeanDeg: Deg,
  /** Template text, e.g. "you sit left / low". */
  text: z.string().max(80),
});
export type DirectionalBias = z.infer<typeof DirectionalBias>;

/** What Claude reads. Must stay ≤ ~600 tokens serialized (see estimateTokens). */
export const WeaknessReport = z.object({
  version: z.literal(1),
  match: z.object({
    matchId: MatchId,
    map: z.string().nullable(),
    mode: z.string().nullable(),
    agent: z.string().nullable(),
    score: z.string().nullable(),
    playedAt: EpochMs.nullable(),
    engagements: z.number().int().nonnegative(),
  }),
  metrics: z.array(MetricComparison),
  bias: DirectionalBias,
  clips: z.array(ClipSummary).max(3),
});
export type WeaknessReport = z.infer<typeof WeaknessReport>;

/** Cheap token estimate (~4 chars per token) used to enforce the report budget in tests. */
export function estimateTokens(value: unknown): number {
  return Math.ceil(JSON.stringify(value).length / 4);
}

import { z } from "zod";
import { EpochMs, Id } from "./common.js";
import { MetricComparison, Clip, ClipStatus, ReplayStatus, WeaknessReport, DirectionalBias } from "./replay.js";
import { AimProfile, DrillRef, DrillSource, DrillTemplate, Playlist, PlaylistStep, RoundResult, WarmupFocus } from "./trainer.js";

/**
 * MCP tools. The Local API exposes the same operations, so
 * these schemas are the I/O for both: MCP is a thin client with no logic.
 * Every response is compact JSON. No raw tick data.
 */

/** Result of any write: applied now, or queued to inbox/ because Coach is down. */
export const WriteAck = z.object({
  status: z.enum(["applied", "queued"]),
  id: Id.nullable(),
  /** Inbox item id when queued. */
  inboxId: Id.nullable(),
});
export type WriteAck = z.infer<typeof WriteAck>;

export const ProfileSummary = z.object({
  riotId: z.string().nullable(),
  replays: z.number().int().nonnegative(),
  engagements: z.number().int().nonnegative(),
  unreviewedClips: z.number().int().nonnegative(),
  baseline: z.array(MetricComparison),
  bias: DirectionalBias.nullable(),
  /** Most frequent dominant metrics across recent top clips, most frequent first. */
  topWeaknesses: z.array(z.object({ metric: z.string(), count: z.number().int().nonnegative() })).max(5),
  lastTrainedAt: EpochMs.nullable(),
});
export type ProfileSummary = z.infer<typeof ProfileSummary>;

export const ReplayRef = z.object({ matchId: z.string(), status: ReplayStatus, statusDetail: z.string().nullable() });

/**
 * One fight of a match to replay as a drill ("Train this"): a clip id (from list_clips), or a match id plus an
 * engagement id (a clip's matchId and engagementId).
 */
export const TrainFightInput = z
  .object({ clipId: Id.optional(), matchId: Id.optional(), engagementId: Id.optional() })
  .refine((v) => (v.clipId !== undefined ? v.matchId === undefined && v.engagementId === undefined : v.matchId !== undefined && v.engagementId !== undefined), {
    message: "give clipId, or matchId and engagementId",
  });
export type TrainFightInput = z.infer<typeof TrainFightInput>;

/** A training playlist Coach built from a match and started in openVaim. `id` is the `AI · ` playlist id. */
export const TrainAck = WriteAck.extend({
  /** Codes of the drills in the playlist, in order (empty when queued). */
  drills: z.array(z.string().min(1)).max(50),
  /** Whether openVaim started it. */
  started: z.boolean(),
});
export type TrainAck = z.infer<typeof TrainAck>;

const tool = <I extends z.ZodType, O extends z.ZodType>(input: I, output: O, write: boolean) => ({ input, output, write });

export const MCP_TOOLS = {
  get_profile_summary: tool(z.object({}), ProfileSummary, false),
  analyze_replay: tool(
    z.object({ path: z.union([z.literal("latest"), z.string().min(1)]) }),
    z.union([z.object({ replay: ReplayRef, report: WeaknessReport.nullable() }), WriteAck]),
    true,
  ),
  list_clips: tool(
    z.object({ status: z.union([ClipStatus, z.literal("all")]).default("unreviewed"), limit: z.number().int().min(1).max(50).default(10) }),
    z.object({ clips: z.array(Clip.omit({ note: true }).extend({ hasNote: z.boolean() })) }),
    false,
  ),
  get_clip: tool(z.object({ id: Id }), z.object({ clip: Clip }), false),
  mark_clip_reviewed: tool(z.object({ id: Id, note: z.string().max(2000).default("") }), WriteAck, true),
  list_drills: tool(
    z.object({
      aiOnly: z.boolean().default(false),
      source: DrillSource.optional(),
      /** Every word must be in the name, map, type or skill. */
      query: z.string().max(80).optional(),
      limit: z.number().int().min(1).max(100).default(40),
    }),
    /** total = matches before `limit`. */
    z.object({ drills: z.array(DrillRef), total: z.number().int().nonnegative() }),
    false,
  ),
  create_drill: tool(
    z.object({ template: DrillTemplate, params: z.record(z.string(), z.union([z.string(), z.number(), z.boolean()])).default({}) }),
    WriteAck,
    true,
  ),
  create_playlist: tool(
    /** Name without the "AI · " prefix; Coach adds it. */
    z.object({ name: z.string().min(1).max(34), steps: z.array(PlaylistStep).min(1).max(50) }),
    WriteAck,
    true,
  ),
  create_warmup: tool(z.object({ focus: WarmupFocus.optional() }), WriteAck.extend({ playlist: Playlist.nullable() }), true),
  start_playlist: tool(z.object({ id: Id }), WriteAck, true),
  /** "Train this" on one fight: a drill that replays it, in an `AI · Train this` playlist, started. */
  train_fight: tool(TrainFightInput, TrainAck, true),
  /** "All my deaths": every death of the match as a drill, in order, in an `AI · My deaths` playlist, started. */
  train_deaths: tool(z.object({ matchId: Id }), TrainAck, true),
  get_training_results: tool(
    z.object({ since: EpochMs }),
    z.object({ results: z.array(RoundResult).max(500), truncated: z.boolean() }),
    false,
  ),
  /** The player's recent trainer aim (reaction, flicks, overshoot, tracking…) with the worst weaknesses first. */
  get_aim_profile: tool(z.object({ rounds: z.number().int().min(5).max(300).default(50) }), AimProfile, false),
} as const;

export type McpToolName = keyof typeof MCP_TOOLS;
export const McpToolName = z.enum(Object.keys(MCP_TOOLS) as [McpToolName, ...McpToolName[]]);
export type McpInput<T extends McpToolName> = z.input<(typeof MCP_TOOLS)[T]["input"]>;
export type McpOutput<T extends McpToolName> = z.infer<(typeof MCP_TOOLS)[T]["output"]>;

export const WRITE_TOOLS = (Object.keys(MCP_TOOLS) as McpToolName[]).filter((k) => MCP_TOOLS[k].write);

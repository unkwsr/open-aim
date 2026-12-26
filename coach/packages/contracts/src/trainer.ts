import { z } from "zod";
import { AiName, EpochMs, Id } from "./common.js";
import { MetricName } from "./metrics.js";

/**
 * openVaim drill ("scenario") format, mirroring upstream docs/scenario-format.md
 * and the rules in scripts/build-scenarios.mjs --check (openVaim @ 26b770e).
 * Pure data shape: no selectors or storage keys here (those live in adapter hooks).
 */
export const SHARE_CODE = /^[0-9a-f]{16}$/;
export const ShareCode = z.string().regex(SHARE_CODE, "shareCode must be 16 lowercase hex characters");

/**
 * Lobby category. scenario-format.md lists basic/flash/hold, but upstream scenarios also use
 * "aim" (map pre-aims, most of scenarios/) and "moment", and its Studio saves all five.
 */
export const DrillType = z.enum(["basic", "flash", "hold", "aim", "moment"]);
export type DrillType = z.infer<typeof DrillType>;

export const DrillItem = z
  .object({
    name: z.string().trim().min(1),
    description: z.string().trim().min(1),
    type: DrillType,
    mapId: z.string().nullable(),
    shareCode: ShareCode,
    sceneKey: z.string(),
    sort: z.number(),
  })
  .loose()
  .refine((i) => i.sceneKey === `set-${i.shareCode}`, { message: 'item.sceneKey must be "set-" + shareCode', path: ["sceneKey"] });
export type DrillItem = z.infer<typeof DrillItem>;

export const DrillScene = z
  .object({
    name: z.string().optional(),
    description: z.string().optional(),
    shareCode: ShareCode,
    sceneKey: z.string().optional(),
    /** The scenario itself: JSON string as the game gets it, or a plain object (converted on write). */
    doc: z.union([z.string().min(2), z.record(z.string(), z.unknown())]),
    schemaVersion: z.number().int().positive(),
    blockCount: z.number().int().nonnegative().optional(),
    authorNickname: z.string().optional(),
    authorUid: z.string().optional(),
  })
  .loose();
export type DrillScene = z.infer<typeof DrillScene>;

export const Drill = z
  .object({ item: DrillItem, scene: DrillScene })
  .refine((d) => d.scene.shareCode === d.item.shareCode, {
    message: "scene.shareCode must match item.shareCode",
    path: ["scene", "shareCode"],
  });
export type Drill = z.infer<typeof Drill>;

/** A drill Coach generated. Always "AI · " prefixed (README.md rule 7). */
export const AiDrill = z
  .object({ item: DrillItem.and(z.object({ name: AiName })), scene: DrillScene })
  .refine((d) => d.scene.shareCode === d.item.shareCode, {
    message: "scene.shareCode must match item.shareCode",
    path: ["scene", "shareCode"],
  });
export type AiDrill = z.infer<typeof AiDrill>;

/** Where a drill comes from in openVaim: its own lists, or made by the player ("yours") or Coach ("ai"). */
export const DrillSource = z.enum(["training", "community", "target", "yours", "ai"]);
export type DrillSource = z.infer<typeof DrillSource>;

export const DrillRef = z.object({
  code: z.string().regex(/^[\w-]{4,40}$/),
  name: z.string(),
  type: DrillType.nullable(),
  mapId: z.string().nullable(),
  /** true when Coach created it ("AI · " prefix). */
  ai: z.boolean(),
  /** Missing on openVaim versions that don't say. */
  source: DrillSource.optional(),
  /** openVaim's own label when it isn't a DrillType, e.g. a Target Workshop task's skill. */
  skill: z.string().max(40).optional(),
  /** false = a community drill openVaim downloads when the playlist starts. */
  installed: z.boolean().optional(),
});
export type DrillRef = z.infer<typeof DrillRef>;

// ── Playlists ──────────────────────────────────────────────────────────────

export const PlaylistStep = z.object({
  /** Drill code (shareCode or built-in code). */
  code: z.string().regex(/^[\w-]{4,40}$/),
  /** openVaim clamps rounds to 1..9. */
  rounds: z.number().int().min(1).max(9),
});
export type PlaylistStep = z.infer<typeof PlaylistStep>;

/**
 * Version-dependent options (round length, run count, min score…). The adapter probes
 * which keys exist and drops unknown ones before writing.
 */
export const PlaylistOptions = z.record(z.string(), z.union([z.boolean(), z.number(), z.string()]));

export const Playlist = z.object({
  id: Id,
  name: z.string().min(1).max(40),
  items: z.array(PlaylistStep).min(1).max(50),
  opts: PlaylistOptions.default({}),
  made: EpochMs.optional(),
});
export type Playlist = z.infer<typeof Playlist>;

export const AiPlaylist = Playlist.extend({ name: AiName.pipe(z.string().max(40)) });
export type AiPlaylist = z.infer<typeof AiPlaylist>;

// ── Trainer results ────────────────────────────────────────────────────────

export const RoundResult = z.object({
  /** Drill code. */
  code: z.string(),
  name: z.string().nullable(),
  at: EpochMs,
  score: z.number(),
  accuracy: z.number().min(0).max(1).nullable(),
  durationMs: z.number().nonnegative().nullable(),
  /** Set when the round was part of a playlist run. */
  playlistId: Id.nullable(),
  playlistRunId: Id.nullable(),
});
export type RoundResult = z.infer<typeof RoundResult>;

// ── Templates & warmups ──────────────────────────────────

export const DrillTemplate = z.enum([
  "pre_aim_map",
  "micro_flick",
  "counter_strafe",
  "hold_swing",
  "calibration_flicks",
  "anti_flash",
  /** Smooth tracking of a strafing target (trainer aim: tracking_on_target). */
  "tracking",
]);
export type DrillTemplate = z.infer<typeof DrillTemplate>;

/** Which template trains which dominant weakness. */
export const TEMPLATE_FOR_METRIC: Record<MetricName, DrillTemplate> = {
  xhair_yaw_err: "pre_aim_map",
  xhair_pitch_err: "pre_aim_map",
  flick_err: "micro_flick",
  overshoot: "micro_flick",
  moving_shot_share: "counter_strafe",
  t_first_shot: "hold_swing",
  t_first_dmg: "hold_swing",
  off_head_share: "pre_aim_map",
  settle_ms: "micro_flick",
};

export const WarmupFocus = z.union([MetricName, z.literal("auto")]);
export type WarmupFocus = z.infer<typeof WarmupFocus>;

// ── Undo ───────────────────────────────────────────────────────────────────

export const WriteKind = z.enum(["drill", "playlist"]);

/** Snapshot Coach takes before every write into openVaim, so it can be undone. */
export const UndoSnapshot = z.object({
  id: Id,
  at: EpochMs,
  kind: WriteKind,
  op: z.enum(["create", "update", "delete"]),
  targetId: z.string(),
  targetName: AiName,
  before: z.unknown().nullable(),
  after: z.unknown().nullable(),
});
export type UndoSnapshot = z.infer<typeof UndoSnapshot>;

// ── Trainer aim telemetry (vAim native engine) ─────────────────────────────

/**
 * One target ("life") of a trainer round, from the vAim engine's per-target recorder. Times are ms from the
 * target appearing (seen) unless named otherwise; angles are degrees from the crosshair. null = not measured
 * (e.g. never hit, or a tracking drill without flicks).
 */
export const AimTarget = z.object({
  /** Crosshair-to-target angle when the target was first seen (the flick size). */
  spawnAngleDeg: z.number().nonnegative().nullable(),
  /** Seen → first mouse movement towards it (reaction). */
  reactionMs: z.number().nonnegative().nullable(),
  /** Seen → first hit. */
  firstHitMs: z.number().nonnegative().nullable(),
  /** Seen → kill. */
  killMs: z.number().nonnegative().nullable(),
  /** Where the first flick stopped: past the target, short of it, or on it. */
  stop: z.enum(["over", "under", "on"]).nullable(),
  /** How far past (over) or short (under) the flick stopped, degrees along the flick. */
  stopErrDeg: z.number().nonnegative().nullable(),
  /** 1 = straight line to the target, lower = curved or corrected path. */
  straightness: z.number().min(0).max(1).nullable(),
  shots: z.number().int().nonnegative(),
  hits: z.number().int().nonnegative(),
  /** Median crosshair error of missed shots, degrees. */
  missErrDeg: z.number().nonnegative().nullable(),
  /** Tracking: share of the target's time the crosshair was on it. */
  onTarget: z.number().min(0).max(1).nullable(),
  // aim-detail-v2: optional, so v1 rounds still parse.
  /** Flick direction on screen: 0 = right, 90 = up, 180 = left, 270 = down. */
  flickDirDeg: z.number().min(0).max(360).nullable().optional(),
  /** Distance to the target when seen, metres. */
  distanceM: z.number().nonnegative().nullable().optional(),
  /** Whether the target was moving when seen. */
  movingWhenSeen: z.boolean().nullable().optional(),
  /** Peak view speed of the first flick, deg/s. */
  peakSpeedDps: z.number().nonnegative().nullable().optional(),
  /** Seen → crosshair first on the target. */
  onTargetMs: z.number().nonnegative().nullable().optional(),
  /** Seen → crosshair on the target and steady (settled). */
  settleMs: z.number().nonnegative().nullable().optional(),
  /** Small corrections (direction reversals) after the first flick, before the kill. */
  corrections: z.number().int().nonnegative().nullable().optional(),
  /** Mean signed miss offset, degrees: + = crosshair right of / above the head. */
  missYawDeg: z.number().nullable().optional(),
  missPitchDeg: z.number().nullable().optional(),
  headHits: z.number().int().nonnegative().nullable().optional(),
  /** Shots fired while the crosshair was still swinging fast (not settled). */
  rushedShots: z.number().int().nonnegative().nullable().optional(),
});
export type AimTarget = z.infer<typeof AimTarget>;

/** One finished trainer round with aim detail. Sent by the adapter when the game reports a round. */
export const AimRound = z.object({
  /** Drill code (same as RoundResult.code). */
  code: z.string(),
  name: z.string().nullable(),
  type: DrillType.nullable(),
  at: EpochMs,
  durationMs: z.number().nonnegative().nullable(),
  /** "native" = full per-target data from the vAim engine; "record" = only the game's round record. */
  source: z.enum(["native", "record"]),
  score: z.number(),
  shots: z.number().int().nonnegative().nullable(),
  hits: z.number().int().nonnegative().nullable(),
  headshots: z.number().int().nonnegative().nullable(),
  kills: z.number().int().nonnegative().nullable(),
  accuracy: z.number().min(0).max(1).nullable(),
  firstShotHitRate: z.number().min(0).max(1).nullable(),
  avgKillMs: z.number().nonnegative().nullable(),
  overshootRatio: z.number().min(0).max(1).nullable(),
  undershootRatio: z.number().min(0).max(1).nullable(),
  /** Share of shots fired while moving too fast to be accurate. */
  movingShotRatio: z.number().min(0).max(1).nullable(),
  /** Tracking drills: share of time on target, and on the head. */
  trackingOnTarget: z.number().min(0).max(1).nullable(),
  trackingHead: z.number().min(0).max(1).nullable(),
  /** Tracking: how far behind (+) or ahead (−) of the target the crosshair runs, ms of target motion. */
  trackingLagMs: z.number().nullable().optional(),
  /** Tracking: time back on target after the target changes direction. */
  trackingReacquireMs: z.number().nonnegative().nullable().optional(),
  /** Accuracy in the first and second half of the round (fatigue / warm-up). */
  accuracyHalves: z.tuple([z.number().min(0).max(1).nullable(), z.number().min(0).max(1).nullable()]).nullable().optional(),
  /** Empty for old rounds Coach rolled up to save space (their round-level fields stay). */
  targets: z.array(AimTarget).max(300),
});
export type AimRound = z.infer<typeof AimRound>;

/** Aim metrics Coach computes from trainer rounds (deterministic, README.md rule 4). */
export const AimMetricName = z.enum([
  "reaction_ms",
  "kill_ms",
  "first_shot_hit_rate",
  "accuracy",
  "headshot_share",
  "overshoot_share",
  "undershoot_share",
  "flick_straightness",
  "miss_err_deg",
  "tracking_on_target",
  "moving_shot_share",
  "on_target_ms",
  "settle_ms",
  "corrections",
  "flick_speed",
  "rushed_shot_share",
  "tracking_lag_ms",
  "tracking_reacquire_ms",
  "fatigue_drop",
]);
export type AimMetricName = z.infer<typeof AimMetricName>;

export const AimMetric = z.object({
  metric: AimMetricName,
  /** Median over the recent rounds; null without data. */
  value: z.number().nullable(),
  /** Same metric over the rounds before them. */
  previous: z.number().nullable(),
  n: z.number().int().nonnegative(),
  trend: z.enum(["better", "worse", "same"]).nullable(),
  /** Plain sentence from a template, e.g. "You react in 245 ms (was 262 ms)". */
  line: z.string().max(200),
});
export type AimMetric = z.infer<typeof AimMetric>;

/** What get_aim_profile answers: the player's recent trainer aim, worst first, with the drill that trains it. */
export const AimProfile = z.object({
  rounds: z.number().int().nonnegative(),
  /** Rounds with full per-target data. */
  detailed: z.number().int().nonnegative(),
  firstAt: EpochMs.nullable(),
  lastAt: EpochMs.nullable(),
  drills: z.array(z.object({ code: z.string(), name: z.string().nullable(), rounds: z.number().int().positive() })).max(10),
  metrics: z.array(AimMetric).max(AimMetricName.options.length),
  weaknesses: z
    .array(
      z.object({
        metric: AimMetricName,
        line: z.string().max(200),
        template: DrillTemplate,
        /** create_drill params for `template`, filled from the measured data so the drill targets this weakness. */
        params: z.record(z.string(), z.union([z.string(), z.number(), z.boolean()])).optional(),
      }),
    )
    .max(3),
  /** Where misses land and which flick direction overshoots most. null without enough detailed rounds. */
  bias: z
    .object({
      missYawDeg: z.number().nullable(),
      missPitchDeg: z.number().nullable(),
      /** Overshoot share per flick direction. */
      overshootByDir: z.object({ left: z.number().nullable(), right: z.number().nullable(), up: z.number().nullable(), down: z.number().nullable() }),
      line: z.string().max(200),
    })
    .nullable()
    .optional(),
});
export type AimProfile = z.infer<typeof AimProfile>;

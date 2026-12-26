import { z } from "zod";
import { EpochMs, Id, ProbeResult } from "./common.js";
import { GameLook } from "./look.js";
import { MetricName, Outcome } from "./metrics.js";
import { ClipSummary } from "./replay.js";
import { DrillRef, DrillTemplate, Playlist, RoundResult, AiDrill, AiPlaylist, WarmupFocus, AimRound } from "./trainer.js";
import { AiConnectResult, AiConnectState, AiConnectTarget } from "./connect.js";

/**
 * Messages between the in-page adapter and Coach over CDP.
 * page → Coach: Runtime.addBinding("__coach"), payload = JSON string of PageToCoach.
 * Coach → page: Runtime.evaluate calling window[BRIDGE_RECEIVE](msg) with a CoachToPage.
 * No tokens ever go through the page.
 */
export const BRIDGE_BINDING = "__coach";
/** Global the adapter defines; Coach delivers each CoachToPage by calling `window.__coachReceive(msg)`. */
export const BRIDGE_RECEIVE = "__coachReceive";
export const BRIDGE_PROTOCOL = 1;

/** Features the adapter can provide; each is backed by one hook with a probe(). */
export const Feature = z.enum([
  "lobbyButton",
  "badge",
  "panel",
  "roundHistory",
  "playlistsRead",
  "playlistsWrite",
  "drillsRead",
  "drillsWrite",
  "playlistStart",
  "updaterTrigger",
  "pointerLockSleep",
  "gameLook",
  /** Coach's look for openVaim's own screens (CSS only; off during rounds). */
  "skin",
  /** "Replays" in openVaim's home: every analysed match, filterable, opens in the match player. */
  "replaysHome",
  /** Per-target aim data of each trainer round (vAim engine; else the round record only). */
  "aimTelemetry",
  /** "AI coach" section in openVaim's Settings: connect Claude / ChatGPT to the MCP server. */
  "settingsSection",
]);
export type Feature = z.infer<typeof Feature>;

export const FeatureMatrix = z.partialRecord(Feature, ProbeResult);
export type FeatureMatrix = z.infer<typeof FeatureMatrix>;

/**
 * Trainer vs match for one metric a drill type trains (TEMPLATE_FOR_METRIC): the per-match median of |metric|
 * next to the rounds of that drill type played before each match. Deterministic; Coach writes the line.
 */
export const CarryOver = z.object({
  metric: MetricName,
  template: DrillTemplate,
  /** One plain sentence, e.g. "Crosshair placement: better in your last 3 matches, after 40 pre-aim rounds". */
  line: z.string().max(200),
  /** Recent matches vs the ones before (every §7 metric is lower-is-better). */
  trend: z.enum(["better", "worse", "same"]),
  /** How many of the newest matches count as recent. */
  recent: z.number().int().positive(),
  /** Oldest first. rounds = rounds of `template` played after the match before and up to this one. */
  matches: z.array(z.object({ at: EpochMs, median: z.number().nonnegative(), rounds: z.number().int().nonnegative() })).min(3).max(10),
});
export type CarryOver = z.infer<typeof CarryOver>;

/** A clip on the Coach screen: the summary plus the player's own usual value of its metric, for "you usually miss by 2.4°". */
export const PanelClip = ClipSummary.extend({
  /** Baseline median of |dominant| this clip was scored against. null or missing = too few fights yet (provisional). */
  usual: z.number().nonnegative().nullable().optional(),
});
export type PanelClip = z.infer<typeof PanelClip>;

export const PanelState = z.object({
  unreviewed: z.number().int().nonnegative(),
  lastReplay: z
    .object({
      matchId: z.string(),
      map: z.string().nullable(),
      score: z.string().nullable(),
      status: z.string(),
      /** My agent's display name; null when unknown. */
      agent: z.string().max(64).nullable().optional(),
      playedAt: EpochMs.nullable().optional(),
      /** Fights Coach measured in this match (the engagements of its report). */
      fights: z.number().int().nonnegative().nullable().optional(),
    })
    .nullable(),
  clips: z.array(PanelClip).max(3),
  health: z.enum(["ok", "degraded", "down"]),
  update: z.object({
    coach: z.enum(["current", "available", "downloading", "held"]),
    openVaim: z.enum(["current", "available", "unknown"]),
    parser: z.enum(["current", "available", "waiting"]),
  }),
  /** Replays being read right now and how many of this batch are ready ("2 of 5 ready"). Missing or null = none in work. */
  progress: z.object({ ready: z.number().int().nonnegative(), total: z.number().int().positive() }).nullable().optional(),
  /** Trainer vs match, at most two metrics. Missing or empty = too little data; the panel shows nothing. */
  carryOver: z.array(CarryOver).max(2).optional(),
});
export type PanelState = z.infer<typeof PanelState>;

/** One analysed (or pending) match in the Replays home. Text is deterministic; the page filters and sorts. */
/** One mistake of a match as the Replays home shows it (same clip as ClipSummary, without ids and raw values). */
export const MatchClip = z.object({
  /** 0-based, like ClipSummary.round. */
  round: z.number().int().nonnegative(),
  metric: MetricName,
  outcome: Outcome,
  /** The clip's template text: "R7 1:23 · crosshair 12° left of Jett's peek · lost". */
  line: z.string().max(160),
  reviewed: z.boolean(),
});
export type MatchClip = z.infer<typeof MatchClip>;

/** Most matches one matchList carries. */
export const MATCH_LIST_MAX = 500;

export const MatchSummary = z.object({
  matchId: z.string().min(1).max(128),
  /** Map display name ("Ascent"), else the raw map id, else null. */
  map: z.string().max(64).nullable(),
  /** https image of the map (valorant-api listViewIcon/splash) or null; the page falls back to a plain tile. */
  mapImage: z.string().url().max(512).nullable(),
  mode: z.string().max(64).nullable(),
  playedAt: EpochMs.nullable(),
  /** My team first, e.g. "13-7". */
  score: z.string().max(16).nullable(),
  result: z.enum(["win", "loss", "draw"]).nullable(),
  /** My agent's display name. */
  agent: z.string().max(64).nullable(),
  rounds: z.number().int().nonnegative().nullable(),
  /** Top clips (mistakes) in this match and how many are not reviewed yet. */
  mistakes: z.number().int().nonnegative(),
  unreviewed: z.number().int().nonnegative(),
  /** "ready" opens in the match player; others show their state. */
  status: z.enum(["ready", "analyzing", "waiting_for_parser", "failed"]),
  // Additive (a page or Coach without them still works):
  /** My measured aim duels by how they ended (engagements, so not the scoreboard's K/D). `traded` = I died, a teammate got them. */
  duels: z.object({ won: z.number().int().nonnegative(), lost: z.number().int().nonnegative(), traded: z.number().int().nonnegative() }).nullable().optional(),
  /** Duels I shot in, and how many of those first bullets hit the head. */
  firstBullets: z.object({ shot: z.number().int().nonnegative(), head: z.number().int().nonnegative() }).nullable().optional(),
  /** The mistakes themselves, worst first. */
  clips: z.array(MatchClip).max(10).optional(),
  /** Playing time, first round start to last round end. null or missing = unknown (matches analysed before Coach stored it). */
  durationMs: z.number().int().positive().nullable().optional(),
  /** Why it failed or waits, in plain words. */
  reason: z.string().max(200).nullable().optional(),
});
export type MatchSummary = z.infer<typeof MatchSummary>;

/** Where one replay file is in Coach's pipeline. Real steps, reported as they start; there is no percentage. */
export const ReplayStage = z.enum([
  /** In line: Coach reads one replay at a time. */
  "waiting",
  /** vrfkit unpacks the file and Coach loads the match. */
  "reading",
  /** The player's duels are found and measured. */
  "analysing",
  "done",
  "failed",
  /** Recorded on a VALORANT version the installed replay reader does not know yet. */
  "needs_parser",
]);
export type ReplayStage = z.infer<typeof ReplayStage>;

/** One replay file of the current batch. */
export const ReplayJob = z.object({
  /** Stable for this file while Coach runs. */
  id: Id,
  /** MatchSummary.matchId of the same match in matchList; null until the file is registered. */
  matchId: z.string().min(1).max(128).nullable(),
  /** File name, never a path. */
  name: z.string().max(260).nullable(),
  /** When the file was written, which is when the match ended. */
  playedAt: EpochMs.nullable(),
  stage: ReplayStage,
  /** Plain reason for "failed" and "needs_parser"; null otherwise. */
  reason: z.string().max(200).nullable(),
});
export type ReplayJob = z.infer<typeof ReplayJob>;

/** Most jobs one replayProgress lists; total/ready/failed always count all of them. */
export const REPLAY_JOBS_MAX = 100;

/**
 * Everything Coach is reading, whether imported or found in VALORANT's Demos folder. A batch starts with the first file
 * after all earlier ones ended, and stays (all jobs ended) until the next one starts.
 */
export const ReplayProgress = z.object({
  total: z.number().int().nonnegative(),
  ready: z.number().int().nonnegative(),
  /** failed + needs_parser. */
  failed: z.number().int().nonnegative(),
  /** Being read first, then waiting, then failed, then done. */
  jobs: z.array(ReplayJob).max(REPLAY_JOBS_MAX),
});
export type ReplayProgress = z.infer<typeof ReplayProgress>;

/**
 * How a match opens from Replays. "mistakes": every mistake, one after the other, each to be played again as a drill.
 * "fatal": only the three worst. "video": the whole match from round 1, the mistakes marked on its timeline.
 */
export const ReplayMode = z.enum(["mistakes", "fatal", "video"]);
export type ReplayMode = z.infer<typeof ReplayMode>;

/** What the Import button asks Coach to pick: .vrf files, or a folder (its .vrf files, one level down too). */
export const ImportPick = z.enum(["files", "folder"]);
export type ImportPick = z.infer<typeof ImportPick>;

/** Progress of one importReplays: the picker is open, files are being copied, or it ended. Counts are files. */
export const ImportStatus = z.object({
  state: z.enum(["picking", "importing", "done", "canceled", "failed"]),
  /** New replays registered for analysis (they show up in the next matchList as "analyzing"). */
  added: z.number().int().nonnegative(),
  /** Already known to Coach (same file content). */
  duplicates: z.number().int().nonnegative(),
  /** Not a readable .vrf, too big, or the copy failed. */
  rejected: z.number().int().nonnegative(),
  /** Plain reason when state is "failed"; null otherwise. */
  error: z.string().max(200).nullable(),
});
export type ImportStatus = z.infer<typeof ImportStatus>;

// ── page → Coach ───────────────────────────────────────────────────────────

const env = <T extends string, S extends z.ZodRawShape>(type: T, shape: S) =>
  z.object({ v: z.literal(BRIDGE_PROTOCOL), id: Id, type: z.literal(type), ...shape });

/** Screen area in device-independent pixels. */
export const ScreenRect = z.object({ x: z.number().int(), y: z.number().int(), width: z.number().int().positive(), height: z.number().int().positive() });
export type ScreenRect = z.infer<typeof ScreenRect>;

export const PageToCoach = z.discriminatedUnion("type", [
  env("hello", { adapterVersion: z.string(), openVaimVersion: z.string().nullable(), url: z.string() }),
  env("features", { features: FeatureMatrix }),
  env("panelOpened", {}),
  /** `over`: where the game's page is on screen, so the player opens exactly on top of it. */
  env("watchClip", { clipId: Id, over: ScreenRect.optional() }),
  env("trainClip", { clipId: Id }),
  /** Open a match in the match player in `mode`. Without one: the whole match at its first mistake (or its start when it has none). */
  env("watchMatch", { matchId: z.string().min(1).max(128), over: ScreenRect.optional(), mode: ReplayMode.optional() }),
  /** The Replays home was opened: Coach answers with a fresh matchList. */
  env("replaysOpened", {}),
  /**
   * Import button in the Replays home: Coach shows its own file (or folder) picker, copies the chosen .vrf files into
   * its imports folder and analyses them. Paths and bytes never go through the page. Coach answers with importStatus.
   */
  env("importReplays", { pick: ImportPick }),
  env("runWarmup", { focus: WarmupFocus }),
  env("updateAll", {}),
  env("roundResults", { results: z.array(RoundResult) }),
  /** One finished trainer round with aim detail (live, after the round; never while pointer-locked). */
  env("aimRound", { round: AimRound }),
  /** The Settings "AI coach" section was shown: Coach answers with connectState. */
  env("settingsOpened", {}),
  /** "Connect" pressed for Claude or ChatGPT; Coach answers with connectResult (same requestId), then a fresh connectState. */
  env("connectAi", { target: AiConnectTarget }),
  env("drills", { drills: z.array(DrillRef) }),
  env("playlists", { playlists: z.array(Playlist) }),
  /** Crosshair, aspect ratio and gun position from the game's settings; sent on start and when they change. */
  env("gameLook", { look: GameLook }),
  env("pointerLock", { locked: z.boolean() }),
  /** Reply to a CoachToPage request with the same id. */
  env("ack", { ok: z.boolean(), error: z.string().nullable(), result: z.unknown().optional() }),
  env("log", { level: z.enum(["debug", "info", "warn", "error"]), msg: z.string().max(2000) }),
]);
export type PageToCoach = z.infer<typeof PageToCoach>;

// ── Coach → page ───────────────────────────────────────────────────────────

/** How much UI motion Coach adds: full intros, short fades only, or none. */
export const UiMotion = z.enum(["full", "reduced", "off"]);
export type UiMotion = z.infer<typeof UiMotion>;

export const CoachToPage = z.discriminatedUnion("type", [
  env("panelState", { state: PanelState }),
  env("setBadge", { count: z.number().int().nonnegative() }),
  /** Newest first. Sent on attach, after each analysis and on replaysOpened. */
  env("matchList", { matches: z.array(MatchSummary).max(MATCH_LIST_MAX) }),
  /** Answer(s) to importReplays: "picking" and "importing" while it runs, then exactly one of done / canceled / failed. */
  env("importStatus", { status: ImportStatus }),
  /** Sent when a replay enters the pipeline or changes stage, on attach and on replaysOpened. */
  env("replayProgress", { progress: ReplayProgress }),
  env("requestResults", { since: z.number().int().nonnegative() }),
  env("requestDrills", {}),
  env("requestPlaylists", {}),
  env("writeDrill", { drill: AiDrill }),
  env("writePlaylist", { playlist: AiPlaylist }),
  /** targetId = openVaim drill code or playlist id; the envelope id stays the request id. */
  env("deleteAiItem", { kind: z.enum(["drill", "playlist"]), targetId: z.string().min(1).max(128) }),
  env("startPlaylist", { playlistId: Id }),
  env("triggerUpdater", {}),
  env("reprobe", {}),
  /** Turns Coach's openVaim skin on or off and sets its motion level. */
  env("setSkin", { enabled: z.boolean(), motion: UiMotion }),
  /** State for the Settings "AI coach" section. */
  env("connectState", { state: AiConnectState }),
  /** Coach's answer to one connectAi: `requestId` is that message's id; `result.message` is shown as is. */
  env("connectResult", { requestId: Id, result: AiConnectResult }),
]);
export type CoachToPage = z.infer<typeof CoachToPage>;

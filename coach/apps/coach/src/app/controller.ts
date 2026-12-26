/**
 * Phase 4 glue: what Coach does with each message from the in-page panel, and what the panel shows.
 *   features      → apply queued MCP writes (inbox), refresh the panel
 *   panelOpened   → panel state (last replay, top 3 clips, health, update status)
 *   watchClip     → viewer window (3D player) at that clip
 *   replaysOpened → matchList (also sent on attach and after every analysis)
 *   watchMatch    → 3D player for that match, at its first mistake or round 1
 *   (progress)    → replayProgress: every file in the pipeline with its stage, as it changes
 *   importReplays → Coach's own file/folder picker, copy + analyse the .vrf files, importStatus, then matchList
 *   gameLook      → crosshair and display settings for the 3D player
 *   trainClip     → `AI · ` drill that replays that fight (else one for the clip's weakness) in an
 *                   `AI · Train this` playlist, started
 *   runWarmup     → create_warmup + start it
 *   updateAll     → openVaim's own updater (adapter) + Coach's updater
 *   roundResults  → trainer_rounds
 *   aimRound      → aim_rounds (get_aim_profile); on each page load Coach asks once for the rounds it lacks
 *   settingsOpened → connectState (Settings "AI coach")
 *   connectAi     → registers Coach's MCP server with Claude or ChatGPT, then a fresh connectState
 * Nothing is pushed into the page while the pointer is locked in a round (rule 6); it is sent on unlock.
 */
import type { AiConnectResult, AiConnectState, AiConnectTarget, Clip, ClipSummary, CoachConfig, DrillTemplate, GameLook, ImportPick, ImportStatus, PageToCoach, PanelState, ReplayMode } from "@vaim-coach/contracts";
import { drillForClip, mapIdOf, mapNameOf, paramsFor } from "@vaim-coach/drills";
import type { CoachData } from "../api/index.js";
import { buildCarryOver } from "../db/carry-over.js";
import { drainImportQueue } from "../api/import-queue.js";
import { matchList, type MatchListLookups } from "../db/match-list.js";
import type { Logger } from "../api/log.js";
import { NotFoundError, vrfFilesIn, type TrainResult } from "../api/ops.js";
import type { CoachServices } from "../api/services.js";
import type { ViewerService } from "../viewer/service.js";
import type { PageChannel } from "./services.js";

export interface UpdateStatus {
  coach(): PanelState["update"]["coach"];
  parser(): PanelState["update"]["parser"];
  /** Coach's own updater (electron-updater); no-op outside the packaged app. */
  checkCoach(): Promise<void>;
}

export interface ControllerOptions {
  channel: PageChannel;
  data: CoachData;
  services: CoachServices;
  viewer: ViewerService;
  log: Logger;
  updates?: UpdateStatus;
  /** The player's crosshair and display settings, as openVaim has them. */
  onLook?: (look: GameLook) => Promise<void>;
  /** Panel refresh while attached (picks up MCP reviews and background analyses). */
  refreshMs?: number;
  /** Skin and motion settings from config (default: skin on, full motion). */
  ui?: () => CoachConfig["ui"];
  /** Map names/tiles and agent names for the Replays home (valorant-api caches). */
  matches?: MatchListLookups;
  /** Settings "AI coach": assistant status and one-click connect (claude-connect.ts). */
  ai?: { state(): Promise<AiConnectState>; connect(target: AiConnectTarget): Promise<AiConnectResult> };
  /**
   * The Replays home's Import: Coach's own picker (Electron dialog), never the page's. Picked paths (files, or folders
   * for "folder"); null or [] when the user cancels. Omitted (tests without a picker, headless): imports fail politely.
   */
  pickReplays?: (pick: ImportPick) => Promise<readonly string[] | null>;
  /** A round started or ended (a page that loads is in none). */
  onRound?: (playing: boolean) => void;
  /** The user asked to import: a Coach the game started in the background may download what it needs from now on. */
  onImport?: () => void;
}

/** Progress is sent at most this often. */
const PROGRESS_MS = 100;

export const TRAIN_PLAYLIST = "Train this";
const TRAIN_ROUNDS = 3;
export const DEATHS_PLAYLIST = "My deaths";
/** "Play all" in the match player's mistake modes. One playlist: the next match replaces it. */
export const MISTAKES_PLAYLIST = "My mistakes";
/** Tries per death before the next one: enough to fix it, too few to learn it by heart. */
const DEATH_ROUNDS = 2;
/** openVaim's longest playlist. */
const MAX_STEPS = 50;

function summary(c: Clip): ClipSummary {
  const { matchId: _m, engagementId: _e, score: _s, rank: _r, status: _st, note: _n, reviewedAt: _ra, ...rest } = c;
  return rest;
}

export class CoachController {
  private locked = false;
  /** Skin setting last sent to the current page ("" = none yet; reset on every page load). */
  private skinSent = "";
  private dirty = false;
  private matchesDirty = false;
  private attachedOnce = false;
  /** Stored rounds asked for since the last page load (hello). */
  private resultsAsked = false;
  private timer: NodeJS.Timeout | null = null;
  private off: (() => void) | null = null;
  private busy = Promise.resolve();
  private importing: Promise<void> | null = null;
  private queue: Promise<void> = Promise.resolve();
  /** How the last import ended, while no page was there to hear it. */
  private unsent: ImportStatus | null = null;
  private progressTimer: NodeJS.Timeout | null = null;
  private progressDirty = false;
  private stopWatching: (() => void)[] = [];

  constructor(private readonly o: ControllerOptions) {}

  start(): void {
    this.off = this.o.channel.onMessage((m) => {
      this.busy = this.busy.then(() => this.handle(m)).catch((e: unknown) => this.o.log.error("page message failed", { type: m.type, error: String(e).slice(0, 500) }));
    });
    const { ops } = this.o.data;
    this.stopWatching = [
      ops.progress.onChange(() => {
        this.progressTimer ??= setTimeout(() => {
          this.progressTimer = null;
          void this.sendProgress();
        }, PROGRESS_MS);
      }),
      ops.onSettled(() => void this.refreshAll()),
    ];
    this.timer = setInterval(() => void this.refreshPanel(), this.o.refreshMs ?? 30_000);
    this.timer.unref();
  }

  stop(): void {
    this.off?.();
    if (this.timer) clearInterval(this.timer);
    if (this.progressTimer) clearTimeout(this.progressTimer);
    for (const off of this.stopWatching.splice(0)) off();
  }

  /** Every replay being read and its stage. Deferred while the pointer is locked; never throws. */
  async sendProgress(): Promise<void> {
    if (!this.o.channel.attached()) return;
    if (this.locked) {
      this.progressDirty = true;
      return;
    }
    this.progressDirty = false;
    await this.o.channel
      .post({ type: "replayProgress", progress: this.o.data.ops.progress.snapshot() })
      .catch((e: unknown) => void this.o.log.warn("replay progress not sent", { error: String(e).slice(0, 300) }));
  }

  private async sendImportStatus(s: Partial<ImportStatus> & Pick<ImportStatus, "state">): Promise<void> {
    const status: ImportStatus = { added: 0, duplicates: 0, rejected: 0, error: null, ...s };
    const got = await this.o.channel.post({ type: "importStatus", status }).catch((e: unknown) => {
      this.o.log.warn("import status not sent", { error: String(e) });
      return 0;
    });
    this.unsent = got || status.state === "importing" || status.state === "picking" ? null : status;
  }

  /** The page (re)opened its Replays or attached: what it may have missed. */
  private async catchUp(): Promise<void> {
    await this.refreshMatches();
    await this.sendProgress();
    if (this.unsent && this.o.channel.attached()) await this.sendImportStatus(this.unsent);
  }

  /** Takes the replays picked in the game (import-queue), one request after the other. Works without an attached page. */
  importQueued(): Promise<void> {
    this.queue = this.queue
      .then(async () => {
        const taken = await drainImportQueue(this.o.data.paths, this.o.log, async (files) => {
          this.o.onImport?.();
          await this.sendImportStatus({ state: "importing" });
          const counts = await this.o.data.ops.importReplays(files);
          await this.sendImportStatus({ state: "done", ...counts });
        });
        if (taken) await this.refreshMatches();
      })
      .catch(async (e: unknown) => {
        this.o.log.error("import queue failed", { error: String(e).slice(0, 500) });
        await this.sendImportStatus({ state: "failed", error: "These files could not be imported." });
      });
    return this.queue;
  }

  /** Sends the skin setting to the page when it changed (or the page reloaded). Never fails the caller. */
  async sendSkin(): Promise<void> {
    const ui = this.o.ui?.() ?? { skin: true, motion: "full" as const };
    const key = `${ui.skin}:${ui.motion}`;
    if (key === this.skinSent) return;
    this.skinSent = key;
    await this.o.channel.post({ type: "setSkin", enabled: ui.skin, motion: ui.motion })
      .catch((e: unknown) => { this.skinSent = ""; this.o.log.warn("skin not sent", { error: String(e) }); });
  }

  /** Settles when every page message received so far is handled (tests). */
  idle(): Promise<void> {
    return this.busy;
  }

  async handle(m: PageToCoach): Promise<void> {
    const { data, log } = this.o;
    switch (m.type) {
      case "hello":
        log.info("adapter hello", { adapter: m.adapterVersion, openVaim: m.openVaimVersion });
        this.skinSent = "";
        this.resultsAsked = false;
        this.locked = false; // a page that just loaded is in no round
        this.o.onRound?.(false);
        return;
      case "features":
        if (m.features.skin?.ok) await this.sendSkin();
        if (m.features.roundHistory?.ok && !this.resultsAsked) await this.askResults();
        if (!this.attachedOnce) {
          this.attachedOnce = true;
          await data.inbox.process().catch((e: unknown) => log.error("inbox pass failed", { error: String(e) }));
        }
        await this.refreshPanel();
        void this.importQueued();
        if (m.features.settingsSection?.ok) await this.sendConnectState(); // Settings can be open already: Coach was switched on there
        return this.catchUp();
      case "replaysOpened":
        return this.catchUp();
      case "importReplays":
        // Not awaited: the picker stays open as long as the user likes, and other page messages must not wait for it.
        if (!this.importing) this.importing = this.importReplays(m.pick).finally(() => (this.importing = null));
        return;
      case "watchMatch":
        await this.o.viewer.watchMatch(m.matchId, m.over, m.mode).catch((e: unknown) =>
          log.warn("watch match failed", { matchId: m.matchId, error: String(e).slice(0, 500) }),
        );
        return;
      case "panelOpened":
        return this.refreshPanel();
      case "pointerLock":
        this.locked = m.locked;
        this.o.onRound?.(m.locked);
        if (m.locked) this.o.viewer.close(); // nothing runs during a round
        if (!m.locked && this.dirty) await this.refreshPanel();
        if (!m.locked && this.matchesDirty) await this.refreshMatches();
        if (!m.locked && this.progressDirty) await this.sendProgress();
        return;
      case "watchClip":
        await this.o.viewer.watch(m.clipId, m.over);
        return;
      case "gameLook":
        await this.o.onLook?.(m.look);
        return;
      case "trainClip":
        await this.train(m.clipId);
        return;
      case "runWarmup": {
        const w = await data.ops.call("create_warmup", { focus: m.focus });
        if (w.id) await data.ops.call("start_playlist", { id: w.id });
        return;
      }
      case "updateAll":
        await this.updateAll();
        return;
      case "roundResults":
        if (m.results.length) await data.db.insertRoundResults(m.results);
        return;
      case "aimRound":
        await data.db.insertAimRounds([m.round]);
        return;
      case "settingsOpened":
        return this.sendConnectState();
      case "connectAi": {
        const r = await this.o.ai?.connect(m.target);
        if (r) {
          log.info("settings: connect ai", { target: r.target, ok: r.ok, clients: r.clients.map((c) => `${c.client}:${c.status}`) });
          // Coach's exact message, for this request; then the fresh status. Not while a round runs (rule 6).
          if (this.o.channel.attached() && !this.locked) {
            await this.o.channel.post({ type: "connectResult", requestId: m.id, result: r }).catch((e: unknown) => log.warn("connect result failed", { error: String(e).slice(0, 500) }));
          }
        }
        return this.sendConnectState();
      }
      default:
        return;
    }
  }

  /** Settles when the running import (if any) is done (tests). */
  importIdle(): Promise<void> {
    return this.importing ?? Promise.resolve();
  }

  /** Import button: pick, copy and analyse, telling the page how it goes. One import at a time. */
  async importReplays(pick: ImportPick): Promise<void> {
    const status = (s: Partial<ImportStatus> & Pick<ImportStatus, "state">) => this.sendImportStatus(s);
    this.o.onImport?.();
    if (!this.o.pickReplays) {
      await status({ state: "failed", error: "This Coach build can't open a file picker." });
      return;
    }
    try {
      void status({ state: "picking" });
      const picked = (await this.o.pickReplays(pick)) ?? [];
      if (!picked.length) {
        await status({ state: "canceled" });
        return;
      }
      await status({ state: "importing" });
      const files = pick === "folder" ? await vrfFilesIn(picked) : picked;
      const counts = await this.o.data.ops.importReplays(files);
      this.o.log.info("import done", { pick, picked: picked.length, ...counts });
      await status({ state: "done", ...counts });
      await this.refreshMatches();
    } catch (e) {
      this.o.log.error("import failed", { pick, error: String(e).slice(0, 500) });
      await status({ state: "failed", error: "Coach could not import these files. See its log." });
    }
  }

  /** "Train this" on a clip, or on any fight of `matchId`. */
  async train(id: string, matchId?: string): Promise<TrainResult> {
    const { db, ops } = this.o.data;
    const clip = await db.getClip(id);
    const match = clip?.matchId ?? matchId;
    const moment = match
      ? await this.o.viewer.moment(match, clip?.engagementId ?? id).catch((e: unknown) => void this.o.log.warn("train: moment failed", { id, error: String(e).slice(0, 500) }))
      : null;
    let made: { code: string | null; kind: string };
    if (moment) made = { code: await ops.writeDrill(moment, null, { moment: id }), kind: "moment" };
    else if (clip) made = await this.generic(clip);
    else throw new NotFoundError(`no drill for ${id}`);
    const { code, kind } = made;
    if (!code) return { playlist: null, drills: [], started: false };
    const { playlist, started } = await this.play(TRAIN_PLAYLIST, [{ code, rounds: TRAIN_ROUNDS }]);
    this.o.log.info("train this", { id, kind, code, playlist });
    return { playlist, drills: [code], started };
  }

  /** Every death of the match, one after the other; in a mistake mode of the match player, every mistake it steps through. */
  async trainDeaths(matchId: string, mode: ReplayMode = "video"): Promise<TrainResult> {
    const steps = [];
    const drills = mode === "video" ? await this.o.viewer.deaths(matchId) : await this.o.viewer.mistakes(matchId, mode);
    for (const drill of drills.slice(0, MAX_STEPS)) {
      steps.push({ code: await this.o.data.ops.writeDrill(drill, null, { matchId }), rounds: DEATH_ROUNDS });
    }
    if (!steps.length) throw new NotFoundError(mode === "video" ? "no deaths to replay in this match" : "no mistakes to replay in this match");
    const { playlist, started } = await this.play(mode === "video" ? DEATHS_PLAYLIST : MISTAKES_PLAYLIST, steps);
    this.o.log.info("train deaths", { matchId, mode, deaths: steps.length, playlist });
    return { playlist, drills: steps.map((s) => s.code), started };
  }

  private async play(name: string, steps: { code: string; rounds: number }[]): Promise<{ playlist: string | null; started: boolean }> {
    const { ops } = this.o.data;
    const { id } = await ops.call("create_playlist", { name, steps });
    if (!id) return { playlist: null, started: false };
    const started = await ops.call("start_playlist", { id }).then(
      () => true,
      (e: unknown) => (this.o.log.warn("train: start failed", { error: String(e) }), false),
    );
    return { playlist: id, started };
  }

  /** A drill for the clip's weakness, when the fight itself can't be rebuilt. */
  private async generic(clip: Clip): Promise<{ code: string | null; kind: string }> {
    const { db, ops } = this.o.data;
    const report = await db.getReport(clip.matchId);
    const catalog = await this.o.services.listDrills().catch(() => []);
    const choice = drillForClip(clip, { catalog, now: new Date(), map: report?.match.map ?? null }, report);
    if (choice.kind === "existing") return { code: choice.ref.code, kind: "existing" };
    const params = paramsFor(choice.template as DrillTemplate, clip.z, report) as Record<string, string | number | boolean>;
    return { code: (await ops.call("create_drill", { template: choice.template, params })).id, kind: choice.template };
  }

  async updateAll(): Promise<void> {
    const { log } = this.o;
    await Promise.all([
      this.o.channel
        .request({ type: "triggerUpdater" })
        .then((a) => (a.ok ? log.info("openVaim updater triggered", {}) : log.warn("openVaim updater unavailable", { error: a.error })))
        .catch((e: unknown) => log.warn("openVaim updater unavailable", { error: String(e) })),
      (this.o.updates?.checkCoach() ?? Promise.resolve()).catch((e: unknown) => log.warn("coach update check failed", { error: String(e) })),
    ]);
  }

  async panelState(): Promise<PanelState> {
    const { db } = this.o.data;
    const [counts, last, carryOver] = await Promise.all([
      db.counts(),
      db.listReplays(1),
      db.carryOverInput().then(buildCarryOver).catch((e: unknown) => {
        this.o.log.warn("carry-over failed", { error: String(e).slice(0, 500) });
        return [];
      }),
    ]);
    const progress = this.o.data.ops.progress;
    const busy = progress.active() ? progress.snapshot() : null;
    // The newest match, if it is not analysed (yet): being read, failed, or waiting for a newer replay reader.
    const pending = progress.shown().filter((j) => j.stage !== "done").sort((a, b) => (b.playedAt ?? Infinity) - (a.playedAt ?? Infinity))[0];
    const analysed = last[0] ?? null;
    if (pending && (!analysed || (pending.playedAt ?? Infinity) >= (analysed.playedAt ?? analysed.addedAt))) {
      return {
        ...this.panelBase(counts.unreviewed, carryOver),
        progress: busy && { ready: busy.ready, total: busy.total },
        lastReplay: { matchId: pending.matchId ?? pending.id, map: null, score: null, status: pending.status, playedAt: pending.playedAt },
        clips: [],
      };
    }
    const r = analysed;
    const clips = r ? await db.listClips({ matchId: r.matchId, status: "all", limit: 3 }) : [];
    const report = r ? await db.getReport(r.matchId).catch((e: unknown) => {
      this.o.log.warn("panel: report unreadable", { matchId: r.matchId, error: String(e).slice(0, 500) });
      return null;
    }) : null;
    const usual = new Map((report?.metrics ?? []).map((m) => [m.metric, m.provisional ? null : m.baseline]));
    const agent = report?.match.agent ?? null;
    return {
      ...this.panelBase(counts.unreviewed, carryOver),
      progress: busy && { ready: busy.ready, total: busy.total },
      lastReplay: r ? { matchId: r.matchId, map: mapNameOf(mapIdOf(r.map) ?? r.map ?? "") || null, score: r.score, status: r.status,
        // an agent id instead of a name (names were offline at ingest) is not shown
        agent: agent && !/^[0-9a-f]{8}-/i.test(agent) ? agent.slice(0, 64) : null, playedAt: r.playedAt, fights: report?.match.engagements ?? null } : null,
      clips: clips.map((c) => ({ ...summary(c), usual: usual.get(c.dominant) ?? null })),
    };
  }

  private panelBase(unreviewed: number, carryOver: PanelState["carryOver"]): Pick<PanelState, "unreviewed" | "health" | "update" | "carryOver"> {
    const feats = Object.values(this.o.channel.features());
    const failing = feats.filter((f) => !f.ok).length;
    return {
      unreviewed,
      health: !this.o.channel.attached() || !feats.length ? "down" : failing ? "degraded" : "ok",
      update: {
        coach: this.o.updates?.coach() ?? "current",
        openVaim: "unknown",
        parser: this.o.updates?.parser() ?? "current",
      },
      carryOver,
    };
  }

  /** Panel and Replays home: after an analysis (done or failed) and after a review. */
  async refreshAll(): Promise<void> {
    await this.refreshPanel();
    await this.refreshMatches();
  }

  /** Pushes the Replays home list. Deferred while the pointer is locked; never throws. */
  async refreshMatches(): Promise<void> {
    if (!this.o.channel.attached()) return;
    if (this.o.channel.features()["replaysHome"]?.ok === false) return; // the page has no Replays home
    if (this.locked) {
      this.matchesDirty = true;
      return;
    }
    this.matchesDirty = false;
    try {
      const matches = await matchList(this.o.data.db, { ...this.o.matches, warn: (msg, d) => this.o.log.warn(msg, d) });
      await this.o.channel.post({ type: "matchList", matches });
    } catch (e) {
      this.o.log.warn("match list refresh failed", { error: String(e).slice(0, 500) });
    }
  }

  /** Settings "AI coach" status. Only on request (the section is shown only outside a round); never throws. */
  async sendConnectState(): Promise<void> {
    if (!this.o.ai || !this.o.channel.attached() || this.locked) return;
    try {
      await this.o.channel.post({ type: "connectState", state: await this.o.ai.state() });
    } catch (e) {
      this.o.log.warn("connect state failed", { error: String(e).slice(0, 500) });
    }
  }

  /** Asks the page for stored rounds newer than the last aim round Coach has (backfill; duplicates are ignored). Never throws. */
  private async askResults(): Promise<void> {
    this.resultsAsked = true;
    try {
      const since = await this.o.data.db.lastAimRoundAt();
      // not awaited: the page answers with roundResults/aimRound messages that queue behind this one
      this.o.channel.post({ type: "requestResults", since }).catch((e: unknown) => {
        this.resultsAsked = false;
        this.o.log.warn("round backfill not sent", { error: String(e).slice(0, 500) });
      });
    } catch (e) {
      this.resultsAsked = false;
      this.o.log.warn("round backfill failed", { error: String(e).slice(0, 500) });
    }
  }

  /** Pushes the panel state (and badge). Deferred while the pointer is locked. */
  async refreshPanel(): Promise<void> {
    if (!this.o.channel.attached()) return;
    if (this.locked) {
      this.dirty = true;
      return;
    }
    this.dirty = false;
    try {
      await this.o.channel.post({ type: "panelState", state: await this.panelState() });
    } catch (e) {
      this.o.log.warn("panel refresh failed", { error: String(e).slice(0, 500) });
    }
  }
}

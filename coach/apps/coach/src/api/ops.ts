/**
 * One handler per MCP tool (contracts MCP_TOOLS). Used by the Local API
 * (POST /v1/rpc/<tool>) and by the inbox. Input is parsed with the tool's input
 * schema here, output with its output schema, so both callers get contract-checked data.
 */
import { createHash } from "node:crypto";
import { createReadStream } from "node:fs";
import { copyFile, mkdir, readdir, rm, stat, utimes } from "node:fs/promises";
import { basename, dirname, join, resolve } from "node:path";
import {
  AiDrill,
  AiPlaylist,
  MCP_TOOLS,
  type DrillRef,
  type McpOutput,
  type McpToolName,
  type WriteAck,
} from "@vaim-coach/contracts";
import { mapNameOf } from "@vaim-coach/drills";
import type { z } from "zod";
import { pendingMatchId, type CoachDb, type ReplayFile } from "../db/database.js";
import { buildAimProfile } from "../db/aim-profile.js";
import type { CoachPaths } from "../db/paths.js";
import type { Logger } from "./log.js";
import { ProgressTracker } from "./progress.js";
import { UnavailableError, type CoachServices } from "./services.js";

export class NotFoundError extends Error {
  override name = "NotFoundError";
}
export class BadRequestError extends Error {
  override name = "BadRequestError";
}

type In<K extends McpToolName> = z.output<(typeof MCP_TOOLS)[K]["input"]>;
type Handlers = { [K in McpToolName]: (input: In<K>) => Promise<McpOutput<K>> };

export async function sha256File(path: string): Promise<string> {
  const h = createHash("sha256");
  for await (const chunk of createReadStream(path)) h.update(chunk as Buffer);
  return h.digest("hex");
}

export async function newestVrf(dir: string): Promise<string | null> {
  const names = await readdir(dir).catch(() => [] as string[]);
  let best: { path: string; mtime: number } | null = null;
  for (const name of names) {
    if (!name.toLowerCase().endsWith(".vrf")) continue;
    const p = join(dir, name);
    const s = await stat(p).catch(() => null);
    if (s?.isFile() && (!best || s.mtimeMs > best.mtime)) best = { path: p, mtime: s.mtimeMs };
  }
  return best?.path ?? null;
}

/** Most files one import takes (a whole Demos folder is a few dozen). */
export const IMPORT_MAX_FILES = 500;
/** A replay is tens of MB; anything this big is not one. */
export const IMPORT_MAX_BYTES = 1024 * 1024 * 1024;

export interface ImportCounts {
  added: number;
  duplicates: number;
  rejected: number;
}

/** Statuses of a known file that are worth another try. */
const RETRY: readonly ReplayFile["status"][] = ["queued", "failed", "waiting_for_parser"];

const isVrf = (name: string) => name.toLowerCase().endsWith(".vrf");

/** The .vrf files in the picked folders, and one level of subfolders, sorted; at most IMPORT_MAX_FILES. */
export async function vrfFilesIn(dirs: readonly string[]): Promise<string[]> {
  const out: string[] = [];
  const walk = async (dir: string, depth: number) => {
    const entries = await readdir(dir, { withFileTypes: true }).catch(() => []);
    for (const e of entries.sort((a, b) => a.name.localeCompare(b.name))) {
      if (out.length >= IMPORT_MAX_FILES) return;
      if (e.isFile() && isVrf(e.name)) out.push(join(dir, e.name));
      else if (e.isDirectory() && depth > 0) await walk(join(dir, e.name), depth - 1);
    }
  };
  for (const d of dirs) await walk(resolve(d), 1);
  return out;
}

const applied = (id: string | null): WriteAck => ({ status: "applied", id, inboxId: null });

/** A training playlist built from a match: its id, the drill codes in order, and whether openVaim started it. */
export interface TrainResult {
  playlist: string | null;
  drills: string[];
  started: boolean;
}

/**
 * The match player's "Train this" / "All my deaths" (CoachController), for train_fight and train_deaths.
 * The app sets it once the viewer and controller exist; throw NotFoundError when there is nothing to replay.
 */
export interface Trainer {
  /** One fight: a clip id, or an engagement id of `matchId`. */
  fight(id: string, matchId?: string): Promise<TrainResult>;
  deaths(matchId: string): Promise<TrainResult>;
}

export interface OperationsOptions {
  /** How long analyze_replay waits for a result before answering with the current status. */
  analyzeWaitMs?: number;
}

export class Operations {
  private readonly running = new Map<string, Promise<void>>();
  /** Analyses not started yet. One replay is read at a time: each one takes a CPU core and up to a few GB of memory. */
  private line: { file: ReplayFile; run: () => Promise<void>; skip: () => void }[] = [];
  private working = false;
  private stopped = false;
  private held: { until: Promise<void>; release: () => void } | null = null;
  private readonly settled = new Set<() => void>();
  /** Every replay in the pipeline with its stage. */
  readonly progress = new ProgressTracker();
  private trainer: Trainer | null = null;
  readonly handlers: Handlers;

  constructor(
    readonly db: CoachDb,
    readonly services: CoachServices,
    readonly paths: CoachPaths,
    readonly log: Logger,
    private readonly opts: OperationsOptions = {},
  ) {
    this.handlers = this.makeHandlers();
    db.onFileStatus = (sha256, status, detail, matchId) => this.progress.status(sha256, status, detail, matchId);
  }

  /** Called whenever a replay's analysis ended, well or not (its final status is stored). Returns how to stop. */
  onSettled(cb: () => void): () => void {
    this.settled.add(cb);
    return () => void this.settled.delete(cb);
  }

  /** Runs one tool: parses input, calls the handler, parses output. */
  async call<K extends McpToolName>(tool: K, rawInput: unknown): Promise<McpOutput<K>> {
    const spec = MCP_TOOLS[tool];
    const input = spec.input.parse(rawInput ?? {}) as In<K>;
    const out = await (this.handlers[tool] as (i: In<K>) => Promise<McpOutput<K>>)(input);
    return spec.output.parse(out) as McpOutput<K>;
  }

  /** Wires train_fight / train_deaths to the match player's training (the app does this at start). */
  setTrainer(trainer: Trainer): void {
    this.trainer = trainer;
  }

  /** Training writes drills and starts a playlist in openVaim: unavailable (so MCP queues it) until it's attached. */
  private readyTrainer(): Trainer {
    if (!this.trainer) throw new UnavailableError("training is not available yet");
    if (!this.services.openVaimAttached()) throw new UnavailableError("openVaim is not attached");
    return this.trainer;
  }

  private trained(r: TrainResult): McpOutput<"train_fight"> {
    return { ...applied(r.playlist), drills: r.drills, started: r.started };
  }

  /** Settles when every background analysis started so far is done (tests, shutdown). */
  async idle(): Promise<void> {
    while (this.running.size) await Promise.allSettled([...this.running.values()]);
  }

  /** Registers a .vrf by content and starts analysis in the background. Used by the Demos watcher too. */
  async ingestFile(pathOrLatest: string): Promise<ReplayFile> {
    const demos = this.services.config().demos.folder ?? this.paths.demos;
    const path = pathOrLatest === "latest" ? await newestVrf(demos) : resolve(pathOrLatest);
    if (!path) throw new NotFoundError(`no .vrf files in ${demos}`);
    if (!path.toLowerCase().endsWith(".vrf")) throw new BadRequestError("path must point to a .vrf file");
    const s = await stat(path).catch(() => null);
    if (!s?.isFile()) throw new NotFoundError(`file not found: ${path}`);

    const sha256 = await sha256File(path);
    const { file, created } = await this.db.registerFile({ sha256, sourcePath: path, fileSize: s.size });
    // Retry files that never finished or failed; a parser pack update may have landed since.
    if (created || RETRY.includes(file.status)) {
      this.track(file, s.mtimeMs, file.status === "failed" || file.status === "waiting_for_parser");
      this.startAnalysis(file);
    }
    return file;
  }

  /** Reads what an earlier run of Coach left unfinished (it was closed or crashed meanwhile). */
  async resume(): Promise<void> {
    await this.restart(await this.db.listFiles(["queued", "converting", "ingesting", "analyzing"]), false);
  }

  /** Tries the replays again that wait for a newer replay reader (one was just installed). */
  async retryWaiting(): Promise<void> {
    await this.restart(await this.db.listFiles(["waiting_for_parser"]), true);
  }

  private async restart(files: ReplayFile[], quiet: boolean): Promise<void> {
    for (const f of files) {
      if (this.running.has(f.sha256)) continue;
      const s = await stat(f.sourcePath).catch(() => null);
      if (this.running.has(f.sha256)) continue;
      if (!s?.isFile()) {
        await this.db.setFileStatus(f.sha256, "failed", "the replay file is gone");
        continue;
      }
      this.track(f, s.mtimeMs, quiet);
      this.startAnalysis(f);
    }
  }

  /** Lists a file in the progress (unless it is being read already). Copies in imports/ are named by hash: no name. */
  private track(file: ReplayFile, mtimeMs: number, quiet: boolean): void {
    if (this.progress.has(file.sha256)) return;
    const name = dirname(file.sourcePath) === this.paths.imports ? null : basename(file.sourcePath);
    const playedAt = Math.round(mtimeMs);
    this.progress.link(this.progress.add({ name, playedAt, quiet }), file.sha256, file.matchId ?? pendingMatchId(file.sha256), playedAt);
  }

  /**
   * The Replays home's Import: each .vrf is copied into <home>/imports (named by content, so the user may move or
   * delete the original), registered and analysed in the background. A file Coach already has counts as a duplicate;
   * one that is not a readable .vrf (or fails to copy) as rejected. Never throws for a single file. A known file that
   * failed or waits for a newer replay reader is tried again. All files are in `progress` before the first is copied.
   */
  async importReplays(files: readonly string[]): Promise<ImportCounts> {
    const out: ImportCounts = { added: 0, duplicates: 0, rejected: Math.max(0, files.length - IMPORT_MAX_FILES) };
    const picked = files.slice(0, IMPORT_MAX_FILES).map((raw) => ({ src: resolve(raw), job: this.progress.add({ name: basename(raw) }) }));
    await mkdir(this.paths.imports, { recursive: true });
    for (const { src, job } of picked) {
      try {
        const s = await stat(src).catch(() => null);
        if (!isVrf(src) || !s?.isFile() || s.size === 0 || s.size > IMPORT_MAX_BYTES) {
          out.rejected++;
          this.progress.fail(job, s ? "not a .vrf replay" : "file is gone");
          continue;
        }
        const playedAt = Math.round(s.mtimeMs);
        const sha256 = await sha256File(src);
        const known = await this.db.getFile(sha256);
        if (known && (!RETRY.includes(known.status) || this.running.has(sha256) || (await stat(known.sourcePath).catch(() => null)))) {
          out.duplicates++;
          if (RETRY.includes(known.status) || this.running.has(sha256)) {
            this.progress.link(job, sha256, known.matchId ?? pendingMatchId(sha256), playedAt);
            this.startAnalysis(known);
          } else this.progress.drop(job);
          continue;
        }
        const dest = join(this.paths.imports, `${sha256.slice(0, 16)}.vrf`);
        await copyFile(src, dest).catch(async (e: unknown) => {
          await rm(dest, { force: true }).catch(() => undefined);
          throw new Error(`copy failed: ${String(e)}`);
        });
        await utimes(dest, s.atime, s.mtime).catch(() => undefined); // the modified time is when it was played
        if (known) await this.db.setFileSource(sha256, dest);
        const { file, created } = await this.db.registerFile({ sha256, sourcePath: dest, fileSize: s.size });
        if (created) out.added++;
        else out.duplicates++;
        this.progress.link(job, sha256, file.matchId ?? pendingMatchId(sha256), playedAt);
        this.startAnalysis(file);
      } catch (e) {
        out.rejected++;
        this.progress.fail(job, e instanceof Error ? e.message : String(e));
        this.log.warn("import: file skipped", { path: src, error: String(e).slice(0, 300) });
      }
    }
    this.log.info("replays imported", { ...out });
    return out;
  }

  private startAnalysis(file: ReplayFile): void {
    if (this.stopped || this.running.has(file.sha256)) return;
    let skip = () => {};
    const skipped = new Promise<void>((r) => (skip = r));
    let started = () => {};
    const turn = new Promise<void>((r) => (started = r));
    const run = async () => {
      try {
        this.log.info("analysis start", { sha256: file.sha256, path: file.sourcePath });
        await this.services.analyzeReplay(file, this.db);
        this.log.info("analysis end", { sha256: file.sha256 });
      } catch (e) {
        if (e instanceof UnavailableError) {
          this.log.warn("analysis unavailable, left queued", { sha256: file.sha256, error: e.message });
          this.progress.dropFile(file.sha256);
          return;
        }
        const msg = e instanceof Error ? e.message : String(e);
        this.log.error("analysis failed", { sha256: file.sha256, error: msg });
        await this.db.setFileStatus(file.sha256, "failed", msg.slice(0, 500)).catch(() => undefined);
      }
    };
    const job = Promise.race([turn, skipped]).finally(() => this.running.delete(file.sha256));
    this.running.set(file.sha256, job);
    this.line.push({ file, skip, run: () => run().finally(started) });
    void this.work();
  }

  /** While a round is played no further replay is started (rule 6). The one being read goes on. */
  hold(on: boolean): void {
    if (on && !this.held && !this.stopped) {
      let release = () => {};
      const until = new Promise<void>((r) => (release = r));
      this.held = { until, release };
    } else if (!on) {
      this.held?.release();
      this.held = null;
    }
  }

  private async work(): Promise<void> {
    if (this.working) return;
    this.working = true;
    for (;;) {
      while (this.held) await this.held.until;
      const next = this.line.shift();
      if (!next) break;
      await next.run();
      await this.running.get(next.file.sha256);
      for (const cb of this.settled) cb();
    }
    this.working = false;
  }

  /** Shutdown: finishes the replay being read, leaves the others queued for the next start (resume). */
  async stop(): Promise<void> {
    this.stopped = true;
    this.hold(false);
    for (const w of this.line.splice(0)) w.skip();
    await this.idle();
  }

  private async waitFor(sha256: string, ms: number): Promise<void> {
    const job = this.running.get(sha256);
    if (!job || ms <= 0) return;
    let timer: NodeJS.Timeout | undefined;
    await Promise.race([job, new Promise((r) => (timer = setTimeout(r, ms)))]);
    clearTimeout(timer);
  }

  async writeDrill(drill: AiDrill, template: string | null, params: unknown): Promise<string> {
    const valid = AiDrill.parse(drill); // rule 7 backstop: "AI · " name + format, before anything is written
    const snapshot = await this.services.writeDrill(valid);
    await this.db.recordDrill({ drill: valid, template, params, snapshot });
    // openVaim's Creator assigns its own code on save; the snapshot carries it (that's what playlists and undo use).
    this.log.info("drill written", { code: snapshot.targetId, shareCode: valid.item.shareCode, name: valid.item.name, template });
    return snapshot.targetId;
  }

  /** Refuses codes openVaim doesn't have, so a made-up or mistyped one never ends as "Missing drill". */
  private async checkSteps(steps: readonly { code: string }[]): Promise<void> {
    const known = await this.services.listDrills();
    // Without openVaim's own lists (older version, lobby not loaded) we can't tell.
    if (!known.some((d) => d.source === "training" || d.source === "community" || d.source === "target")) return;
    const codes = new Set(known.map((d) => d.code));
    const bad = [...new Set(steps.map((s) => s.code))].filter((c) => !codes.has(c));
    if (bad.length) throw new BadRequestError(`unknown drill codes: ${bad.slice(0, 10).join(", ")} (use codes from list_drills or create_drill)`);
  }

  private async writePlaylist(pl: AiPlaylist, kind: "playlist" | "warmup"): Promise<AiPlaylist> {
    const valid = AiPlaylist.parse(pl);
    const snapshot = await this.services.writePlaylist(valid);
    await this.db.recordPlaylist({ playlist: valid, kind, snapshot });
    this.log.info("playlist written", { id: valid.id, name: valid.name, kind });
    return valid;
  }

  private makeHandlers(): Handlers {
    const { db, services } = this;
    return {
      get_profile_summary: async () => {
        const [counts, baseline, topWeaknesses, last] = await Promise.all([
          db.counts(),
          db.metricComparison(),
          db.topWeaknesses(),
          db.listReplays(1),
        ]);
        const report = last[0] ? await db.getReport(last[0].matchId) : null;
        return {
          riotId: services.config().riotId,
          replays: counts.replays,
          engagements: counts.engagements,
          unreviewedClips: counts.unreviewed,
          baseline,
          bias: report?.bias ?? null,
          topWeaknesses,
          lastTrainedAt: counts.lastTrainedAt,
        };
      },

      analyze_replay: async ({ path }) => {
        const file = await this.ingestFile(path);
        await this.waitFor(file.sha256, this.opts.analyzeWaitMs ?? 20_000);
        const now = (await db.getFile(file.sha256)) ?? file;
        const report = now.matchId && now.status === "done" ? await db.getReport(now.matchId) : null;
        return {
          replay: { matchId: now.matchId ?? pendingMatchId(now.sha256), status: now.status, statusDetail: now.statusDetail },
          report,
        };
      },

      list_clips: async ({ status, limit }) => {
        const clips = await db.listClips({ status, limit });
        return { clips: clips.map(({ note, ...c }) => ({ ...c, hasNote: note !== null })) };
      },

      get_clip: async ({ id }) => {
        const clip = await db.getClip(id);
        if (!clip) throw new NotFoundError(`clip not found: ${id}`);
        return { clip };
      },

      mark_clip_reviewed: async ({ id, note }) => {
        const clip = await db.markReviewed(id, note);
        if (!clip) throw new NotFoundError(`clip not found: ${id}`);
        this.log.info("clip reviewed", { id });
        return applied(id);
      },

      list_drills: async ({ aiOnly, source, query, limit }) => {
        let drills: DrillRef[];
        try {
          drills = await services.listDrills();
        } catch (e) {
          if (!(e instanceof UnavailableError)) throw e;
          // openVaim not attached: we can still list what Coach created.
          drills = (await db.listCreatedDrills()).map((d) => ({
            code: d.code,
            name: d.name,
            type: d.drill.item.type,
            mapId: d.drill.item.mapId,
            ai: true,
            source: "ai" as const,
          }));
        }
        const words = (query ?? "").toLowerCase().split(/\s+/).filter(Boolean);
        const hits = drills.filter((d) => {
          if ((aiOnly && !d.ai) || (source && d.source !== source)) return false;
          const hay = [d.name, d.mapId, d.mapId && mapNameOf(d.mapId), d.type, d.skill].filter(Boolean).join(" ").toLowerCase();
          return words.every((w) => hay.includes(w));
        });
        return { drills: hits.slice(0, limit), total: hits.length };
      },

      create_drill: async ({ template, params }) => {
        const drill = await services.buildDrill(template, params);
        return applied(await this.writeDrill(drill, template, params));
      },

      create_playlist: async ({ name, steps }) => {
        await this.checkSteps(steps);
        const pl = await this.writePlaylist(await services.buildPlaylist(name, steps), "playlist");
        return applied(pl.id);
      },

      create_warmup: async ({ focus }) => {
        const last = (await db.listReplays(1))[0];
        const pl = await services.buildWarmup({
          focus: focus ?? "auto",
          lastReport: last ? await db.getReport(last.matchId) : null,
          metrics: await db.metricComparison(),
        });
        const written = await this.writePlaylist(pl, "warmup");
        return { ...applied(written.id), playlist: written };
      },

      start_playlist: async ({ id }) => {
        await services.startPlaylist(id);
        this.log.info("playlist started", { id });
        return applied(id);
      },

      train_fight: async ({ clipId, matchId, engagementId }) => {
        const trainer = this.readyTrainer();
        if (clipId !== undefined) {
          if (!(await db.getClip(clipId))) throw new NotFoundError(`clip not found: ${clipId}`);
          return this.trained(await trainer.fight(clipId));
        }
        if (matchId === undefined || engagementId === undefined) throw new BadRequestError("give clipId, or matchId and engagementId");
        return this.trained(await trainer.fight(engagementId, matchId));
      },

      train_deaths: async ({ matchId }) => this.trained(await this.readyTrainer().deaths(matchId)),

      get_training_results: async ({ since }) => db.listRoundResults(since, 500),

      get_aim_profile: async ({ rounds }) => buildAimProfile(await db.listAimProfileRounds(rounds), rounds),
    };
  }
}

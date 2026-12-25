/**
 * CoachServices.analyzeReplay: .vrf → vrfkit export (child process, timeout,
 * SHA-checked) → Parquet ingest → analysis in a worker thread → DuckDB. The Parquet export is kept
 * forever under <home>/replays/<sha16>/ so the viewer can rebuild tracks after Act end.
 */
import { existsSync } from "node:fs";
import { rm, stat } from "node:fs/promises";
import { join } from "node:path";
import type { CoachConfig, Player } from "@vaim-coach/contracts";
import {
  analyzeInWorker,
  exportReplay,
  ingestExport,
  matchScore,
  resolveIdentity,
  DERIVED,
  type AnalyzeInput,
  type ExportStatus,
  type MatchData,
  type ParserPack,
  type WorkerOutcome,
} from "@vaim-coach/replay";
import type { Logger } from "../api/log.js";
import type { CoachDb, ReplayFile } from "../db/database.js";
import type { CoachPaths } from "../db/paths.js";

/** vrfkit + ingest, injectable so tests can feed a synthetic match. */
export interface MatchLoader {
  exportTo(file: ReplayFile, outDir: string): Promise<ExportStatus>;
  ingest(exportDir: string): Promise<MatchData>;
}

export interface AnalyzerOptions {
  paths: CoachPaths;
  config: () => CoachConfig;
  meSubject: () => string | null;
  /** Zero-touch identity: find my PUUID among the match players when none is saved yet. */
  detectMe?: (subjects: string[]) => Promise<string | null>;
  /** Persist a detected PUUID (identity.json). */
  rememberMe?: (subject: string) => Promise<void>;
  parserPack: () => ParserPack | null;
  log: Logger;
  loader?: MatchLoader;
  /** Parquet ingest for the default loader (Coach passes agent names). */
  ingest?: (exportDir: string) => Promise<MatchData>;
  run?: (input: AnalyzeInput) => Promise<WorkerOutcome>;
  /** Worker entry for analyzeInWorker in the bundled app (dist/worker.mjs). */
  workerUrl?: URL;
  now?: () => number;
  /** Map collision for line of sight (replay cm triangles), null when not available. Failure falls back to the walk grid. */
  walls?: (map: string) => Promise<Float32Array | null>;
}

/** History window for the rolling baseline. */
const HISTORY = 200;

export const exportDirFor = (paths: CoachPaths, sha256: string) => join(paths.replays, sha256.slice(0, 16));

/** Done when vrfkit and every derived table finished (a crash mid-export leaves no manifest/profiles). */
const exported = (dir: string) => existsSync(join(dir, "manifest.json")) && existsSync(join(dir, DERIVED.gunfight));

/** First round start to last round end, from the rounds alone. null when the replay does not say when the last one ended. */
export function playingTime(rounds: MatchData["rounds"]): number | null {
  const from = rounds[0]?.start_ms;
  const to = rounds.at(-1)?.end_ms;
  return from !== undefined && to != null && to > from ? Math.round(to - from) : null;
}

export function createAnalyzer(o: AnalyzerOptions): (file: ReplayFile, db: CoachDb) => Promise<void> {
  const now = o.now ?? Date.now;
  const loader: MatchLoader = o.loader ?? {
    async exportTo(file, outDir) {
      const pack = o.parserPack();
      if (!pack) return { status: "waiting_for_parser", detail: "no parser pack installed" };
      const cfg = o.config().vrfkit;
      return exportReplay({ vrfPath: file.sourcePath, outDir, pack, timeoutMs: cfg.timeoutMs, maxRssMb: cfg.memCapMb });
    },
    ingest: o.ingest ?? ((exportDir) => ingestExport({ exportDir })),
  };
  const run = o.run ?? ((input: AnalyzeInput) => analyzeInWorker(input, o.workerUrl ? { workerUrl: o.workerUrl } : {}));

  return async function analyzeReplay(file, db) {
    const dir = exportDirFor(o.paths, file.sha256);
    if (!exported(dir)) {
      await db.setFileStatus(file.sha256, "converting");
      await rm(dir, { recursive: true, force: true }); // vrfkit wants a new or empty folder
      const r = await loader.exportTo(file, dir);
      if (r.status === "waiting_for_parser") {
        await db.setFileStatus(file.sha256, "waiting_for_parser", r.detail.slice(0, 500));
        o.log.warn("replay waiting for parser", { sha256: file.sha256, detail: r.detail });
        return;
      }
      if (r.status === "failed") throw new Error(`vrfkit ${r.step}: ${r.detail}`);
    }

    await db.setFileStatus(file.sha256, "ingesting");
    const match = await loader.ingest(dir);

    await db.setFileStatus(file.sha256, "analyzing", null, match.match_id);
    const config = o.config();
    let meSubject = o.meSubject();
    if (!meSubject && o.detectMe) {
      meSubject = await o.detectMe(match.players.map((p) => p.subject)).catch((e: unknown) => {
        o.log.warn("identity detection failed", { error: String(e) });
        return null;
      });
      if (meSubject) {
        o.log.info("identity detected", { matchId: match.match_id });
        await o.rememberMe?.(meSubject).catch((e: unknown) => o.log.warn("identity save failed", { error: String(e) }));
      }
    }
    const history = await db.listEngagements({ excludeMatchId: match.match_id, limit: HISTORY });
    const at = now();
    let walls: Float32Array | null = null;
    if (o.walls && match.map) {
      walls = await o.walls(match.map).catch((e: unknown) => {
        o.log.warn("map walls unavailable, using the walk grid", { map: match.map, error: String(e) });
        return null;
      });
    }
    // VALORANT writes the .vrf when the match ends: its modified time is when it was played.
    const playedAt = await stat(file.sourcePath).then((s) => Math.round(s.mtimeMs), () => null);
    const outcome = await run({ match, meSubject, history, config, now: at, meta: { playedAt }, ...(walls ? { walls } : {}) });
    if (!outcome.ok) throw new Error(outcome.error);
    const res = outcome.result;
    if (res.status === "identity_unresolved") {
      // Left as failed with the candidates; once identity.json has the PUUID the next ingest retries it.
      const who = res.candidates.map((c) => `${c.agent ?? "?"}=${c.subject}`).join(", ");
      const detail = res.reason === "me_not_configured" ? `set meSubject (your PUUID) in identity.json. Players: ${who}` : `your PUUID is not in this match. Players: ${who}`;
      throw new Error(detail);
    }

    const id = resolveIdentity(match, meSubject);
    const final = id.ok ? matchScore(match, id.teamOf, id.me) : null;
    if (!final) o.log.info("match score unknown", { matchId: match.match_id });
    const players: Player[] = match.players.map((p) => ({
      matchId: match.match_id,
      characterNetGuid: String(p.character_net_guids[0] ?? ""),
      subject: p.subject,
      riotId: p.subject === meSubject ? config.riotId : null,
      agent: p.agent,
      team: p.team,
      isMe: p.subject === meSubject,
    }));
    await db.saveAnalysis({
      replay: {
        matchId: match.match_id,
        sourcePath: file.sourcePath,
        sourceSha256: file.sha256,
        status: "done",
        statusDetail: null,
        gameBuild: match.build,
        map: match.map,
        mode: null,
        playedAt,
        addedAt: file.addedAt,
        analyzedAt: at,
        score: final?.score ?? null,
        rounds: match.rounds.length,
        durationMs: playingTime(match.rounds),
      },
      players,
      calibration: res.calibrationRow,
      engagements: res.engagements,
      clips: res.clips.map(({ status: _s, note: _n, reviewedAt: _r, ...c }) => c),
      report: res.report,
      baseline: res.baseline,
    });
    o.log.info("replay analysed", { matchId: match.match_id, engagements: res.engagements.length, clips: res.clips.length });
  };
}


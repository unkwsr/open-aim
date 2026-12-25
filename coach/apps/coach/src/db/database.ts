import { mkdirSync } from "node:fs";
import { dirname } from "node:path";
import { DuckDBInstance, type DuckDBConnection, type DuckDBValue } from "@duckdb/node-api";
import {
  AiDrill,
  AimRound,
  AiPlaylist,
  Baseline,
  Calibration,
  Clip,
  Engagement,
  MatchClip,
  MatchSummary,
  MetricBaseline,
  MetricName,
  METRIC_NAMES,
  Player,
  Replay,
  ReplayStatus,
  RoundResult,
  UndoSnapshot,
  WeaknessReport,
  type ClipStatus,
  type InboxResult,
  type MetricComparison,
  type MetricValues,
} from "@vaim-coach/contracts";
import { z } from "zod";
import { MIGRATIONS } from "./schema.js";
import { summarize, type ProfileRound, type RoundSummary } from "./aim-profile.js";
import { compactRound, expandRound, PRUNE_EVERY, RETENTION, type RetentionLimits } from "./aim-retention.js";

type Params = Record<string, DuckDBValue>;
type Row = Record<string, unknown>;

interface Tx {
  run(sql: string, params?: Params): Promise<void>;
  all(sql: string, params?: Params): Promise<Row[]>;
}

/** A .vrf Coach has seen, before or after vrfkit has given it a match id. */
export const ReplayFile = z.object({
  sha256: z.string(),
  sourcePath: z.string(),
  fileSize: z.number().int().nonnegative(),
  matchId: z.string().nullable(),
  status: ReplayStatus,
  statusDetail: z.string().nullable(),
  addedAt: z.number().int(),
  updatedAt: z.number().int(),
});
export type ReplayFile = z.infer<typeof ReplayFile>;

/** What packages/replay hands back for one analysed match. Clip review state is not part of it. */
export const AnalysisResult = z.object({
  replay: Replay,
  players: z.array(Player),
  calibration: Calibration.nullable(),
  engagements: z.array(Engagement),
  clips: z.array(Clip.omit({ status: true, note: true, reviewedAt: true })),
  report: WeaknessReport,
  baseline: Baseline.nullable(),
});
export type AnalysisResult = z.input<typeof AnalysisResult>;

export const CreatedDrill = z.object({
  code: z.string(),
  name: z.string(),
  template: z.string().nullable(),
  drill: AiDrill,
  createdAt: z.number().int(),
});
export type CreatedDrill = z.infer<typeof CreatedDrill>;

export const CreatedPlaylist = z.object({
  id: z.string(),
  kind: z.enum(["playlist", "warmup"]),
  playlist: AiPlaylist,
  createdAt: z.number().int(),
});
export type CreatedPlaylist = z.infer<typeof CreatedPlaylist>;

/**
 * One row of the Replays home, as stored (match-list.ts resolves names and images into a MatchSummary).
 * Matches that are analysed come from `replays`; files still in the pipeline (or stuck) come from `replay_files`.
 */
export const MatchRow = z.object({
  matchId: z.string(),
  map: z.string().nullable(),
  mode: z.string().nullable(),
  playedAt: z.number().int().nullable(),
  addedAt: z.number().int(),
  score: z.string().nullable(),
  rounds: z.number().int().nonnegative().nullable(),
  status: ReplayStatus,
  statusDetail: z.string().nullable(),
  durationMs: z.number().int().positive().nullable(),
  /** players.agent where is_me: a display name, or the agent UUID when names were offline at ingest. */
  agent: z.string().nullable(),
  /** players.team where is_me (the replay's team id). */
  team: z.string().nullable(),
  clips: z.number().int().nonnegative(),
  unreviewed: z.number().int().nonnegative(),
  /** Engagement outcomes and first bullets; null when the match has no measured duel. */
  duels: MatchSummary.shape.duels.unwrap(),
  firstBullets: MatchSummary.shape.firstBullets.unwrap(),
  /** The match's clips, worst first. */
  topClips: z.array(MatchClip),
});
export type MatchRow = z.infer<typeof MatchRow>;

/** What carryOverInput() reads; carry-over.ts turns it into PanelState.carryOver. */
export const CarryOverInput = z.object({
  matches: z.array(z.object({ matchId: z.string(), at: z.number().int().nonnegative() })),
  medians: z.array(z.object({ matchId: z.string(), metric: z.string(), median: z.number().nonnegative(), n: z.number().int().nonnegative() })),
  dominants: z.array(z.object({ metric: z.string(), count: z.number().int().nonnegative() })),
  rounds: z.array(z.object({ matchId: z.string(), code: z.string(), name: z.string().nullable(), template: z.string().nullable(), n: z.number().int().positive() })),
});
export type CarryOverInput = z.infer<typeof CarryOverInput>;

const num = (v: unknown): number => (typeof v === "number" ? v : Number(v));
const numOrNull = (v: unknown): number | null => (v === null || v === undefined ? null : num(v));
const strOrNull = (v: unknown): string | null => (v === null || v === undefined ? null : String(v));
const json = (v: unknown): unknown => (typeof v === "string" ? JSON.parse(v) : v);
const must = <T>(v: T | undefined): T => {
  if (v === undefined) throw new Error("row vanished inside its own transaction");
  return v;
};
const TERMINAL: ReplayStatus[] = ["done", "failed", "waiting_for_parser"];

export const pendingMatchId = (sha256: string) => `sha256:${sha256.slice(0, 16)}`;

function fileFromRow(r: Row): ReplayFile {
  return ReplayFile.parse({
    sha256: r["sha256"],
    sourcePath: r["source_path"],
    fileSize: num(r["file_size"]),
    matchId: strOrNull(r["match_id"]),
    status: r["status"],
    statusDetail: strOrNull(r["status_detail"]),
    addedAt: num(r["added_at"]),
    updatedAt: num(r["updated_at"]),
  });
}

function replayFromRow(r: Row): Replay {
  return Replay.parse({
    matchId: r["match_id"],
    sourcePath: r["source_path"],
    sourceSha256: strOrNull(r["source_sha256"]),
    status: r["status"],
    statusDetail: strOrNull(r["status_detail"]),
    gameBuild: strOrNull(r["game_build"]),
    map: strOrNull(r["map"]),
    mode: strOrNull(r["mode"]),
    playedAt: numOrNull(r["played_at"]),
    addedAt: num(r["added_at"]),
    analyzedAt: numOrNull(r["analyzed_at"]),
    score: strOrNull(r["score"]),
    rounds: numOrNull(r["rounds"]),
    durationMs: numOrNull(r["duration_ms"]),
  });
}

function clipFromRow(r: Row): Clip {
  return Clip.parse({
    id: r["id"],
    matchId: r["match_id"],
    engagementId: r["engagement_id"],
    rank: num(r["rank"]),
    round: num(r["round"]),
    t_round: r["t_round"],
    t_replay_ms: num(r["t_replay_ms"]),
    enemy_agent: strOrNull(r["enemy_agent"]),
    weapon: strOrNull(r["weapon"]),
    dominant: r["dominant"],
    value: num(r["value"]),
    z: num(r["z"]),
    score: num(r["score"]),
    outcome: r["outcome"],
    line: r["line"],
    status: r["reviewed_at"] === null || r["reviewed_at"] === undefined ? "unreviewed" : "reviewed",
    note: strOrNull(r["note"]),
    reviewedAt: numOrNull(r["reviewed_at"]),
  });
}

const CLIP_SELECT = `SELECT c.*, r.reviewed_at, r.note FROM clips c LEFT JOIN reviews r ON r.clip_id = c.id`;

/**
 * Coach's data layer over DuckDB. Coach holds the only read-write handle; the MCP
 * server opens read-only while Coach is down (DuckDB allows one writer process).
 * All access is serialised on one connection, and every row is parsed with the
 * contracts before it leaves this class.
 */
export class CoachDb {
  private queue: Promise<unknown> = Promise.resolve();

  /** Told after every pipeline status change of a file (progress tracking). */
  onFileStatus: ((sha256: string, status: ReplayStatus, detail: string | null, matchId: string | null) => void) | null = null;

  private constructor(
    private readonly instance: DuckDBInstance,
    private readonly conn: DuckDBConnection,
    readonly readOnly: boolean,
    private readonly now: () => number,
  ) {}

  static async open(path: string, opts: { readOnly?: boolean; now?: () => number } = {}): Promise<CoachDb> {
    const readOnly = opts.readOnly ?? false;
    if (path !== ":memory:" && !readOnly) mkdirSync(dirname(path), { recursive: true });
    const instance = await DuckDBInstance.create(path, readOnly ? { access_mode: "READ_ONLY" } : {});
    const conn = await instance.connect();
    const db = new CoachDb(instance, conn, readOnly, opts.now ?? Date.now);
    if (!readOnly) {
      await db.migrate();
      await db.pruneAimRounds().catch(() => undefined); // retention at startup; a failure only skips it
    }
    return db;
  }

  close(): void {
    this.conn.closeSync();
    this.instance.closeSync();
  }

  // ── plumbing ─────────────────────────────────────────────────────────────

  private readonly tx: Tx = {
    run: async (sql, params) => {
      await this.conn.run(sql, params);
    },
    all: async (sql, params) => (await this.conn.runAndReadAll(sql, params)).getRowObjectsJson() as Row[],
  };

  private serial<T>(fn: () => Promise<T>): Promise<T> {
    const next = this.queue.then(fn);
    this.queue = next.catch(() => undefined);
    return next;
  }

  private read<T>(fn: (t: Tx) => Promise<T>): Promise<T> {
    return this.serial(() => fn(this.tx));
  }

  private write<T>(fn: (t: Tx) => Promise<T>): Promise<T> {
    if (this.readOnly) return Promise.reject(new Error("database is open read-only"));
    return this.serial(async () => {
      await this.tx.run("BEGIN TRANSACTION");
      try {
        const out = await fn(this.tx);
        await this.tx.run("COMMIT");
        return out;
      } catch (e) {
        await this.tx.run("ROLLBACK");
        throw e;
      }
    });
  }

  schemaVersion(): Promise<number> {
    return this.read(async (t) => {
      const has = await t.all("SELECT count(*) AS n FROM information_schema.tables WHERE table_name = 'schema_version'");
      if (num(has[0]?.["n"]) === 0) return 0;
      const v = await t.all("SELECT coalesce(max(version), 0) AS v FROM schema_version");
      return num(v[0]?.["v"]);
    });
  }

  private async migrate(): Promise<void> {
    await this.serial(() => this.tx.run("CREATE TABLE IF NOT EXISTS schema_version (version INTEGER PRIMARY KEY, applied_at BIGINT)"));
    const current = await this.schemaVersion();
    for (const [i, sql] of MIGRATIONS.entries()) {
      if (i < current) continue;
      await this.write(async (t) => {
        await t.run(sql);
        await t.run("INSERT INTO schema_version VALUES ($v, $at)", { v: i + 1, at: this.now() });
      });
    }
  }

  // ── replay files (watcher / analyze_replay) ──────────────────────────────

  /** Registers a .vrf by content hash. A file seen before (even under another name) returns the existing row. */
  registerFile(input: { sha256: string; sourcePath: string; fileSize: number }): Promise<{ file: ReplayFile; created: boolean }> {
    return this.write(async (t) => {
      const existing = await t.all("SELECT * FROM replay_files WHERE sha256 = $sha", { sha: input.sha256 });
      if (existing[0]) return { file: fileFromRow(existing[0]), created: false };
      const at = this.now();
      await t.run(
        `INSERT INTO replay_files VALUES ($sha, $path, $size, NULL, 'queued', NULL, $at, $at)`,
        { sha: input.sha256, path: input.sourcePath, size: input.fileSize, at },
      );
      const rows = await t.all("SELECT * FROM replay_files WHERE sha256 = $sha", { sha: input.sha256 });
      return { file: fileFromRow(must(rows[0])), created: true };
    });
  }

  /** Pipeline progress for a file. `matchId` is set once vrfkit has read the header. */
  async setFileStatus(sha256: string, status: ReplayStatus, detail: string | null = null, matchId?: string): Promise<void> {
    await this.write(async (t) => {
      await t.run(
        `UPDATE replay_files SET status = $status, status_detail = $detail, match_id = coalesce($match, match_id), updated_at = $at
         WHERE sha256 = $sha`,
        { sha: sha256, status, detail, match: matchId ?? null, at: this.now() },
      );
      // Keep the replay row (if any) in step.
      await t.run(
        `UPDATE replays SET status = $status, status_detail = $detail
         WHERE match_id = (SELECT match_id FROM replay_files WHERE sha256 = $sha)`,
        { sha: sha256, status, detail },
      );
    });
    this.onFileStatus?.(sha256, status, detail, matchId ?? null);
  }

  /** Points a known file at another copy of the same content (the old one is gone). */
  setFileSource(sha256: string, sourcePath: string): Promise<void> {
    return this.write((t) => t.run("UPDATE replay_files SET source_path = $path WHERE sha256 = $sha", { sha: sha256, path: sourcePath }));
  }

  /** Files with one of these statuses, oldest first. */
  listFiles(statuses: readonly ReplayStatus[]): Promise<ReplayFile[]> {
    return this.read(async (t) => {
      const rows = await t.all("SELECT * FROM replay_files ORDER BY added_at, sha256");
      return rows.map(fileFromRow).filter((f) => statuses.includes(f.status));
    });
  }

  getFile(sha256: string): Promise<ReplayFile | null> {
    return this.read(async (t) => {
      const rows = await t.all("SELECT * FROM replay_files WHERE sha256 = $sha", { sha: sha256 });
      return rows[0] ? fileFromRow(rows[0]) : null;
    });
  }

  /** Files still moving through the pipeline (Health.queue.replays). */
  countInFlight(): Promise<number> {
    return this.read(async (t) => {
      const rows = await t.all(
        `SELECT count(*) AS n FROM replay_files WHERE status NOT IN (${TERMINAL.map((s) => `'${s}'`).join(",")})`,
      );
      return num(rows[0]?.["n"]);
    });
  }

  // ── analysis results (packages/replay) ───────────────────────────────────

  /**
   * Stores one analysed match atomically. Re-analysing the same match replaces its
   * engagements/clips; reviews survive for clip ids that are unchanged.
   */
  async saveAnalysis(input: AnalysisResult): Promise<void> {
    const a = AnalysisResult.parse(input);
    const m = a.replay.matchId;
    await this.write(async (t) => {
      for (const table of ["players", "calibrations", "clips"]) await t.run(`DELETE FROM ${table} WHERE match_id = $m`, { m });
      await t.run("DELETE FROM metrics WHERE engagement_id IN (SELECT id FROM engagements WHERE match_id = $m)", { m });
      await t.run("DELETE FROM engagements WHERE match_id = $m", { m });
      await t.run("DELETE FROM replays WHERE match_id = $m", { m });

      const r = a.replay;
      await t.run(
        `INSERT INTO replays VALUES ($m, $path, $sha, $status, $detail, $build, $map, $mode, $played, $added, $analyzed, $score, $rounds, $report, $duration)`,
        {
          m, path: r.sourcePath, sha: r.sourceSha256, status: r.status, detail: r.statusDetail, build: r.gameBuild,
          map: r.map, mode: r.mode, played: r.playedAt, added: r.addedAt, analyzed: r.analyzedAt ?? this.now(),
          score: r.score, rounds: r.rounds, report: JSON.stringify(a.report), duration: r.durationMs ?? null,
        },
      );
      for (const p of a.players) {
        await t.run("INSERT INTO players VALUES ($m, $g, $s, $rid, $agent, $team, $me)", {
          m, g: p.characterNetGuid, s: p.subject, rid: p.riotId, agent: p.agent, team: p.team, me: p.isMe,
        });
      }
      if (a.calibration) await t.run("INSERT INTO calibrations VALUES ($m, $d)", { m, d: JSON.stringify(a.calibration) });
      for (const e of a.engagements) {
        await t.run(
          `INSERT INTO engagements VALUES ($id, $m, $round, $eg, $ea, $w, $fs, $fsh, $fd, $end, $rms, $fb, $out)`,
          {
            id: e.id, m, round: e.round, eg: e.enemyGuid, ea: e.enemyAgent, w: e.weapon, fs: e.firstSightMs,
            fsh: e.firstShotMs, fd: e.firstDmgMs, end: e.endMs, rms: e.replayMs, fb: e.firstBullet, out: e.outcome,
          },
        );
        for (const metric of METRIC_NAMES) {
          await t.run("INSERT INTO metrics VALUES ($id, $metric, $v)", { id: e.id, metric, v: e.metrics[metric] });
        }
      }
      for (const c of a.clips) {
        await t.run(
          `INSERT INTO clips VALUES ($id, $m, $eid, $rank, $round, $tr, $trm, $ea, $w, $dom, $v, $z, $score, $out, $line)`,
          {
            id: c.id, m, eid: c.engagementId, rank: c.rank, round: c.round, tr: c.t_round, trm: c.t_replay_ms,
            ea: c.enemy_agent, w: c.weapon, dom: c.dominant, v: c.value, z: c.z, score: c.score, out: c.outcome, line: c.line,
          },
        );
      }
      if (a.baseline) await upsertBaseline(t, a.baseline);
      if (r.sourceSha256) {
        await t.run(
          "UPDATE replay_files SET match_id = $m, status = $status, status_detail = $detail, updated_at = $at WHERE sha256 = $sha",
          { m, status: r.status, detail: r.statusDetail, at: this.now(), sha: r.sourceSha256 },
        );
      }
    });
    if (a.replay.sourceSha256) this.onFileStatus?.(a.replay.sourceSha256, a.replay.status, a.replay.statusDetail, m);
  }

  getReplay(matchId: string): Promise<Replay | null> {
    return this.read(async (t) => {
      const rows = await t.all("SELECT * FROM replays WHERE match_id = $m", { m: matchId });
      return rows[0] ? replayFromRow(rows[0]) : null;
    });
  }

  listReplays(limit = 20): Promise<Replay[]> {
    return this.read(async (t) => {
      const rows = await t.all("SELECT * FROM replays ORDER BY coalesce(played_at, added_at) DESC, match_id LIMIT $limit", { limit });
      return rows.map(replayFromRow);
    });
  }

  getReport(matchId: string): Promise<WeaknessReport | null> {
    return this.read(async (t) => {
      const rows = await t.all("SELECT report FROM replays WHERE match_id = $m AND report IS NOT NULL", { m: matchId });
      return rows[0] ? WeaknessReport.parse(json(rows[0]["report"])) : null;
    });
  }

  /**
   * Engagements with their metrics. With matchId: that match, in round order. Without: my last
   * `limit` engagements oldest → newest (history input for packages/replay's rolling baseline).
   */
  listEngagements(q: { matchId?: string; excludeMatchId?: string; limit?: number } = {}): Promise<Engagement[]> {
    return this.read(async (t) => {
      const params = { m: q.matchId ?? null, x: q.excludeMatchId ?? null, limit: q.limit ?? 200 };
      const pick = `SELECT e.*, coalesce(r.played_at, r.added_at) AS ts
           FROM engagements e JOIN replays r USING (match_id)
           WHERE ($m IS NULL OR e.match_id = $m) AND ($x IS NULL OR e.match_id <> $x)
           ORDER BY ts DESC, e.round DESC, e.first_sight_ms DESC LIMIT $limit`;
      const rows = await t.all(`SELECT * FROM (${pick}) ORDER BY ts, round, first_sight_ms`, params);
      if (!rows.length) return [];
      const metricRows = await t.all(
        `SELECT m.engagement_id, m.metric, m.value FROM metrics m JOIN (${pick}) p ON p.id = m.engagement_id`,
        params,
      );
      const byId = new Map<string, Record<string, number | null>>();
      for (const r of metricRows) {
        const id = String(r["engagement_id"]);
        const v = byId.get(id) ?? {};
        v[String(r["metric"])] = numOrNull(r["value"]);
        byId.set(id, v);
      }
      return rows.map((r) =>
        Engagement.parse({
          id: r["id"], matchId: r["match_id"], round: num(r["round"]), enemyGuid: r["enemy_guid"],
          enemyAgent: strOrNull(r["enemy_agent"]), weapon: strOrNull(r["weapon"]),
          firstSightMs: num(r["first_sight_ms"]), firstShotMs: numOrNull(r["first_shot_ms"]),
          firstDmgMs: numOrNull(r["first_dmg_ms"]), endMs: num(r["end_ms"]), replayMs: num(r["replay_ms"]),
          metrics: byId.get(String(r["id"])) ?? {}, firstBullet: r["first_bullet"], outcome: r["outcome"],
        }),
      );
    });
  }

  getCalibration(matchId: string): Promise<Calibration | null> {
    return this.read(async (t) => {
      const rows = await t.all("SELECT data FROM calibrations WHERE match_id = $m", { m: matchId });
      return rows[0] ? Calibration.parse(json(rows[0]["data"])) : null;
    });
  }

  /** Last N engagements' metric values, newest first (input for the rolling baseline). */
  recentMetricValues(limit: number): Promise<MetricValues[]> {
    return this.read(async (t) => {
      const rows = await t.all(
        `SELECT e.id, m.metric, m.value FROM (
           SELECT e.id, e.match_id, e.round, e.first_sight_ms, coalesce(r.played_at, r.added_at) AS ts
           FROM engagements e JOIN replays r USING (match_id)
           ORDER BY ts DESC, e.round DESC, e.first_sight_ms DESC LIMIT $limit) e
         JOIN metrics m ON m.engagement_id = e.id
         ORDER BY e.ts DESC, e.round DESC, e.first_sight_ms DESC`,
        { limit },
      );
      const out = new Map<string, Record<string, number | null>>();
      for (const r of rows) {
        const id = String(r["id"]);
        const values = out.get(id) ?? {};
        values[String(r["metric"])] = numOrNull(r["value"]);
        out.set(id, values);
      }
      return [...out.values()] as MetricValues[];
    });
  }

  /**
   * Every match for the Replays home, newest first (played, else first seen): analysed ones with my agent and
   * clip counts, plus .vrf files that have no analysed match yet (queued, waiting for the parser, failed).
   */
  matchRows(limit = 200): Promise<MatchRow[]> {
    return this.read(async (t) => {
      const rows = await t.all(
        `WITH m AS (
           SELECT match_id, map, mode, played_at, added_at, score, rounds, status, status_detail, duration_ms FROM replays
           UNION ALL
           SELECT * FROM (
             SELECT coalesce(f.match_id, 'sha256:' || substr(f.sha256, 1, 16)) AS match_id, NULL, NULL, NULL, f.added_at,
                    NULL, NULL, f.status, f.status_detail, NULL
             FROM replay_files f
             WHERE f.match_id IS NULL OR f.match_id NOT IN (SELECT match_id FROM replays)
             QUALIFY row_number() OVER (PARTITION BY coalesce(f.match_id, f.sha256) ORDER BY f.updated_at DESC) = 1)),
         me AS (SELECT match_id, any_value(agent) AS agent, any_value(team) AS team FROM players WHERE is_me GROUP BY match_id),
         c AS (SELECT c.match_id, count(*) AS n, count(*) FILTER (WHERE r.clip_id IS NULL) AS u,
                      to_json(list({round: c.round, metric: c.dominant, outcome: c.outcome, line: c.line, reviewed: r.clip_id IS NOT NULL} ORDER BY c.rank)[1:10]) AS top
               FROM clips c LEFT JOIN reviews r ON r.clip_id = c.id GROUP BY c.match_id),
         e AS (SELECT match_id, count(*) FILTER (WHERE outcome = 'won') AS won, count(*) FILTER (WHERE outcome = 'lost') AS lost,
                      count(*) FILTER (WHERE outcome = 'traded') AS traded, count(first_shot_ms) AS shot,
                      count(*) FILTER (WHERE first_shot_ms IS NOT NULL AND first_bullet = 'head') AS head
               FROM engagements GROUP BY match_id)
         SELECT m.*, me.agent, me.team, e.won, e.lost, e.traded, e.shot, e.head, c.top, coalesce(c.n, 0) AS clips, coalesce(c.u, 0) AS unreviewed
         FROM m LEFT JOIN me USING (match_id) LEFT JOIN c USING (match_id) LEFT JOIN e USING (match_id)
         ORDER BY coalesce(m.played_at, m.added_at) DESC, m.match_id LIMIT $limit`,
        { limit },
      );
      return rows.map((r) =>
        MatchRow.parse({
          matchId: r["match_id"], map: strOrNull(r["map"]), mode: strOrNull(r["mode"]), playedAt: numOrNull(r["played_at"]),
          addedAt: num(r["added_at"]), score: strOrNull(r["score"]), rounds: numOrNull(r["rounds"]), status: r["status"],
          statusDetail: strOrNull(r["status_detail"]), durationMs: numOrNull(r["duration_ms"]),
          agent: strOrNull(r["agent"]), team: strOrNull(r["team"]), clips: num(r["clips"]), unreviewed: num(r["unreviewed"]),
          duels: r["won"] === null ? null : { won: num(r["won"]), lost: num(r["lost"]), traded: num(r["traded"]) },
          firstBullets: r["shot"] === null ? null : { shot: num(r["shot"]), head: num(r["head"]) },
          topClips: r["top"] === null ? [] : json(r["top"]),
        }),
      );
    });
  }

  // ── clips & reviews ──────────────────────────────────────────────────────

  listClips(q: { status?: ClipStatus | "all"; matchId?: string; limit?: number } = {}): Promise<Clip[]> {
    return this.read(async (t) => {
      const rows = await t.all(
        `${CLIP_SELECT} JOIN replays p ON p.match_id = c.match_id
         WHERE ($m IS NULL OR c.match_id = $m)
           AND ($status = 'all' OR ($status = 'reviewed') = (r.clip_id IS NOT NULL))
         ORDER BY coalesce(p.played_at, p.added_at) DESC, c.match_id, c.rank
         LIMIT $limit`,
        { m: q.matchId ?? null, status: q.status ?? "all", limit: q.limit ?? 50 },
      );
      return rows.map(clipFromRow);
    });
  }

  getClip(id: string): Promise<Clip | null> {
    return this.read(async (t) => {
      const rows = await t.all(`${CLIP_SELECT} WHERE c.id = $id`, { id });
      return rows[0] ? clipFromRow(rows[0]) : null;
    });
  }

  /** Idempotent. An empty note keeps an earlier note. Returns null if the clip doesn't exist. */
  markReviewed(clipId: string, note: string): Promise<Clip | null> {
    return this.write(async (t) => {
      const exists = await t.all("SELECT 1 FROM clips WHERE id = $id", { id: clipId });
      if (!exists.length) return null;
      await t.run(
        `INSERT INTO reviews VALUES ($id, $at, $note)
         ON CONFLICT (clip_id) DO UPDATE SET note = coalesce(excluded.note, reviews.note), reviewed_at = excluded.reviewed_at`,
        { id: clipId, at: this.now(), note: note === "" ? null : note },
      );
      const rows = await t.all(`${CLIP_SELECT} WHERE c.id = $id`, { id: clipId });
      return clipFromRow(must(rows[0]));
    });
  }

  // ── baseline & profile ───────────────────────────────────────────────────

  getBaseline(): Promise<MetricBaseline[]> {
    return this.read(async (t) => {
      const rows = await t.all("SELECT * FROM baselines ORDER BY metric");
      return rows.map((r) =>
        MetricBaseline.parse({ metric: r["metric"], median: num(r["median"]), mad: num(r["mad"]), n: num(r["n"]), provisional: r["provisional"] }),
      );
    });
  }

  async saveBaseline(b: Baseline): Promise<void> {
    const parsed = Baseline.parse(b);
    return this.write((t) => upsertBaseline(t, parsed));
  }

  /** Per-metric median of |x| over the last `recent` engagements vs the stored baseline. */
  metricComparison(recent = 50): Promise<MetricComparison[]> {
    return this.read(async (t) => {
      const rows = await t.all(
        `WITH recent AS (
           SELECT e.id FROM engagements e JOIN replays r USING (match_id)
           ORDER BY coalesce(r.played_at, r.added_at) DESC, e.round DESC, e.first_sight_ms DESC LIMIT $recent)
         SELECT m.metric, median(abs(m.value)) AS median, count(m.value) AS n
         FROM metrics m JOIN recent ON recent.id = m.engagement_id GROUP BY m.metric`,
        { recent },
      );
      const base = new Map((await t.all("SELECT * FROM baselines")).map((r) => [String(r["metric"]), r]));
      const cur = new Map(rows.map((r) => [String(r["metric"]), r]));
      return METRIC_NAMES.filter((m) => cur.has(m) || base.has(m)).map((metric) => ({
        metric,
        median: numOrNull(cur.get(metric)?.["median"]),
        baseline: numOrNull(base.get(metric)?.["median"]),
        n: num(cur.get(metric)?.["n"] ?? 0),
        provisional: Boolean(base.get(metric)?.["provisional"] ?? true),
      }));
    });
  }

  /** Most frequent dominant metrics among the top clips of the last `replays` matches. */
  topWeaknesses(replays = 10, max = 5): Promise<{ metric: string; count: number }[]> {
    return this.read(async (t) => {
      const rows = await t.all(
        `WITH last AS (SELECT match_id FROM replays ORDER BY coalesce(played_at, added_at) DESC LIMIT $replays)
         SELECT dominant AS metric, count(*) AS n FROM clips WHERE match_id IN (SELECT match_id FROM last)
         GROUP BY dominant ORDER BY n DESC, dominant LIMIT $max`,
        { replays, max },
      );
      return rows.map((r) => ({ metric: MetricName.parse(r["metric"]), count: num(r["n"]) }));
    });
  }

  counts(): Promise<{ replays: number; engagements: number; unreviewed: number; lastTrainedAt: number | null }> {
    return this.read(async (t) => {
      const rows = await t.all(`SELECT
        (SELECT count(*) FROM replays WHERE status = 'done') AS replays,
        (SELECT count(*) FROM engagements) AS engagements,
        (SELECT count(*) FROM clips c LEFT JOIN reviews r ON r.clip_id = c.id WHERE r.clip_id IS NULL) AS unreviewed,
        (SELECT max(at_ms) FROM trainer_rounds) AS last_trained`);
      const r = rows[0] ?? {};
      return {
        replays: num(r["replays"]),
        engagements: num(r["engagements"]),
        unreviewed: num(r["unreviewed"]),
        lastTrainedAt: numOrNull(r["last_trained"]),
      };
    });
  }

  /**
   * Raw input for the trainer-vs-match view (carry-over.ts): the newest `matches` analysed matches (oldest first),
   * per-match median of |metric|, dominant-metric counts of their clips, and trainer rounds per drill code played
   * after the match before (or ever, for the oldest one) and up to each match.
   */
  carryOverInput(matches = 8): Promise<CarryOverInput> {
    return this.read(async (t) => {
      const last = `WITH all_m AS (SELECT match_id, coalesce(played_at, added_at) AS ts FROM replays WHERE status = 'done'),
        w AS (SELECT match_id, ts, lag(ts) OVER (ORDER BY ts, match_id) AS prev FROM all_m),
        last AS (SELECT * FROM w ORDER BY ts DESC, match_id DESC LIMIT $lim)`;
      const ms = await t.all(`${last} SELECT match_id, ts FROM last ORDER BY ts, match_id`, { lim: matches });
      const med = await t.all(
        `${last} SELECT e.match_id, m.metric, median(abs(m.value)) AS median, count(m.value) AS n
         FROM metrics m JOIN engagements e ON e.id = m.engagement_id JOIN last ON last.match_id = e.match_id
         WHERE m.value IS NOT NULL GROUP BY e.match_id, m.metric`,
        { lim: matches },
      );
      const dom = await t.all(
        `${last} SELECT c.dominant AS metric, count(*) AS n FROM clips c JOIN last USING (match_id) GROUP BY c.dominant`,
        { lim: matches },
      );
      const rounds = await t.all(
        `${last} SELECT last.match_id, tr.code, any_value(tr.name) AS name, any_value(d.template) AS template, count(*) AS n
         FROM last JOIN trainer_rounds tr ON tr.at_ms <= last.ts AND (last.prev IS NULL OR tr.at_ms > last.prev)
         LEFT JOIN drills_created d ON d.code = tr.code GROUP BY last.match_id, tr.code`,
        { lim: matches },
      );
      return CarryOverInput.parse({
        matches: ms.map((r) => ({ matchId: r["match_id"], at: num(r["ts"]) })),
        medians: med.map((r) => ({ matchId: r["match_id"], metric: r["metric"], median: num(r["median"]), n: num(r["n"]) })),
        dominants: dom.map((r) => ({ metric: r["metric"], count: num(r["n"]) })),
        rounds: rounds.map((r) => ({ matchId: r["match_id"], code: r["code"], name: strOrNull(r["name"]), template: strOrNull(r["template"]), n: num(r["n"]) })),
      });
    });
  }

  // ── trainer rounds (bridge → roundResults) ───────────────────────────────

  /** Duplicates (same code + at) are ignored. Returns how many were new. */
  async insertRoundResults(results: RoundResult[]): Promise<number> {
    const parsed = results.map((r) => RoundResult.parse(r));
    return this.write(async (t) => {
      let n = 0;
      for (const r of parsed) {
        const hit = await t.all("SELECT 1 FROM trainer_rounds WHERE code = $c AND at_ms = $at", { c: r.code, at: r.at });
        if (hit.length) continue;
        await t.run("INSERT INTO trainer_rounds VALUES ($c, $at, $name, $score, $acc, $dur, $pl, $run)", {
          c: r.code, at: r.at, name: r.name, score: r.score, acc: r.accuracy, dur: r.durationMs, pl: r.playlistId, run: r.playlistRunId,
        });
        n++;
      }
      return n;
    });
  }

  /** Newest first. `truncated` = more rows exist than `limit`. */
  listRoundResults(since: number, limit = 500): Promise<{ results: RoundResult[]; truncated: boolean }> {
    return this.read(async (t) => {
      const rows = await t.all("SELECT * FROM trainer_rounds WHERE at_ms >= $since ORDER BY at_ms DESC, code LIMIT $lim", { since, lim: limit + 1 });
      const results = rows.slice(0, limit).map((r) =>
        RoundResult.parse({
          code: r["code"], name: strOrNull(r["name"]), at: num(r["at_ms"]), score: num(r["score"]), accuracy: numOrNull(r["accuracy"]),
          durationMs: numOrNull(r["duration_ms"]), playlistId: strOrNull(r["playlist_id"]), playlistRunId: strOrNull(r["playlist_run_id"]),
        }),
      );
      return { results, truncated: rows.length > limit };
    });
  }

  // ── trainer aim (bridge → aimRound) ──────────────────────────────────────

  /**
   * Idempotent by (code, at); a "native" round upgrades a stored "record" one. Returns how many rows changed.
   * Stored compact (aim-retention.ts); retention runs every PRUNE_EVERY stored rounds.
   */
  async insertAimRounds(rounds: AimRound[]): Promise<number> {
    const parsed = rounds.map((r) => AimRound.parse(r));
    const n = await this.write(async (t) => {
      let n = 0;
      // One lookup for the whole batch (by time range), then multi-row upserts of the changed rounds.
      const ats = parsed.map((r) => r.at);
      const known = new Map<string, unknown>();
      if (parsed.length) {
        const rows = await t.all("SELECT code, at_ms, source FROM aim_rounds WHERE at_ms BETWEEN $lo AND $hi", { lo: Math.min(...ats), hi: Math.max(...ats) });
        for (const row of rows) known.set(`${String(row["code"])}\u0000${num(row["at_ms"])}`, row["source"]);
      }
      const fresh: AimRound[] = [];
      for (const r of parsed) {
        const key = `${r.code}\u0000${r.at}`;
        const src = known.get(key);
        if (src !== undefined && (src === "native" || r.source === "record")) continue;
        known.set(key, r.source);
        const dup = fresh.findIndex((x) => x.code === r.code && x.at === r.at); // same key twice in one batch: last wins
        if (dup >= 0) fresh.splice(dup, 1);
        fresh.push(r);
        n++;
      }
      for (let i = 0; i < fresh.length; i += 100) {
        const chunk = fresh.slice(i, i + 100);
        const params: Params = {};
        const values = chunk.map((r, j) => {
          Object.assign(params, { [`c${j}`]: r.code, [`a${j}`]: r.at, [`s${j}`]: r.source, [`r${j}`]: compactRound(r), [`d${j}`]: r.targets.length > 0 });
          return `($c${j}, $a${j}, $s${j}, $r${j}, $d${j}, NULL)`;
        });
        await t.run(
          `INSERT INTO aim_rounds VALUES ${values.join(", ")}
           ON CONFLICT (code, at_ms) DO UPDATE SET source = excluded.source, round = excluded.round, detail = excluded.detail, summary = NULL`,
          params,
        );
      }
      return n;
    });
    this.aimSincePrune += n;
    if (this.aimSincePrune >= PRUNE_EVERY) {
      this.aimSincePrune = 0;
      await this.pruneAimRounds().catch(() => undefined); // storage housekeeping never fails an insert
    }
    return n;
  }
  private aimSincePrune = 0;

  /**
   * Keeps aim storage bounded: rounds outside the newest `keepDetailed` or older than `maxAgeMs` are rolled up
   * (targets emptied, RoundSummary stored), and only the newest `maxRounds` are kept. Returns what it did.
   */
  pruneAimRounds(limits: RetentionLimits = RETENTION): Promise<{ rolledUp: number; deleted: number }> {
    return this.write(async (t) => {
      const has = await t.all("SELECT count(*) AS n FROM information_schema.tables WHERE table_name = 'aim_rounds'");
      if (num(has[0]?.["n"]) === 0) return { rolledUp: 0, deleted: 0 };
      const ranked = `SELECT code, at_ms, detail, row_number() OVER (ORDER BY at_ms DESC, code) AS rn FROM aim_rounds`;
      const del = await t.all(`SELECT count(*) AS n FROM (${ranked}) WHERE rn > $max`, { max: limits.maxRounds });
      const deleted = num(del[0]?.["n"]);
      if (deleted) {
        await t.run(
          `DELETE FROM aim_rounds a USING (${ranked}) r WHERE a.code = r.code AND a.at_ms = r.at_ms AND r.rn > $max`,
          { max: limits.maxRounds },
        );
      }
      const old = await t.all(
        `SELECT a.code, a.at_ms, a.round FROM aim_rounds a JOIN (${ranked}) r USING (code, at_ms)
         WHERE a.detail AND (r.rn > $keep OR a.at_ms < $cutoff)`,
        { keep: limits.keepDetailed, cutoff: this.now() - limits.maxAgeMs },
      );
      for (const row of old) {
        const r = expandRound(json(row["round"]));
        await t.run("UPDATE aim_rounds SET round = $round, detail = false, summary = $sum WHERE code = $c AND at_ms = $at", {
          c: String(row["code"]), at: num(row["at_ms"]), round: compactRound({ ...r, targets: [] }), sum: JSON.stringify(summarize(r)),
        });
      }
      return { rolledUp: old.length, deleted };
    });
  }

  /** The newest `limit` aim rounds, oldest first. [] on a database from before aim rounds (read-only fallback). */
  async listAimRounds(limit: number): Promise<AimRound[]> {
    return (await this.listAimProfileRounds(limit)).map((x) => x.round);
  }

  /** Like listAimRounds, with the stored summary of rolled-up rounds (what buildAimProfile reads). */
  listAimProfileRounds(limit: number): Promise<ProfileRound[]> {
    return this.read(async (t) => {
      const cols = await t.all("SELECT column_name AS c FROM information_schema.columns WHERE table_name = 'aim_rounds'");
      if (!cols.length) return [];
      const hasSummary = cols.some((c) => c["c"] === "summary"); // a read-only DB may predate v3
      const rows = await t.all(`SELECT round, ${hasSummary ? "summary" : "NULL AS summary"} FROM aim_rounds ORDER BY at_ms DESC, code LIMIT $lim`, { lim: limit });
      return rows.map((r) => ({ round: expandRound(json(r["round"])), summary: r["summary"] == null ? null : (json(r["summary"]) as RoundSummary) })).reverse();
    });
  }

  /** Rows and stored bytes of aim rounds (round + summary JSON), for tests and diagnostics. */
  aimStorage(): Promise<{ rounds: number; detailed: number; bytes: number }> {
    return this.read(async (t) => {
      const rows = await t.all(
        "SELECT count(*) AS n, count(*) FILTER (WHERE detail) AS d, coalesce(sum(strlen(round::VARCHAR) + coalesce(strlen(summary::VARCHAR), 0)), 0) AS b FROM aim_rounds",
      );
      return { rounds: num(rows[0]?.["n"]), detailed: num(rows[0]?.["d"]), bytes: num(rows[0]?.["b"]) };
    });
  }

  /** Newest aim round time (epoch ms), 0 when none. */
  lastAimRoundAt(): Promise<number> {
    return this.read(async (t) => {
      const has = await t.all("SELECT count(*) AS n FROM information_schema.tables WHERE table_name = 'aim_rounds'");
      if (num(has[0]?.["n"]) === 0) return 0;
      const rows = await t.all("SELECT coalesce(max(at_ms), 0) AS at FROM aim_rounds");
      return num(rows[0]?.["at"]);
    });
  }

  // ── writes into openVaim (log + undo) ────────────────────────────────────

  async recordDrill(d: { drill: AiDrill; template: string | null; params: unknown; snapshot: UndoSnapshot | null }): Promise<CreatedDrill> {
    const drill = AiDrill.parse(d.drill);
    const snap = d.snapshot ? UndoSnapshot.parse(d.snapshot) : null;
    // openVaim's Creator assigns its own code on save; the snapshot carries it.
    const code = snap?.targetId ?? drill.item.shareCode;
    return this.write(async (t) => {
      const at = this.now();
      await t.run(
        `INSERT INTO drills_created VALUES ($code, $name, $tpl, $params, $drill, $at, NULL)
         ON CONFLICT (code) DO UPDATE SET name = excluded.name, drill = excluded.drill, created_at = excluded.created_at, undone_at = NULL`,
        { code, name: drill.item.name, tpl: d.template, params: JSON.stringify(d.params ?? null), drill: JSON.stringify(drill), at },
      );
      if (snap) await insertSnapshot(t, snap);
      return CreatedDrill.parse({ code, name: drill.item.name, template: d.template, drill, createdAt: at });
    });
  }

  listCreatedDrills(): Promise<CreatedDrill[]> {
    return this.read(async (t) => {
      const rows = await t.all("SELECT * FROM drills_created WHERE undone_at IS NULL ORDER BY created_at DESC, code");
      return rows.map((r) =>
        CreatedDrill.parse({ code: r["code"], name: r["name"], template: strOrNull(r["template"]), drill: json(r["drill"]), createdAt: num(r["created_at"]) }),
      );
    });
  }

  async recordPlaylist(p: { playlist: AiPlaylist; kind: "playlist" | "warmup"; snapshot: UndoSnapshot | null }): Promise<CreatedPlaylist> {
    const playlist = AiPlaylist.parse(p.playlist);
    const snap = p.snapshot ? UndoSnapshot.parse(p.snapshot) : null;
    return this.write(async (t) => {
      const at = this.now();
      await t.run(
        `INSERT INTO playlists_created VALUES ($id, $name, $kind, $pl, $at, NULL)
         ON CONFLICT (id) DO UPDATE SET name = excluded.name, playlist = excluded.playlist, created_at = excluded.created_at, undone_at = NULL`,
        { id: playlist.id, name: playlist.name, kind: p.kind, pl: JSON.stringify(playlist), at },
      );
      if (snap) await insertSnapshot(t, snap);
      return CreatedPlaylist.parse({ id: playlist.id, kind: p.kind, playlist, createdAt: at });
    });
  }

  listUndoSnapshots(limit = 50): Promise<UndoSnapshot[]> {
    return this.read(async (t) => {
      const rows = await t.all("SELECT * FROM undo_snapshots ORDER BY at_ms DESC, id LIMIT $limit", { limit });
      return rows.map((r) =>
        UndoSnapshot.parse({
          id: r["id"], at: num(r["at_ms"]), kind: r["kind"], op: r["op"], targetId: r["target_id"], targetName: r["target_name"],
          before: json(r["before"]) ?? null, after: json(r["after"]) ?? null,
        }),
      );
    });
  }

  markUndone(kind: "drill" | "playlist", id: string): Promise<void> {
    const [table, key] = kind === "drill" ? ["drills_created", "code"] : ["playlists_created", "id"];
    return this.write((t) => t.run(`UPDATE ${table} SET undone_at = $at WHERE ${key} = $id`, { at: this.now(), id }));
  }

  // ── inbox bookkeeping ────────────────────────────────────────────────────

  getInboxResult(id: string): Promise<InboxResult | null> {
    return this.read(async (t) => {
      const rows = await t.all("SELECT * FROM inbox_results WHERE id = $id", { id });
      const r = rows[0];
      return r ? { id: String(r["id"]), appliedAt: num(r["applied_at"]), ok: Boolean(r["ok"]), error: strOrNull(r["error"]) } : null;
    });
  }

  recordInboxResult(id: string, tool: string, ok: boolean, error: string | null): Promise<void> {
    return this.write((t) =>
      t.run(
        `INSERT INTO inbox_results VALUES ($id, $tool, $at, $ok, $err)
         ON CONFLICT (id) DO UPDATE SET applied_at = excluded.applied_at, ok = excluded.ok, error = excluded.error`,
        { id, tool, at: this.now(), ok, err: error },
      ),
    );
  }
}

async function upsertBaseline(t: Tx, b: Baseline): Promise<void> {
  for (const m of b.metrics) {
    await t.run(
      `INSERT INTO baselines VALUES ($metric, $median, $mad, $n, $p, $at)
       ON CONFLICT (metric) DO UPDATE SET median = excluded.median, mad = excluded.mad, n = excluded.n,
         provisional = excluded.provisional, updated_at = excluded.updated_at`,
      { metric: m.metric, median: m.median, mad: m.mad, n: m.n, p: m.provisional, at: b.updatedAt },
    );
  }
}

async function insertSnapshot(t: Tx, s: UndoSnapshot): Promise<void> {
  await t.run("INSERT INTO undo_snapshots VALUES ($id, $at, $kind, $op, $tid, $tname, $before, $after)", {
    id: s.id, at: s.at, kind: s.kind, op: s.op, tid: s.targetId, tname: s.targetName,
    before: s.before === null || s.before === undefined ? null : JSON.stringify(s.before),
    after: s.after === null || s.after === undefined ? null : JSON.stringify(s.after),
  });
}

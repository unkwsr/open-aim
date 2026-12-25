/**
 * Data side of Coach (T5): DuckDB, Local API, inbox, Demos watcher.
 * apps/coach main calls `startCoachData` at launch and `stop()` on quit,
 * and `inbox.process()` again whenever openVaim attaches.
 */
import { CoachDb } from "../db/database.js";
import { DemosWatcher } from "../db/demos-watcher.js";
import { resolvePaths, type CoachPaths } from "../db/paths.js";
import { Inbox } from "./inbox.js";
import { fileLogger, type Logger } from "./log.js";
import { Operations } from "./ops.js";
import { LocalApi } from "./server.js";
import type { CoachServices } from "./services.js";

export interface CoachData {
  db: CoachDb;
  ops: Operations;
  api: LocalApi;
  inbox: Inbox;
  watcher: DemosWatcher;
  paths: CoachPaths;
  stop(): Promise<void>;
}

export interface StartOptions {
  services: CoachServices;
  paths?: CoachPaths;
  log?: Logger;
  version?: string;
  analyzeWaitMs?: number;
  demosSettleMs?: number;
}

export async function startCoachData(opts: StartOptions): Promise<CoachData> {
  const paths = opts.paths ?? resolvePaths();
  const log = opts.log ?? fileLogger(paths.logs, "coach");
  const db = await CoachDb.open(paths.db);
  const ops = new Operations(db, opts.services, paths, log, opts.analyzeWaitMs === undefined ? {} : { analyzeWaitMs: opts.analyzeWaitMs });
  const inbox = new Inbox(ops, paths, log);
  const api = new LocalApi({
    ops, paths, log,
    ...(opts.version === undefined ? {} : { version: opts.version }),
    inboxPending: () => inbox.pendingCount(),
    replaysPending: () => db.countInFlight(),
  });
  const cfg = opts.services.config();
  const watcher = new DemosWatcher({
    dir: cfg.demos.folder ?? paths.demos,
    log,
    onReplay: (p) => ops.ingestFile(p),
    ...(opts.demosSettleMs === undefined ? {} : { settleMs: opts.demosSettleMs }),
  });

  // Queued MCP writes go first, so the first API read already sees them.
  await inbox.process().catch((e: unknown) => log.error("inbox pass failed", { error: String(e) }));
  await api.start();
  if (cfg.demos.autoConvert) await watcher.start();

  return {
    db, ops, api, inbox, watcher, paths,
    async stop() {
      await watcher.stop();
      await api.stop();
      await ops.stop();
      db.close();
    },
  };
}

export { CoachDb, AnalysisResult, ReplayFile, pendingMatchId } from "../db/database.js";
export { resolvePaths, type CoachPaths } from "../db/paths.js";
export { Operations, type Trainer, type TrainResult } from "./ops.js";
export { UnavailableError, type CoachServices } from "./services.js";
export { readApiInfo } from "./api-file.js";
export { fileLogger, type Logger } from "./log.js";

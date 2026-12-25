/**
 * Coach is down: reads go to coach.duckdb opened read-only,
 * writes go to inbox/<id>.json and are applied at the next Coach launch.
 * Reads reuse Coach's own Operations with services that report openVaim as
 * unavailable, so the fallback has no query logic of its own.
 */
import { randomUUID } from "node:crypto";
import { existsSync, readFileSync } from "node:fs";
import { mkdir, rename, writeFile } from "node:fs/promises";
import { join } from "node:path";
import { DEFAULT_CONFIG, InboxItem, parseConfig, type CoachConfig, type McpOutput, type McpToolName, type WriteAck } from "@vaim-coach/contracts";
import { CoachDb, Operations, UnavailableError, type CoachPaths, type CoachServices, type Logger } from "@vaim-coach/coach/data";

export class CoachOfflineError extends Error {
  override name = "CoachOfflineError";
}

function readConfig(path: string, log: Logger): CoachConfig {
  if (!existsSync(path)) return DEFAULT_CONFIG;
  try {
    return parseConfig(JSON.parse(readFileSync(path, "utf8")));
  } catch (e) {
    log.warn("config.json unreadable, using defaults", { error: e instanceof Error ? e.message : String(e) });
    return DEFAULT_CONFIG;
  }
}

function offlineServices(config: CoachConfig): CoachServices {
  const down = (): never => {
    throw new UnavailableError("Coach is not running");
  };
  return {
    config: () => config,
    features: () => ({}),
    openVaimAttached: () => false,
    analyzeReplay: down,
    listDrills: down,
    buildDrill: down,
    buildPlaylist: down,
    buildWarmup: down,
    writeDrill: down,
    writePlaylist: down,
    startPlaylist: down,
  };
}

/** One read against the DB, opened read-only for the call only so Coach can take the write lock at any time. */
export async function readOffline<K extends McpToolName>(paths: CoachPaths, log: Logger, tool: K, input: unknown): Promise<McpOutput<K>> {
  if (!existsSync(paths.db)) throw new CoachOfflineError("Coach is not running and has no data yet. Start the game once.");
  let db: CoachDb;
  try {
    db = await CoachDb.open(paths.db, { readOnly: true });
  } catch (e) {
    log.warn("read-only open failed", { error: e instanceof Error ? e.message : String(e) });
    throw new CoachOfflineError("Coach is starting or holds the database. Try again in a few seconds.");
  }
  try {
    return await new Operations(db, offlineServices(readConfig(paths.config, log)), paths, log).call(tool, input);
  } finally {
    db.close();
  }
}

/** Queues one write for Coach (contracts InboxItem). Atomic: Coach never sees a half-written file. */
export async function queueWrite(paths: CoachPaths, tool: McpToolName, input: unknown, now = Date.now()): Promise<WriteAck> {
  const item = InboxItem.parse({ id: randomUUID(), createdAt: now, source: "mcp", tool, input });
  await mkdir(paths.inbox, { recursive: true });
  const file = join(paths.inbox, `${item.id}.json`);
  const tmp = `${file}.tmp`;
  await writeFile(tmp, JSON.stringify(item));
  await rename(tmp, file);
  return { status: "queued", id: null, inboxId: item.id };
}

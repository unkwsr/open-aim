/**
 * Replays picked in the game (contracts ImportRequest), one JSON file per pick in <home>/import-queue. The game writes
 * them before it starts Coach, so a pick survives Coach not running, starting slowly or crashing. A request is deleted
 * after `take` ran; taking it twice is harmless (files are known by content).
 */
import { readdir, readFile, rm, stat } from "node:fs/promises";
import { join } from "node:path";
import { ImportRequest } from "@vaim-coach/contracts";
import type { CoachPaths } from "../db/paths.js";
import type { Logger } from "./log.js";

const MAX_BYTES = 4 * 1024 * 1024;

/** Hands every queued request to `take`, oldest first. A broken file is logged and deleted. */
export async function drainImportQueue(paths: CoachPaths, log: Logger, take: (files: string[]) => Promise<void>): Promise<number> {
  const names = (await readdir(paths.importQueue).catch(() => [] as string[])).filter((n) => n.endsWith(".json"));
  const items: { path: string; req: ImportRequest }[] = [];
  for (const n of names) {
    const path = join(paths.importQueue, n);
    try {
      if ((await stat(path)).size > MAX_BYTES) throw new Error("too big");
      items.push({ path, req: ImportRequest.parse(JSON.parse(await readFile(path, "utf8"))) });
    } catch (e) {
      log.warn("import queue: bad request dropped", { file: n, error: String(e).slice(0, 300) });
      await rm(path, { force: true }).catch(() => undefined);
    }
  }
  items.sort((a, b) => a.req.createdAt - b.req.createdAt);
  for (const { path, req } of items) {
    await take(req.files);
    await rm(path, { force: true });
  }
  return items.length;
}

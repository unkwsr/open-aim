/**
 * Applies MCP writes queued in inbox/<id>.json while Coach was down (contracts InboxItem).
 * Runs on start before the API opens, and again whenever openVaim (re)attaches.
 *   ok            → InboxResult recorded, file deleted
 *   bad / failed  → InboxResult recorded, file moved to inbox/failed/ (+ .error.txt)
 *   unavailable   → left in place for the next pass
 * Idempotent: an id already applied is deleted without running again.
 */
import { mkdir, readdir, readFile, rename, rm, writeFile } from "node:fs/promises";
import { join } from "node:path";
import { InboxItem, WRITE_TOOLS } from "@vaim-coach/contracts";
import type { CoachPaths } from "../db/paths.js";
import type { Logger } from "./log.js";
import type { Operations } from "./ops.js";
import { UnavailableError } from "./services.js";

/** Starting a playlist (or training, which starts one) only makes sense right after it was asked for. */
export const START_PLAYLIST_TTL_MS = 10 * 60_000;
const STARTS_PLAYING = new Set<string>(["start_playlist", "train_fight", "train_deaths"]);

export interface InboxPass {
  applied: string[];
  failed: string[];
  pending: string[];
}

export class Inbox {
  private inFlight: Promise<InboxPass> | null = null;
  private pending = 0;

  constructor(
    private readonly ops: Operations,
    private readonly paths: CoachPaths,
    private readonly log: Logger,
    private readonly now: () => number = Date.now,
  ) {}

  pendingCount(): number {
    return this.pending;
  }

  /** One pass over the inbox. Concurrent callers share the pass in flight. */
  process(): Promise<InboxPass> {
    this.inFlight ??= this.run().finally(() => (this.inFlight = null));
    return this.inFlight;
  }

  private async run(): Promise<InboxPass> {
    const out: InboxPass = { applied: [], failed: [], pending: [] };
    await mkdir(this.paths.inbox, { recursive: true });
    const files = (await readdir(this.paths.inbox)).filter((f) => f.endsWith(".json"));

    const items: { file: string; item: InboxItem }[] = [];
    for (const file of files) {
      try {
        items.push({ file, item: InboxItem.parse(JSON.parse(await readFile(join(this.paths.inbox, file), "utf8"))) });
      } catch (e) {
        await this.moveToFailed(file, `invalid inbox item: ${e instanceof Error ? e.message : String(e)}`);
        out.failed.push(file);
      }
    }
    items.sort((a, b) => a.item.createdAt - b.item.createdAt || a.item.id.localeCompare(b.item.id));

    for (const { file, item } of items) {
      if ((await this.ops.db.getInboxResult(item.id))?.ok) {
        await rm(join(this.paths.inbox, file), { force: true });
        continue;
      }
      let error: string | null = null;
      if (!WRITE_TOOLS.includes(item.tool)) error = `${item.tool} is not a write tool`;
      else if (STARTS_PLAYING.has(item.tool) && this.now() - item.createdAt > START_PLAYLIST_TTL_MS) error = "expired";
      else {
        try {
          await this.ops.call(item.tool, item.input);
        } catch (e) {
          if (e instanceof UnavailableError) {
            out.pending.push(item.id);
            continue;
          }
          error = e instanceof Error ? e.message : String(e);
        }
      }
      await this.ops.db.recordInboxResult(item.id, item.tool, error === null, error);
      if (error === null) {
        await rm(join(this.paths.inbox, file), { force: true });
        out.applied.push(item.id);
        this.log.info("inbox applied", { id: item.id, tool: item.tool });
      } else {
        await this.moveToFailed(file, error);
        out.failed.push(item.id);
      }
    }
    this.pending = out.pending.length;
    if (files.length) this.log.info("inbox pass", { applied: out.applied.length, failed: out.failed.length, pending: out.pending.length });
    return out;
  }

  private async moveToFailed(file: string, reason: string): Promise<void> {
    await mkdir(this.paths.inboxFailed, { recursive: true });
    const from = join(this.paths.inbox, file);
    await rename(from, join(this.paths.inboxFailed, file)).catch(() => rm(from, { force: true }));
    await writeFile(join(this.paths.inboxFailed, `${file}.error.txt`), reason).catch(() => undefined);
    this.log.warn("inbox item failed", { file, reason });
  }
}

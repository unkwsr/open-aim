/**
 * Watches VALORANT's Demos folder and hands every new, fully written .vrf to
 * `onReplay` (Operations.analyzeReplay), so replays are converted before Riot
 * deletes them at Act end.
 *
 * - fs.watch for quick pickup, plus a periodic rescan (fs.watch misses events on
 *   some setups, and the folder may not exist until the first download).
 * - A file is "ready" once its size and mtime are unchanged across `settleMs`.
 * - Files already handed off (same path + size + mtime) are skipped without re-hashing;
 *   content dedup across renames/copies happens in the DB by SHA-256.
 */
import { watch, type FSWatcher } from "node:fs";
import { readdir, stat } from "node:fs/promises";
import { join } from "node:path";
import type { Logger } from "../api/log.js";

export interface DemosWatcherOptions {
  dir: string;
  onReplay: (path: string) => Promise<unknown>;
  log: Logger;
  settleMs?: number;
  rescanMs?: number;
}

interface Seen {
  size: number;
  mtimeMs: number;
}

export class DemosWatcher {
  private watcher: FSWatcher | null = null;
  private timer: NodeJS.Timeout | null = null;
  private readonly handled = new Map<string, Seen>();
  private readonly settling = new Map<string, NodeJS.Timeout>();
  private readonly inFlight = new Set<Promise<unknown>>();
  private stopped = true;
  private readonly settleMs: number;
  private readonly rescanMs: number;

  constructor(private readonly opts: DemosWatcherOptions) {
    this.settleMs = opts.settleMs ?? 3_000;
    this.rescanMs = opts.rescanMs ?? 60_000;
  }

  async start(): Promise<void> {
    this.stopped = false;
    this.attach();
    await this.scan();
    this.timer = setInterval(() => {
      if (!this.watcher) this.attach();
      void this.scan();
    }, this.rescanMs);
    this.timer.unref();
  }

  async stop(): Promise<void> {
    this.stopped = true;
    this.watcher?.close();
    this.watcher = null;
    if (this.timer) clearInterval(this.timer);
    for (const t of this.settling.values()) clearTimeout(t);
    this.settling.clear();
    await Promise.allSettled([...this.inFlight]);
  }

  /** Resolves once nothing is settling or being handed off (tests). */
  async idle(): Promise<void> {
    while (this.settling.size || this.inFlight.size) {
      await Promise.allSettled([...this.inFlight]);
      if (this.settling.size) await new Promise((r) => setTimeout(r, Math.min(50, this.settleMs)));
    }
  }

  private attach(): void {
    try {
      this.watcher = watch(this.opts.dir, (_event, name) => {
        if (name && name.toString().toLowerCase().endsWith(".vrf")) this.consider(join(this.opts.dir, name.toString()));
      });
      this.watcher.on("error", (e) => {
        this.opts.log.warn("demos watch error, falling back to rescans", { error: e.message });
        this.watcher?.close();
        this.watcher = null;
      });
    } catch {
      this.watcher = null; // folder missing: periodic rescan retries
    }
  }

  async scan(): Promise<void> {
    let names: string[];
    try {
      names = await readdir(this.opts.dir);
    } catch {
      return;
    }
    for (const n of names) if (n.toLowerCase().endsWith(".vrf")) this.consider(join(this.opts.dir, n));
  }

  private consider(path: string, prev?: Seen): void {
    if (this.stopped) return;
    if (!prev && this.settling.has(path)) return;
    void stat(path).then(
      (s) => {
        if (this.stopped || !s.isFile()) return;
        const now: Seen = { size: s.size, mtimeMs: s.mtimeMs };
        const done = this.handled.get(path);
        if (done && done.size === now.size && done.mtimeMs === now.mtimeMs) return;
        if (prev && prev.size === now.size && prev.mtimeMs === now.mtimeMs && now.size > 0) {
          this.settling.delete(path);
          this.handOff(path, now);
          return;
        }
        clearTimeout(this.settling.get(path));
        this.settling.set(path, setTimeout(() => this.consider(path, now), this.settleMs));
      },
      () => {
        clearTimeout(this.settling.get(path));
        this.settling.delete(path); // deleted or locked; a later event/rescan retries
      },
    );
  }

  private handOff(path: string, seen: Seen): void {
    this.handled.set(path, seen);
    const p = this.opts
      .onReplay(path)
      .then(() => this.opts.log.info("demo picked up", { path }))
      .catch((e: unknown) => {
        this.handled.delete(path); // retry on next rescan
        this.opts.log.warn("demo hand-off failed", { path, error: e instanceof Error ? e.message : String(e) });
      })
      .finally(() => this.inFlight.delete(p));
    this.inFlight.add(p);
  }
}

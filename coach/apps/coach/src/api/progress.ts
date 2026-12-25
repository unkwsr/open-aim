/**
 * What Coach is reading right now, file by file (contracts ReplayProgress). Fed by Operations (new files, order) and by
 * CoachDb (every status change of the pipeline), so it covers imports and Demos-folder pickups the same way.
 * Known files Coach tries again by itself (failed or waiting ones, on every start) are "quiet": they never show, so a
 * replay of an old match does not come back as news.
 */
import { REPLAY_JOBS_MAX, type ReplayJob, type ReplayProgress, type ReplayStage, type ReplayStatus } from "@vaim-coach/contracts";

const STAGE: Record<ReplayStatus, ReplayStage> = {
  queued: "waiting",
  converting: "reading",
  ingesting: "reading",
  analyzing: "analysing",
  done: "done",
  failed: "failed",
  waiting_for_parser: "needs_parser",
};
const ENDED = new Set<ReplayStage>(["done", "failed", "needs_parser"]);
const ORDER: ReplayStage[] = ["analysing", "reading", "waiting", "failed", "needs_parser", "done"];

export interface TrackedJob extends ReplayJob {
  /** The exact pipeline status (the Coach panel names each step). */
  status: ReplayStatus;
}
type Job = TrackedJob & { quiet: boolean };

/** A stored status detail (log language) as one plain sentence for the player. null when the file did not fail. */
export function plainReason(status: ReplayStatus, detail: string | null): string | null {
  if (status === "waiting_for_parser") {
    return detail && /no parser pack/i.test(detail)
      ? "The replay reader is not installed yet."
      : "From a newer VALORANT version than the replay reader knows.";
  }
  if (status !== "failed") return null;
  const d = detail ?? "";
  if (/PUUID is not in this match/i.test(d)) return "Your account did not play in this match.";
  if (/meSubject|identity/i.test(d)) return "Could not tell which player is you.";
  if (/timed out/i.test(d)) return "Reading took too long and was stopped.";
  if (/memory/i.test(d)) return "The replay needed too much memory.";
  if (/SHA-256|parser-pack|cannot read vrfkit/i.test(d)) return "The replay reader on this PC is damaged.";
  if (/file is gone|ENOENT/i.test(d)) return "The replay file is no longer on this PC.";
  if (/not a \.vrf/i.test(d)) return "Not a VALORANT replay file.";
  if (/copy failed/i.test(d)) return "The file could not be copied. Is the disk full?";
  if (/^vrfkit|match id/i.test(d)) return "The file is damaged or not a full replay.";
  return "Something went wrong while measuring this match.";
}

export class ProgressTracker {
  private readonly jobs = new Map<string, Job>();
  private readonly bySha = new Map<string, string>();
  private readonly listeners = new Set<() => void>();
  private seq = 0;

  /** Called on every change. Returns how to stop. */
  onChange(cb: () => void): () => void {
    this.listeners.add(cb);
    return () => void this.listeners.delete(cb);
  }

  add(file: { name: string | null; playedAt?: number | null; quiet?: boolean }): string {
    const quiet = file.quiet ?? false;
    if (!quiet && !this.active()) for (const j of [...this.jobs.values()]) if (!j.quiet) this.remove(j.id); // a new batch
    const id = `job-${++this.seq}`;
    this.jobs.set(id, { id, matchId: null, name: file.name?.slice(0, 260) || null, playedAt: file.playedAt ?? null, status: "queued", stage: "waiting", reason: null, quiet });
    if (!quiet) this.changed();
    return id;
  }

  /** The job's file is known by content now. If that file is already being read, the job joins it. */
  link(id: string, sha256: string, matchId: string, playedAt: number | null): void {
    const job = this.jobs.get(id);
    if (!job) return;
    const other = this.jobs.get(this.bySha.get(sha256) ?? "");
    if (other && other !== job && !ENDED.has(other.stage)) {
      if (!job.quiet) other.quiet = false;
      this.remove(id);
    } else {
      if (other && other !== job) this.remove(other.id);
      Object.assign(job, { matchId, playedAt: playedAt ?? job.playedAt });
      this.bySha.set(sha256, id);
    }
    this.changed();
  }

  has(sha256: string): boolean {
    const j = this.jobs.get(this.bySha.get(sha256) ?? "");
    return !!j && !ENDED.has(j.stage);
  }

  status(sha256: string, status: ReplayStatus, detail: string | null, matchId: string | null): void {
    const j = this.jobs.get(this.bySha.get(sha256) ?? "");
    if (j) this.set(j, status, detail, matchId);
  }

  fail(id: string, detail: string): void {
    const j = this.jobs.get(id);
    if (j) this.set(j, "failed", detail, null);
  }

  drop(id: string): void {
    if (!this.jobs.has(id)) return;
    this.remove(id);
    this.changed();
  }

  dropFile(sha256: string): void {
    this.drop(this.bySha.get(sha256) ?? "");
  }

  /** Is anything (that shows) still being read? */
  active(): boolean {
    return this.shown().some((j) => !ENDED.has(j.stage));
  }

  shown(): readonly TrackedJob[] {
    return [...this.jobs.values()].filter((j) => !j.quiet);
  }

  snapshot(): ReplayProgress {
    const all = this.shown();
    const jobs = [...all].sort((a, b) => ORDER.indexOf(a.stage) - ORDER.indexOf(b.stage)).slice(0, REPLAY_JOBS_MAX);
    return {
      total: all.length,
      ready: all.filter((j) => j.stage === "done").length,
      failed: all.filter((j) => j.stage === "failed" || j.stage === "needs_parser").length,
      jobs: jobs.map(({ id, matchId, name, playedAt, stage, reason }) => ({ id, matchId, name, playedAt, stage, reason })),
    };
  }

  private set(j: Job, status: ReplayStatus, detail: string | null, matchId: string | null): void {
    Object.assign(j, { status, stage: STAGE[status], reason: plainReason(status, detail), matchId: matchId ?? j.matchId });
    if (!j.quiet) this.changed();
  }

  private remove(id: string): void {
    this.jobs.delete(id);
    for (const [sha, j] of this.bySha) if (j === id) this.bySha.delete(sha);
  }

  private changed(): void {
    for (const cb of this.listeners) cb();
  }
}

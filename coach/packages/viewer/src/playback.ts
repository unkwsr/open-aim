import type { ClipTrack } from "@vaim-coach/contracts";

export interface PlaybackOptions {
  /** Allowed speeds, ascending. Default from CoachConfig.viewer.speeds. */
  speeds?: readonly number[];
  startClipId?: string | null;
}

/**
 * Clock of the viewer. Deterministic: time only moves through `advance(dtMs)`,
 * so tests drive it without a browser. Times are round-relative ms.
 */
export class Playback {
  readonly speeds: readonly number[];
  private index = 0;
  private time = 0;
  private rate: number;
  playing = true;
  loop = true;

  constructor(
    readonly clips: readonly ClipTrack[],
    opts: PlaybackOptions = {},
  ) {
    if (clips.length === 0) throw new Error("viewer needs at least one clip");
    this.speeds = [...(opts.speeds ?? [0.25, 0.5, 1])].sort((a, b) => a - b);
    this.rate = this.speeds[this.speeds.length - 1] ?? 1;
    const start = opts.startClipId ? clips.findIndex((c) => c.clip.id === opts.startClipId) : 0;
    this.go(Math.max(0, start));
  }

  get clip(): ClipTrack {
    return this.clips[this.index] as ClipTrack;
  }
  get clipIndex(): number {
    return this.index;
  }
  get t(): number {
    return this.time;
  }
  get speed(): number {
    return this.rate;
  }

  /** Move the clock by `dtMs` of wall time (scaled by speed). */
  advance(dtMs: number): void {
    if (!this.playing || dtMs <= 0) return;
    const { fromT, toT } = this.clip.loop;
    let t = this.time + dtMs * this.rate;
    if (this.loop && this.time <= toT && t > toT) {
      const span = Math.max(1, toT - fromT);
      t = fromT + ((t - toT) % span);
    }
    const end = this.clip.track.durationMs;
    if (t >= end) {
      t = end;
      this.playing = false;
    }
    this.time = t;
  }

  seek(t: number): void {
    this.time = Math.min(Math.max(0, t), this.clip.track.durationMs);
  }

  /** K: next clip. Stops at the last one. */
  next(): void {
    this.go(Math.min(this.index + 1, this.clips.length - 1));
  }
  /** J: previous clip. Stops at the first one. */
  prev(): void {
    this.go(Math.max(this.index - 1, 0));
  }
  jumpTo(clipId: string): boolean {
    const i = this.clips.findIndex((c) => c.clip.id === clipId);
    if (i < 0) return false;
    this.go(i);
    return true;
  }

  setSpeed(s: number): void {
    if (this.speeds.includes(s)) this.rate = s;
  }
  toggle(): void {
    if (!this.playing && this.time >= this.clip.track.durationMs) this.time = this.clip.loop.fromT;
    this.playing = !this.playing;
  }
  toggleLoop(): void {
    this.loop = !this.loop;
  }

  private go(i: number): void {
    this.index = i;
    this.time = this.clip.loop.fromT;
    this.playing = true;
  }
}

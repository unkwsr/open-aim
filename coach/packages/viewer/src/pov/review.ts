/**
 * Review modes of the match player ("mistakes", "fatal"): the marked mistakes play one at a time, each from its start to
 * a moment after its end, and stop there. Pure stepping, so it is tested without a page.
 */
import type { PovMark, PovMatch } from "./scene.js";

/** The picture runs on this long after a mistake's end, so the death is seen. */
export const TAIL_MS = 900;

/** The mistakes of this view in match order. */
export const reviewMarks = (marks: PovMark[]): PovMark[] => marks.filter((m) => m.top).sort((a, b) => a.from - b.from || a.sight - b.sight);

/** Where a mistake stops playing. */
export const endOf = (m: PovMark, matchEnd = Infinity): number => Math.min(matchEnd - 1, m.to + TAIL_MS);

/** The mistake to open with: `startId` when it is one of them, else the first. */
export const firstMark = (list: PovMark[], startId: string): PovMark | null => list.find((m) => m.id === startId) ?? list[0] ?? null;

/** The mistake before or after `cur`, or (no current one) before or after `t`. null at either end. */
export function stepMark(list: PovMark[], cur: PovMark | null, t: number, dir: 1 | -1): PovMark | null {
  const i = cur ? list.indexOf(cur) : -1;
  if (i >= 0) return list[i + dir] ?? null;
  return (dir > 0 ? list.find((m) => m.from > t) : list.findLast((m) => m.to < t)) ?? null;
}

/** The mistake playing at `t`, if any (after a scrub, or when free playback runs into one). */
export const markCovering = (list: PovMark[], t: number, matchEnd = Infinity): PovMark | null => list.find((m) => t >= m.from && t < endOf(m, matchEnd)) ?? null;

/**
 * One step of review playback from `t` towards `next`: stays inside the current mistake, picks one up when free
 * playback reaches its start, and reports its end.
 */
export function advance(list: PovMark[], cur: PovMark | null, t: number, next: number, matchEnd: number): { t: number; cur: PovMark | null; ended: boolean } {
  const m = cur ?? list.find((x) => x.from > t - 1 && x.from <= next) ?? null;
  if (!m) return { t: Math.min(matchEnd - 1, next), cur: null, ended: false };
  const limit = endOf(m, matchEnd);
  return next >= limit ? { t: limit, cur: m, ended: true } : { t: next, cur: m, ended: false };
}

/** 1× when the player has it, else the fastest. */
export const reviewSpeed = (speeds: number[]): number => (speeds.includes(1) ? 1 : Math.max(...speeds));

/** Why it went wrong, as short tags on the card. */
export function causeTags(m: Pick<PovMark, "debuff" | "unseen" | "died">): { text: string; kind: "debuff" | "unseen" | "died" }[] {
  const out: { text: string; kind: "debuff" | "unseen" | "died" }[] = [];
  if (m.debuff) out.push({ text: m.debuff === "blind" ? "Flashed" : "Stunned", kind: "debuff" });
  if (m.unseen) out.push({ text: "Never saw them", kind: "unseen" });
  if (m.died) out.push({ text: "Died", kind: "died" });
  return out;
}

/** "Flashed 1.8 s" */
export const debuffTitle = (d: PovMatch["debuffs"][number]): string => `${d.kind === "blind" ? "Flashed" : "Stunned"} ${(Math.max(0, d.to - d.from) / 1000).toFixed(1)} s`;

export const MODE_TITLE: Record<PovMatch["mode"], string> = { video: "Match replay", mistakes: "Every mistake", fatal: "3 most fatal" };

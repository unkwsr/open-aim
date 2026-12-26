import { createHash } from "node:crypto";

const sha1 = (s: string) => createHash("sha1").update(s, "utf8").digest("hex");

/**
 * shareCode exactly as docs/scenario-format.md "Making a shareCode" describes:
 * sha1('aimlocal-set:' + name), first 16 hex characters. Same name → same code, which keeps
 * re-generating a drill idempotent (it replaces itself instead of piling up copies).
 */
export const shareCodeFor = (name: string): string => sha1(`aimlocal-set:${name}`).slice(0, 16);

/** sceneHash: sha1 of the doc string, 16 hex characters (as the Studio computes it). */
export const sceneHashFor = (doc: string): string => sha1(doc).slice(0, 16);

/** Stable playlist id from its name. */
export const playlistIdFor = (name: string): string => `ai-${sha1(`vaim-coach-playlist:${name}`).slice(0, 10)}`;

/** Deterministic 31-bit seed from a string, for doc.meta.seed. */
export const seedFor = (s: string): number => parseInt(sha1(`seed:${s}`).slice(0, 8), 16) & 0x7fffffff;

/** "YYYY-MM-DD HH:MM:SS" in UTC, the timestamp format scenario files use. */
export function stamp(d: Date): string {
  const p = (n: number) => String(n).padStart(2, "0");
  return `${d.getUTCFullYear()}-${p(d.getUTCMonth() + 1)}-${p(d.getUTCDate())} ${p(d.getUTCHours())}:${p(d.getUTCMinutes())}:${p(d.getUTCSeconds())}`;
}

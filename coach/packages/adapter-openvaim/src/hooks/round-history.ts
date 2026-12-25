// Trainer round history. openVaim keeps the last 300 finished rounds in localStorage "al-workshop-runs-v1"
// (newest first; a deleted round keeps its record with deletedAt). Each new round is also announced with the
// window event "aim-local-result" ({ record, source, eligible }). A running playlist is in sessionStorage
// "es-playlist-live-v1" ({ pid, startedAt, ... }). We only read these; we never write them.
// Record shape (validated by the game on load): id, shareCode, sceneHash, name, end (cleared|died|time),
// createdAt (ms), seconds, score, accuracy (percent), damage|killed|total (number|null), firstShotHitRate.
import type { RoundResult } from "@vaim-coach/contracts";
import type { Hook } from "./types.js";
import { guard, ok, fail, win, isFn } from "./types.js";

export const RUNS_KEY = "al-workshop-runs-v1";
export const RESULT_EVENT = "aim-local-result";
export const LIVE_PLAYLIST_KEY = "es-playlist-live-v1";
const ENDS = new Set(["cleared", "died", "time"]);

const num = (v: unknown): v is number => typeof v === "number" && Number.isFinite(v);

/** Same checks openVaim applies when it loads the list. */
export function isRecord(raw: unknown): raw is Record<string, unknown> & { id: string; shareCode: string; name: string; createdAt: number; seconds: number; score: number; accuracy: number } {
  if (!raw || typeof raw !== "object") return false;
  const r = raw as Record<string, unknown>;
  return typeof r.id === "string" && typeof r.shareCode === "string" && typeof r.sceneHash === "string" && typeof r.name === "string" &&
    ENDS.has(r.end as string) && num(r.createdAt) && num(r.seconds) && num(r.score) && num(r.accuracy);
}

export interface PlaylistRun { playlistId: string; playlistRunId: string }

export function toResult(raw: unknown, run: PlaylistRun | null = null): RoundResult | null {
  if (!isRecord(raw)) return null;
  return {
    code: raw.shareCode,
    name: raw.name || null,
    at: Math.max(0, Math.round(raw.createdAt)),
    score: raw.score,
    accuracy: Math.min(1, Math.max(0, raw.accuracy / 100)), // the game stores percent
    durationMs: raw.seconds >= 0 ? Math.round(raw.seconds * 1000) : null,
    playlistId: run?.playlistId ?? null,
    playlistRunId: run?.playlistRunId ?? null,
  };
}

export function readRaw(): unknown[] | null {
  const text = localStorage.getItem(RUNS_KEY);
  if (text == null) return [];
  const parsed: unknown = JSON.parse(text);
  return Array.isArray(parsed) ? parsed : null;
}

/** Finished rounds after `since` (epoch ms, exclusive), oldest first, deleted ones left out. */
export function listResults(since = 0): RoundResult[] {
  const out: RoundResult[] = [];
  for (const item of readRaw() ?? []) {
    if (item && typeof item === "object" && (item as Record<string, unknown>).deletedAt !== undefined) continue;
    const r = toResult(item);
    if (r && r.at > since) out.push(r);
  }
  return out.sort((a, b) => a.at - b.at);
}

/** The playlist run in progress, if any. */
export function currentPlaylistRun(): PlaylistRun | null {
  try {
    const live = JSON.parse(sessionStorage.getItem(LIVE_PLAYLIST_KEY) ?? "null") as { pid?: unknown; startedAt?: unknown } | null;
    if (!live || typeof live.pid !== "string" || !live.pid) return null;
    return { playlistId: live.pid, playlistRunId: `${live.pid}-${num(live.startedAt) ? live.startedAt : 0}` };
  } catch { return null; }
}

let liveListener: ((event: Event) => void) | null = null;
let lastId = "";

/** Calls fn once for every finished round. Returns a function that stops listening. */
export function onRound(fn: (result: RoundResult) => void): () => void {
  if (liveListener) window.removeEventListener(RESULT_EVENT, liveListener);
  const listener = (event: Event) => {
    try {
      const record = ((event as CustomEvent).detail as { record?: unknown } | undefined)?.record;
      if (!isRecord(record) || record.id === lastId) return;
      lastId = record.id;
      const result = toResult(record, currentPlaylistRun());
      if (result) fn(result);
    } catch { /* never into the game */ }
  };
  liveListener = listener;
  window.addEventListener(RESULT_EVENT, listener);
  return () => { window.removeEventListener(RESULT_EVENT, listener); if (liveListener === listener) liveListener = null; };
}

export const roundHistory: Hook = {
  feature: "roundHistory",
  probe: () => guard(() => {
    const raw = readRaw();
    if (raw === null) return fail(`${RUNS_KEY} is not a list any more`);
    const live = isFn(win().__aimWorkshopRuns?.pushRun) ? "; live run store present" : "";
    if (!raw.length) return ok(`no rounds yet${live}`);
    const valid = raw.filter(isRecord).length;
    // openVaim drops invalid records itself, so a mostly-invalid list means the record shape changed.
    return valid >= Math.ceil(raw.length / 2) ? ok(`${valid}/${raw.length} rounds readable${live}`) : fail(`only ${valid}/${raw.length} rounds match the known shape`);
  }),
};

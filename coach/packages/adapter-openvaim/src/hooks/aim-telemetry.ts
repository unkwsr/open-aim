// Trainer aim telemetry. The vAim engine dispatches the window event "aim-telemetry" after each native round:
//   { v: 1, shareCode: string|null, at: epoch ms, durationMs, shots, hits, headshots, kills, movingShotRatio,
//     trackingOnTarget, trackingHead, targets: [{ spawnAngleDeg, reactionMs, firstHitMs, killMs, stop, stopErrDeg,
//     straightness, shots, hits, missErrDeg, onTarget }] }   (ms / degrees / 0..1; null = not measured)
// aim-detail-v2 (v 1 or 2) adds, all optional: round trackingLagMs (signed), trackingReacquireMs, accuracyHalves
// [first, second]; target flickDirDeg (0 = right, 90 = up), distanceM, movingWhenSeen, peakSpeedDps, onTargetMs,
// settleMs, corrections, missYawDeg/missPitchDeg (signed, + = right/above), headHits, rushedShots.
// and then (or before) its round record with "aim-local-result" (round-history.ts). The record carries more than
// round-history reads, as built by the game (xe() in its workshop-runs chunk): type, mapId, avgKillTime (ms, 0 = none),
// firstShotHitRate and overshootRatio (percent, like accuracy), killed, total, headshots (kills on the head) and shots.
// One AimRound per record: "record" from the record alone, "native" when telemetry of the same drill arrived
// within MERGE_MS. Shapes are checked by hand (no zod in the page) and nothing here ever throws into the game.
import type { AimRound, AimTarget, DrillType } from "@vaim-coach/contracts";
import type { Hook } from "./types.js";
import { guard, ok } from "./types.js";
import { isRecord, readRaw, RESULT_EVENT, roundHistory } from "./round-history.js";

export const TELEMETRY_EVENT = "aim-telemetry";
/** Telemetry and record of one round are paired when they arrive at most this far apart. */
export const MERGE_MS = 10_000;
/** How long a record waits for telemetry that comes after it. */
export const WAIT_MS = 1_500;
/** Stored rounds sent at most per backfill (the bridge outbox holds 200 messages). */
export const BACKFILL_MAX = 150;
const MAX_TARGETS = 300;
const TYPES = new Set<DrillType>(["basic", "flash", "hold", "aim", "moment"]);
const STOPS = new Set(["over", "under", "on"]);

type Obj = Record<string, unknown>;
const obj = (v: unknown): v is Obj => !!v && typeof v === "object" && !Array.isArray(v);
const num = (v: unknown): v is number => typeof v === "number" && Number.isFinite(v);
/** Non-negative number, else null. */
const nn = (v: unknown): number | null => (num(v) && v >= 0 ? v : null);
/** Any finite number (signed), else null. */
const fin = (v: unknown): number | null => (num(v) ? v : null);
/** Non-negative integer, else null. */
const int = (v: unknown): number | null => (num(v) && v >= 0 && Number.isInteger(v) ? v : null);
/** A 0..1 share, else null. */
const share = (v: unknown): number | null => (num(v) && v >= 0 && v <= 1 ? v : null);
/** A percent (0..100) as a 0..1 share, else null. */
const pct = (v: unknown): number | null => (num(v) && v >= 0 && v <= 100 ? Math.round(v * 100) / 10_000 : null);

/** Telemetry of one native round, checked. */
export interface Telemetry {
  shareCode: string | null;
  at: number;
  durationMs: number | null;
  shots: number | null;
  hits: number | null;
  headshots: number | null;
  kills: number | null;
  movingShotRatio: number | null;
  trackingOnTarget: number | null;
  trackingHead: number | null;
  trackingLagMs?: number | null;
  trackingReacquireMs?: number | null;
  accuracyHalves?: [number | null, number | null] | null;
  targets: AimTarget[];
}

// Field lists instead of object literals: the in-page bundle has a size budget.
const TARGET_NN = ["spawnAngleDeg", "reactionMs", "firstHitMs", "killMs", "stopErrDeg", "missErrDeg"] as const;
const TARGET_SHARE = ["straightness", "onTarget"] as const;
// v2 fields: only copied when the engine sends them, so v1 targets stay as they were.
const TARGET_NN2 = ["distanceM", "peakSpeedDps", "onTargetMs", "settleMs"] as const;
const TARGET_INT2 = ["corrections", "headHits", "rushedShots"] as const;
const TARGET_FIN2 = ["missYawDeg", "missPitchDeg"] as const;
const ROUND_INT = ["shots", "hits", "headshots", "kills"] as const;
const ROUND_SHARE = ["movingShotRatio", "trackingOnTarget", "trackingHead"] as const;

export function toTarget(raw: unknown): AimTarget | null {
  if (!obj(raw)) return null;
  const shots = int(raw.shots), hits = int(raw.hits);
  if (shots === null || hits === null) return null;
  const stop = raw.stop ?? null;
  if (stop !== null && !STOPS.has(stop as string)) return null;
  const t: Obj = { stop, shots, hits };
  for (const k of TARGET_NN) t[k] = nn(raw[k]);
  for (const k of TARGET_SHARE) t[k] = share(raw[k]);
  const has = (k: string) => k in raw;
  for (const k of TARGET_NN2) if (has(k)) t[k] = nn(raw[k]);
  for (const k of TARGET_INT2) if (has(k)) t[k] = int(raw[k]);
  for (const k of TARGET_FIN2) if (has(k)) t[k] = fin(raw[k]);
  if (has("flickDirDeg")) { const d = raw.flickDirDeg; t.flickDirDeg = num(d) && d >= 0 && d <= 360 ? d : null; }
  if (has("movingWhenSeen")) t.movingWhenSeen = typeof raw.movingWhenSeen === "boolean" ? raw.movingWhenSeen : null;
  return t as AimTarget;
}

/** The event detail as Telemetry, or null when it is not version 1 or 2 of the shape. Bad targets are dropped. */
export function toTelemetry(raw: unknown): Telemetry | null {
  if (!obj(raw) || (raw.v !== 1 && raw.v !== 2) || !num(raw.at)) return null;
  if (raw.shareCode !== null && typeof raw.shareCode !== "string") return null;
  const t: Obj = {
    shareCode: raw.shareCode,
    at: Math.max(0, Math.round(raw.at)),
    durationMs: nn(raw.durationMs),
    targets: Array.isArray(raw.targets) ? raw.targets.slice(0, MAX_TARGETS).map(toTarget).filter((x) => x !== null) : [],
  };
  for (const k of ROUND_INT) t[k] = int(raw[k]);
  for (const k of ROUND_SHARE) t[k] = share(raw[k]);
  if ("trackingLagMs" in raw) t.trackingLagMs = fin(raw.trackingLagMs);
  if ("trackingReacquireMs" in raw) t.trackingReacquireMs = nn(raw.trackingReacquireMs);
  if ("accuracyHalves" in raw) {
    const h = raw.accuracyHalves;
    t.accuracyHalves = Array.isArray(h) && h.length === 2 ? [share(h[0]), share(h[1])] : null;
  }
  return t as unknown as Telemetry;
}

/** A round record (plus its telemetry, if any) as an AimRound. Legacy best-time records carry no aim data: null. */
export function toAimRound(raw: unknown, t: Telemetry | null = null): AimRound | null {
  if (!isRecord(raw) || raw.id.startsWith("legacy-")) return null;
  const shots = t?.shots ?? int(raw.shots);
  const flicked = shots !== null && shots > 0; // the game writes 0 % first-shot/overshoot when nothing was measured
  const avgKill = nn(raw.avgKillTime);
  const stops = t ? t.targets.filter((x) => x.stop !== null) : [];
  const under = stops.length ? Math.round((stops.filter((x) => x.stop === "under").length / stops.length) * 10_000) / 10_000 : null;
  const accuracy = pct(raw.accuracy);
  return {
    code: raw.shareCode,
    name: raw.name || null,
    type: TYPES.has(raw.type as DrillType) ? (raw.type as DrillType) : null,
    at: Math.max(0, Math.round(raw.createdAt)),
    durationMs: t?.durationMs ?? (raw.seconds >= 0 ? Math.round(raw.seconds * 1000) : null),
    source: t ? "native" : "record",
    score: raw.score,
    shots,
    hits: t?.hits ?? (shots !== null && accuracy !== null ? Math.round(shots * accuracy) : null),
    headshots: t?.headshots ?? int(raw.headshots),
    kills: t?.kills ?? int(raw.killed),
    accuracy,
    firstShotHitRate: flicked ? pct(raw.firstShotHitRate) : null,
    avgKillMs: avgKill !== null && avgKill > 0 ? avgKill : null,
    overshootRatio: flicked ? pct(raw.overshootRatio) : null,
    undershootRatio: under,
    movingShotRatio: t?.movingShotRatio ?? null,
    trackingOnTarget: t?.trackingOnTarget ?? null,
    trackingHead: t?.trackingHead ?? null,
    ...(t?.trackingLagMs !== undefined && { trackingLagMs: t.trackingLagMs }),
    ...(t?.trackingReacquireMs !== undefined && { trackingReacquireMs: t.trackingReacquireMs }),
    ...(t?.accuracyHalves !== undefined && { accuracyHalves: t.accuracyHalves }),
    targets: t?.targets ?? [],
  };
}

/** Stored rounds after `since` (exclusive) as "record" AimRounds, newest `max`, oldest first, deleted ones left out. */
export function listAimRounds(since = 0, max = BACKFILL_MAX): AimRound[] {
  const out: AimRound[] = [];
  for (const item of readRaw() ?? []) {
    if (obj(item) && item.deletedAt !== undefined) continue;
    const r = toAimRound(item);
    if (r && r.at > since) out.push(r);
  }
  return out.sort((a, b) => a.at - b.at).slice(-max);
}

let nativeSeen = 0;
let off: (() => void) | null = null;

/**
 * Calls fn once per finished round with its AimRound: merged with the round's telemetry when it arrives within
 * MERGE_MS (before the record, or up to WAIT_MS after it). Returns a function that stops listening.
 */
export function onAimRound(fn: (round: AimRound) => void, now: () => number = Date.now): () => void {
  off?.();
  const telemetry: { t: Telemetry; got: number }[] = [];
  const waiting = new Map<string, { record: unknown; code: string; got: number; timer: ReturnType<typeof setTimeout> }>();
  let lastId = "";
  const emit = (record: unknown, t: Telemetry | null) => {
    try { const r = toAimRound(record, t); if (r) fn(r); } catch { /* never into the game */ }
  };
  const fresh = (got: number) => now() - got <= MERGE_MS;
  const matches = (t: Telemetry, code: string) => t.shareCode === null || t.shareCode === code;

  const onTelemetry = (event: Event) => {
    try {
      const t = toTelemetry((event as CustomEvent).detail);
      if (!t) return;
      nativeSeen++;
      for (const [id, w] of waiting) {
        if (!matches(t, w.code) || !fresh(w.got)) continue;
        clearTimeout(w.timer); waiting.delete(id); emit(w.record, t);
        return;
      }
      telemetry.push({ t, got: now() });
      while (telemetry.length > 8 || (telemetry[0] && !fresh(telemetry[0].got))) telemetry.shift();
    } catch { /* never into the game */ }
  };
  const onRecord = (event: Event) => {
    try {
      const record = ((event as CustomEvent).detail as { record?: unknown } | undefined)?.record;
      if (!isRecord(record) || record.id === lastId) return;
      lastId = record.id;
      const i = telemetry.findIndex((x) => matches(x.t, record.shareCode) && fresh(x.got));
      if (i >= 0) { const [hit] = telemetry.splice(i, 1); emit(record, hit?.t ?? null); return; }
      const id = record.id;
      const timer = setTimeout(() => { const w = waiting.get(id); waiting.delete(id); if (w) emit(w.record, null); }, WAIT_MS);
      waiting.set(id, { record, code: record.shareCode, got: now(), timer });
    } catch { /* never into the game */ }
  };
  window.addEventListener(TELEMETRY_EVENT, onTelemetry);
  window.addEventListener(RESULT_EVENT, onRecord);
  const stop = () => {
    window.removeEventListener(TELEMETRY_EVENT, onTelemetry);
    window.removeEventListener(RESULT_EVENT, onRecord);
    for (const w of waiting.values()) clearTimeout(w.timer);
    waiting.clear();
    if (off === stop) off = null;
  };
  off = stop;
  return stop;
}

/** Works wherever the round records are readable (round-history); the detail says whether native telemetry came in. */
export const aimTelemetry: Hook = {
  feature: "aimTelemetry",
  probe: () => guard(() => {
    const base = roundHistory.probe();
    return base.ok ? ok(`${base.detail}; ${nativeSeen ? `native telemetry: ${nativeSeen} round(s)` : "records only so far"}`) : base;
  }),
};

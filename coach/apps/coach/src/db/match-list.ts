/**
 * Replays home: stored match rows (CoachDb.matchRows) → MatchSummary for the page's `matchList`.
 * Names and images come from injected lookups (valorant-api caches); offline they fall back to the
 * raw map id / agent value and no image. Every summary is parsed with the contract; a row that does
 * not fit is dropped and logged, never the whole list.
 */
import { MATCH_LIST_MAX, MatchSummary, type ReplayStatus } from "@vaim-coach/contracts";
import { mapIdOf, mapNameOf } from "@vaim-coach/drills";
import { plainReason } from "../api/progress.js";
import type { CoachDb, MatchRow } from "./database.js";

export { MATCH_LIST_MAX };

export interface MatchListLookups {
  /** Display name + https tile for a replay map name; null when unknown or offline. */
  map?: (raw: string) => Promise<{ displayName: string; image: string | null } | null>;
  /** Agent UUID (lower case) → display name. */
  agents?: () => Promise<Record<string, string>>;
  warn?: (msg: string, data: Record<string, unknown>) => void;
}

const STATUS: Record<ReplayStatus, MatchSummary["status"]> = {
  done: "ready",
  queued: "analyzing",
  converting: "analyzing",
  ingesting: "analyzing",
  analyzing: "analyzing",
  waiting_for_parser: "waiting_for_parser",
  failed: "failed",
};

/**
 * Score and result from `replays.score`. The stored score is read as my team first, which is how the report
 * (written from my side: my agent, my clips) states it. Nothing is guessed: a score that is not "N-N", or whose
 * rounds add up to more than the match had, gives null for both. Today the analyzer stores no score (vrfkit's
 * rounds carry no winner), so both are null until a producer writes one.
 */
export function scoreOf(score: string | null, rounds: number | null): { score: string | null; result: MatchSummary["result"] } {
  const m = score ? /^\s*(\d{1,2})\s*[-:]\s*(\d{1,2})\s*$/.exec(score) : null;
  if (!m) return { score: null, result: null };
  const mine = Number(m[1]);
  const theirs = Number(m[2]);
  if (rounds !== null && mine + theirs > rounds) return { score: null, result: null };
  return { score: `${mine}-${theirs}`, result: mine > theirs ? "win" : mine < theirs ? "loss" : "draw" };
}

/** Offline map name: the drills table ("triad" → "Haven"), else the raw id's last path part. */
function fallbackMapName(raw: string): string {
  const id = mapIdOf(raw);
  if (id) return mapNameOf(id);
  return (raw.split(/[\\/]/).filter(Boolean).at(-1) ?? raw).slice(0, 64);
}

export async function buildMatchList(rows: readonly MatchRow[], o: MatchListLookups = {}): Promise<MatchSummary[]> {
  const warn = o.warn ?? (() => {});
  const maps = new Map<string, { displayName: string; image: string | null } | null>();
  for (const raw of new Set(rows.flatMap((r) => (r.map ? [r.map] : [])))) {
    maps.set(raw, await (o.map?.(raw) ?? Promise.resolve(null)).catch((e: unknown) => (warn("match list: map lookup failed", { map: raw, error: String(e).slice(0, 300) }), null)));
  }
  const names = rows.some((r) => r.agent) && o.agents
    ? await o.agents().catch((e: unknown) => (warn("match list: agent names failed", { error: String(e).slice(0, 300) }), {} as Record<string, string>))
    : {};

  const out: MatchSummary[] = [];
  for (const r of rows.slice(0, MATCH_LIST_MAX)) {
    const map = r.map ? (maps.get(r.map) ?? null) : null;
    const s = MatchSummary.safeParse({
      matchId: r.matchId,
      map: r.map ? (map?.displayName ?? fallbackMapName(r.map)) : null,
      mapImage: map?.image ?? null,
      mode: r.mode,
      playedAt: r.playedAt,
      ...scoreOf(r.score, r.rounds),
      agent: r.agent ? (names[r.agent.toLowerCase()] ?? r.agent).slice(0, 64) : null,
      rounds: r.rounds,
      mistakes: r.clips,
      unreviewed: r.unreviewed,
      status: STATUS[r.status],
      duels: r.duels,
      firstBullets: r.firstBullets,
      clips: r.topClips,
      durationMs: r.durationMs,
      reason: plainReason(r.status, r.statusDetail),
    });
    if (s.success) out.push(s.data);
    else warn("match list: row dropped", { matchId: r.matchId.slice(0, 128), error: s.error.message.slice(0, 300) });
  }
  return out;
}

/** The Replays home list straight from the database. */
export async function matchList(db: Pick<CoachDb, "matchRows">, o: MatchListLookups = {}): Promise<MatchSummary[]> {
  return buildMatchList(await db.matchRows(MATCH_LIST_MAX), o);
}

/**
 * The mistakes of one match, for the match player's modes: every death (seen coming or not, flashed or stunned
 * or not) and every stored clip, in match order. Plain rules on the replay's own events; the same match gives the
 * same list.
 */
import type { Clip, ReplayMode } from "@vaim-coach/contracts";
import { deathsOf, type Fight } from "./moment.js";
import type { ViewerMatchData } from "./service.js";

/** A flash or stun still counts this long after it ended (the aim is not back yet), like the analysis. */
const RECOVER_MS = 300;
/** How many "3 most fatal" shows. */
export const FATAL = 3;

export interface Mistake {
  /** Clip id, else the id of its fight, else `death-<round>-<ms>` (a death with no fight). */
  id: string;
  clip: Clip | null;
  engagementId: string | null;
  /** What a drill is rebuilt from, round-relative. For a death: its last seconds. */
  fight: Fight;
  died: boolean;
  /** Flashed or stunned between first sight (or the seconds before the death) and its end. */
  debuff: "blind" | "concuss" | null;
  /** Killed by someone I never had in sight, and not blinded. */
  unseen: boolean;
  /** "R7 1:23 · what happened · lost": the clip's own text (time of first sight) when it has one, else the time of the death. */
  line: string;
}

const clock = (ms: number) => `${Math.floor(ms / 60_000)}:${String(Math.floor(ms / 1000) % 60).padStart(2, "0")}`;

/** Every mistake of the match, in match order. */
export function mistakesOf(data: ViewerMatchData, clips: Clip[]): Mistake[] {
  const { match, meSubject, engagements } = data;
  const me = match.players.find((p) => p.subject === meSubject);
  const mine = (match.debuffs ?? []).filter((d) => me?.character_net_guids.includes(d.character_net_guid));
  const startOf = (round: number) => match.rounds.find((r) => r.round === round)?.start_ms ?? 0;
  const debuffIn = (round: number, from: number, to: number) => {
    const s = startOf(round);
    // The longest one: a flash of 2 s says more than a stun of 0.2 s in the same fight.
    return mine.filter((d) => d.start_ms <= s + to && d.end_ms + RECOVER_MS >= s + from).sort((a, b) => b.end_ms - b.start_ms - (a.end_ms - a.start_ms))[0]?.kind ?? null;
  };
  const agentOf = (guid: string) => match.players.find((p) => p.subject === guid || p.character_net_guids.includes(Number(guid)))?.agent ?? null;
  const clipOf = new Map(clips.map((c) => [c.engagementId, c]));
  const out: Mistake[] = [];
  const taken = new Set<string>();

  for (const d of deathsOf(data)) {
    const e = d.engagementId ? engagements.find((x) => x.id === d.engagementId) : undefined;
    const clip = (e && clipOf.get(e.id)) ?? null;
    if (e) taken.add(e.id);
    const debuff = debuffIn(d.round, d.firstSightMs, d.endMs);
    const unseen = !e && !debuff;
    const who = agentOf(d.enemyGuid);
    const text = debuff
      ? `${debuff === "blind" ? "Flashed" : "Stunned"} when ${who ?? "an enemy"} killed you`
      : unseen ? `${who ?? "An enemy"} killed you from out of view` : `Duel with ${who ?? "an enemy"}`;
    out.push({
      id: clip?.id ?? e?.id ?? `death-${d.round}-${Math.round(d.endMs)}`,
      clip,
      engagementId: e?.id ?? null,
      fight: d,
      died: true,
      debuff,
      unseen,
      line: clip?.line ?? `R${d.round + 1} ${clock(d.endMs)} · ${text} · lost`,
    });
  }
  // Clips I walked away from: bad, not fatal.
  for (const clip of clips) {
    const e = engagements.find((x) => x.id === clip.engagementId);
    if (!e || taken.has(e.id)) continue;
    out.push({ id: clip.id, clip, engagementId: e.id, fight: e, died: false, debuff: debuffIn(e.round, e.firstSightMs, e.endMs), unseen: false, line: clip.line });
  }
  return out.sort((a, b) => a.fight.round - b.fight.round || a.fight.firstSightMs - b.fight.firstSightMs);
}

/**
 * Lower is worse. A death the analysis ranked first, then one I never saw coming (position), then a lost duel, then
 * one under a flash or stun (the least my aim's doing), then ranked clips I survived.
 */
function severity(m: Mistake): number {
  const rank = m.clip?.rank ?? 0;
  if (!m.died) return 400 + rank;
  if (m.clip) return rank;
  return m.unseen ? 100 : m.debuff ? 300 : 200;
}

/** The mistakes a mode steps through, in match order: all of them, or the three worst. */
export function mistakesFor(mode: ReplayMode, all: Mistake[]): Mistake[] {
  if (mode !== "fatal") return all;
  const worst = new Set(all.map((m, i) => ({ m, i })).sort((a, b) => severity(a.m) - severity(b.m) || a.i - b.i).slice(0, FATAL).map((x) => x.m));
  return all.filter((m) => worst.has(m));
}

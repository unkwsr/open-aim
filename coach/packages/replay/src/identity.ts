import type { MatchData } from "./ingest/types.js";

export type IdentityResult =
  | { ok: true; me: string; teamOf: Map<string, string>; enemies: Set<string>; teammates: Set<string> }
  | { ok: false; reason: "me_not_in_match" | "me_not_configured"; candidates: { subject: string; agent: string | null }[] };

/**
 * Who is "me", and who is on which team.
 *
 * The replay carries account subjects (PUUIDs), not Riot IDs, so the Riot ID
 * from config must be resolved to a subject outside `replay` (Coach does it
 * once, e.g. from the local Riot client, and stores it in config). If it is
 * missing, the caller gets the candidate list to ask the user once.
 *
 * Teams come from `PlayerInfo.team` when present. Otherwise they are inferred
 * by 2-colouring the damage graph: two players who damaged each other are on
 * opposite teams. Friendly fire is rare and loses the vote.
 */
export function resolveIdentity(match: MatchData, meSubject: string | null | undefined): IdentityResult {
  const candidates = match.players.map((p) => ({ subject: p.subject, agent: p.agent }));
  if (!meSubject) return { ok: false, reason: "me_not_configured", candidates };
  if (!match.players.some((p) => p.subject === meSubject)) return { ok: false, reason: "me_not_in_match", candidates };

  const teamOf = new Map<string, string>();
  const known = match.players.filter((p) => p.team);
  if (known.length === match.players.length) {
    for (const p of known) if (p.team) teamOf.set(p.subject, p.team);
  } else {
    inferTeams(match, meSubject, teamOf);
    for (const p of known) if (p.team) teamOf.set(p.subject, p.team);
  }
  const myTeam = teamOf.get(meSubject);
  const enemies = new Set<string>();
  const teammates = new Set<string>();
  for (const p of match.players) {
    if (p.subject === meSubject) continue;
    const t = teamOf.get(p.subject);
    if (t === undefined || myTeam === undefined) continue;
    (t === myTeam ? teammates : enemies).add(p.subject);
  }
  return { ok: true, me: meSubject, teamOf, enemies, teammates };
}

function inferTeams(match: MatchData, me: string, teamOf: Map<string, string>): void {
  // Edge weights: number of damage events between two players (either way).
  const w = new Map<string, Map<string, number>>();
  const add = (a: string, b: string) => {
    let m = w.get(a);
    if (!m) w.set(a, (m = new Map()));
    m.set(b, (m.get(b) ?? 0) + 1);
  };
  for (const d of match.damage) {
    if (!d.victim_subject || !d.damager_subject || d.victim_subject === d.damager_subject) continue;
    add(d.victim_subject, d.damager_subject);
    add(d.damager_subject, d.victim_subject);
  }
  // Greedy: assign the player with the strongest link to an assigned one, opposite team.
  teamOf.set(me, "A");
  const subjects = match.players.map((p) => p.subject);
  for (;;) {
    let best: { s: string; team: string; score: number } | null = null;
    for (const s of subjects) {
      if (teamOf.has(s)) continue;
      let votesA = 0;
      let votesB = 0;
      for (const [o, n] of w.get(s) ?? []) {
        const t = teamOf.get(o);
        if (t === "A") votesB += n; // damaged an A player → likely B
        else if (t === "B") votesA += n;
      }
      const score = Math.abs(votesA - votesB);
      if (score > 0 && (!best || score > best.score)) best = { s, team: votesA > votesB ? "A" : "B", score };
    }
    if (!best) break;
    teamOf.set(best.s, best.team);
  }
}

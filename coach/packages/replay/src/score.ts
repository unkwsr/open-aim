import type { MatchData } from "./ingest/types.js";

export interface MatchScore {
  /** My team first, e.g. "13-7". */
  score: string;
  result: "win" | "loss" | "draw";
}

const OTHER: Record<string, string> = { Red: "Blue", Blue: "Red" };

/**
 * Final score from vrfkit's per-round winner colour. The replay never says which colour I am, so it is voted from
 * the rounds where someone planted (their team attacked) or defused (their team defended), using the damage-graph
 * teams. Null when no round names a winner, no vote is possible, or the votes disagree.
 */
export function matchScore(match: MatchData, teamOf: Map<string, string>, me: string): MatchScore | null {
  const myTeam = teamOf.get(me);
  if (myTeam === undefined) return null;
  const subjectOf = new Map<number, string>();
  for (const p of match.players) for (const g of p.character_net_guids) subjectOf.set(g, p.subject);
  const mine = (guid: number | null | undefined): boolean | null => {
    const s = guid == null ? undefined : subjectOf.get(guid);
    const t = s === undefined ? undefined : teamOf.get(s);
    return t === undefined ? null : t === myTeam;
  };

  const votes = new Map<string, number>();
  const vote = (colour: string | undefined) => colour && OTHER[colour] && votes.set(colour, (votes.get(colour) ?? 0) + 1);
  for (const r of match.rounds) {
    const att = r.attacker_team ?? undefined;
    if (!att || !OTHER[att]) continue;
    const planter = mine(r.planter_guid);
    if (planter !== null) vote(planter ? att : OTHER[att]);
    const defuser = mine(r.defuser_guid);
    if (defuser !== null) vote(defuser ? OTHER[att] : att);
  }
  const red = votes.get("Red") ?? 0;
  const blue = votes.get("Blue") ?? 0;
  if (red === blue) return null;
  const colour = red > blue ? "Red" : "Blue";

  let won = 0;
  let lost = 0;
  for (const r of match.rounds) {
    if (r.winning_team === colour) won++;
    else if (r.winning_team === OTHER[colour]) lost++;
  }
  if (won + lost === 0) return null;
  return { score: `${won}-${lost}`, result: won > lost ? "win" : won < lost ? "loss" : "draw" };
}

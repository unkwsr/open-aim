/** One fight of a match as a drill on the same map. */
import type { AiDrill, Engagement, Vec3 } from "@vaim-coach/contracts";
import { MOMENT_HZ, momentDrill } from "@vaim-coach/drills";
import { cameraTurn, ORIGIN_M, toMap, WALL_M, wallTurn } from "@vaim-coach/viewer";
import { poseAt } from "./build-track.js";
import type { ViewerMatchData } from "./service.js";

/** Starts this long before first sight: time to get the crosshair right. */
const LEAD_MS = 2000;
/** Later when I was still this far (cm) from where the fight found me: standing still, the fight must come to me. */
const NEAR_CM = 300;
const MIN_LEAD_MS = 300;
/** The enemy keeps walking this long after the fight, so killing it late still works. */
const TAIL_MS = 1000;

/** A death is replayed from at most this long before it, and at least a second. */
const DEATH_MS = 4000;

export type Fight = Pick<Engagement, "round" | "enemyGuid" | "weapon" | "firstSightMs" | "endMs"> & {
  /** When the enemy surely had me in sight, if not at first sight. */
  foundMs?: number;
  /** A death: the fight in which I had my killer in sight, if there was one. */
  engagementId?: string;
};

/** Every time an enemy killed me, in match order, also when I never saw them. */
export function deathsOf({ match, meSubject, engagements }: ViewerMatchData): Fight[] {
  const out: Fight[] = [];
  let last = -Infinity;
  for (const d of [...match.damage].sort((a, b) => a.time_ms - b.time_ms)) {
    const killer = match.players.find((p) => p.subject === d.damager_subject);
    const round = match.rounds.findLast((r) => r.start_ms <= d.time_ms);
    if (!d.killed || d.victim_subject !== meSubject || !killer || killer.subject === meSubject || !round || d.time_ms - last < 1000) continue;
    last = d.time_ms;
    const endMs = d.time_ms - round.start_ms;
    const seen = engagements.findLast((e) => e.round === round.round && e.firstSightMs <= endMs && e.endMs >= endMs - 1500 && (e.enemyGuid === killer.subject || killer.character_net_guids.includes(Number(e.enemyGuid))));
    const gun = match.shots.filter((s) => s.subject === meSubject && s.time_ms <= d.time_ms && s.weapon_name).at(-1)?.weapon_name ?? null;
    out.push({
      round: round.round,
      enemyGuid: killer.subject,
      weapon: seen?.weapon ?? gun,
      firstSightMs: Math.max(0, Math.min(endMs - 1000, Math.max(endMs - DEATH_MS, seen?.firstSightMs ?? endMs))),
      endMs,
      foundMs: endMs,
      ...(seen ? { engagementId: seen.id } : {}),
    });
  }
  return out;
}

export function momentOf(data: ViewerMatchData, e: Fight, title?: string, now = new Date()): AiDrill | null {
  const { match, meSubject } = data;
  const round = match.rounds.find((r) => r.round === e.round);
  const enemy = match.players.find((p) => p.character_net_guids.includes(Number(e.enemyGuid)) || p.subject === e.enemyGuid);
  const me = match.players.find((p) => p.subject === meSubject);
  if (!round || !enemy || !me || !match.map) return null;
  const sight = round.start_ms + e.firstSightMs;
  const early = Math.max(round.start_ms, sight - LEAD_MS);
  const died = match.damage.find((d) => d.killed && d.victim_subject === enemy.subject && d.time_ms >= sight)?.time_ms ?? Infinity;
  const to = Math.min(round.start_ms + Math.max(e.endMs, e.firstSightMs) + TAIL_MS, died);
  const rowsOf = (guids: number[]) => match.movement.filter((m) => guids.includes(m.character_net_guid) && m.time_ms >= early - 500 && m.time_ms <= to + 500).sort((a, b) => a.time_ms - b.time_ms);
  const floor = (p: Vec3) => {
    const [x, y, z] = toMap(p);
    return { x, y: y - ORIGIN_M, z };
  };
  const mine = rowsOf(me.character_net_guids);
  const found = round.start_ms + (e.foundMs ?? e.firstSightMs);
  const spot = poseAt(mine, found)?.pos;
  const away = spot && mine.findLast((m) => m.time_ms < found && Math.hypot(m.pos_x - spot[0], m.pos_y - spot[1]) > NEAR_CM);
  const from = Math.max(early, Math.min(away?.time_ms ?? early, found - MIN_LEAD_MS));
  const start = poseAt(mine, from);
  if (!start) return null;
  const rows = rowsOf(enemy.character_net_guids);
  const path = [];
  for (let t = from; t <= to; t += 1000 / MOMENT_HZ) {
    const p = poseAt(rows, t);
    if (p) path.push(floor(p.pos));
  }
  // Standing during the fight.
  const zones = (match.zones ?? []).filter((z) => z.start_ms < to && z.end_ms > sight).map((z) => {
    const [x, y, depth] = toMap([z.x, z.y, z.z]);
    return { ...z, at: { x, y, z: depth } };
  });
  const s = Math.floor(e.firstSightMs / 1000);
  return momentDrill({
    map: match.map,
    when: `R${e.round + 1} ${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`,
    ...(title ? { title } : {}),
    me: { at: floor(start.pos), yaw: cameraTurn(start.yaw, 0).y },
    weapon: e.weapon,
    enemy: { agent: enemy.agent, path },
    smokes: zones.filter((z) => z.kind === "smoke").map((z) => z.at),
    walls: zones.filter((z) => z.kind === "wall").map((z) => ({ at: { ...z.at, y: z.at.y + WALL_M.height / 2 }, size: { x: z.size / 100, y: WALL_M.height, z: WALL_M.depth }, turn: wallTurn(z.yaw) })),
    now,
  });
}

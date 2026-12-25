/** A whole match for the 3D player: everyone's movement, own shots, flashes and stuns, and the marked moments. */
import type { AgentRig } from "@vaim-coach/adapter-openvaim/clip-assets";
import type { Clip, CoachConfig } from "@vaim-coach/contracts";
import type { PovMatch } from "@vaim-coach/viewer";
import type { ViewerMatchData } from "./service.js";

/** Rows kept per second: enough for the own flick, plenty for the others. */
const HZ = { me: 128, others: 64 };
const ROW = 6;

export function povMatch(o: {
  data: ViewerMatchData;
  clips: Clip[];
  /** null: no mistake to start at, the player starts at round 1. */
  startClipId: string | null;
  viewer: CoachConfig["viewer"];
  assets: { rig: AgentRig | null; files: Record<string, string> };
}): { match: PovMatch; motion: Buffer } {
  const { match, meSubject, eyeZ, headZ, engagements } = o.data;
  const me = match.players.find((p) => p.subject === meSubject);
  if (!me) throw new Error("me is not in the match");
  const owner = new Map<number, string>();
  for (const p of match.players) for (const g of p.character_net_guids) owner.set(g, p.subject);

  const rows = new Map<string, number[]>();
  const next = new Map<string, number>();
  let lastT = 0;
  for (const m of match.movement) {
    const s = owner.get(m.character_net_guid);
    lastT = Math.max(lastT, m.time_ms);
    if (!s || m.time_ms < (next.get(s) ?? -Infinity)) continue;
    next.set(s, m.time_ms + 1000 / (s === meSubject ? HZ.me : HZ.others) - 0.5);
    let list = rows.get(s);
    if (!list) rows.set(s, (list = []));
    list.push(m.time_ms, m.pos_x, m.pos_y, m.pos_z, m.yaw, m.pitch);
  }
  const ranges: PovMatch["motion"] = [];
  let from = 0;
  for (const [guid, v] of rows) {
    ranges.push({ guid, from, rows: v.length / ROW });
    from += v.length / ROW;
  }
  const block = new Float32Array(from * ROW);
  for (const r of ranges) block.set(rows.get(r.guid) ?? [], r.from * ROW);

  const sorted = [...match.rounds].sort((a, b) => a.start_ms - b.start_ms);
  const rounds = sorted.map((r, i) => ({ round: r.round, start: r.start_ms, end: sorted[i + 1]?.start_ms ?? r.end_ms ?? lastT }));
  const clipOf = new Map(o.clips.map((c) => [c.engagementId, c]));
  const marks: PovMatch["marks"] = engagements.flatMap((e) => {
    const r = rounds.find((x) => x.round === e.round);
    if (!r) return [];
    const c = clipOf.get(e.id);
    return [{
      id: c?.id ?? e.id,
      top: !!c,
      reviewed: c?.status === "reviewed",
      line: c?.line ?? `Fight with ${e.enemyAgent ?? "an enemy"} · ${e.outcome}`,
      enemy: owner.get(Number(e.enemyGuid)) ?? e.enemyGuid,
      enemyAgent: e.enemyAgent,
      from: Math.max(r.start, r.start + e.firstSightMs - o.viewer.loopPreMs),
      sight: r.start + e.firstSightMs,
      to: r.start + Math.max(e.firstSightMs, e.endMs),
    }];
  });
  if (o.startClipId !== null && !marks.some((m) => m.id === o.startClipId)) throw new Error(`clip ${o.startClipId} has no fight in the replay`);

  return {
    match: {
      startId: o.startClipId ?? "",
      me: meSubject,
      players: match.players.filter((p) => rows.has(p.subject)).map((p) => ({ guid: p.subject, agent: p.agent, team: p.subject === meSubject || (me.team !== null && p.team === me.team) ? "ally" as const : "enemy" as const })),
      rounds,
      marks,
      motion: ranges,
      shots: match.shots.filter((s) => s.subject === meSubject).map((s) => ({ t: s.time_ms, weapon: s.weapon_name ?? null })),
      damage: match.damage.flatMap((d) => (d.victim_subject ? [{ t: d.time_ms, from: d.damager_subject, to: d.victim_subject, kill: d.killed }] : [])),
      debuffs: (match.debuffs ?? []).filter((d) => me.character_net_guids.includes(d.character_net_guid)).map((d) => ({ kind: d.kind, from: d.start_ms, to: d.end_ms })),
      // Anything left standing goes when the next round starts.
      zones: (match.zones ?? []).map((z) => ({ kind: z.kind, size: z.size, pos: [z.x, z.y, z.z], yaw: z.yaw, from: z.start_ms, to: Math.min(z.end_ms, rounds.find((r) => z.start_ms < r.end)?.end ?? lastT) })),
      eyeZ,
      headZ,
      files: Object.keys(o.assets.files),
      rig: o.assets.rig,
    },
    motion: Buffer.from(block.buffer),
  };
}

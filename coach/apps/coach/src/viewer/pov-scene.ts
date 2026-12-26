/** A whole match for the 3D player: everyone's movement, own shots, flashes and stuns, and the marked moments. */
import type { AgentRig } from "@vaim-coach/adapter-openvaim/clip-assets";
import type { Clip, CoachConfig, ReplayMode } from "@vaim-coach/contracts";
import type { PovMatch } from "@vaim-coach/viewer";
import { mistakesFor, mistakesOf } from "./mistakes.js";
import type { ViewerMatchData } from "./service.js";

/** Rows kept per second: enough for the own flick, plenty for the others. */
const HZ = { me: 128, others: 64 };
const ROW = 6;

export function povMatch(o: {
  data: ViewerMatchData;
  clips: Clip[];
  /** null: no mistake to start at. The player starts at round 1, or at the first mistake of a mode that steps through them. */
  startClipId: string | null;
  /** Missing: the whole match ("video"). A mode with nothing to step through falls back to it. */
  mode?: ReplayMode;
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
  // Every mistake is on the timeline; the ones this mode steps through are `top`. The other fights are thin bars.
  const all = mistakesOf(o.data, o.clips);
  const asked = mistakesFor(o.mode ?? "video", all);
  const mode = asked.length ? o.mode ?? "video" : "video";
  const stepped = new Set(mode === "video" ? all : asked);
  const mistake = new Map(all.flatMap((m) => (m.engagementId ? [[m.engagementId, m] as const] : [])));
  const fights = [...engagements.map((e) => ({ e, m: mistake.get(e.id) ?? null })), ...all.filter((m) => !m.engagementId).map((m) => ({ e: null, m }))];
  const marks: PovMatch["marks"] = fights.flatMap(({ e, m }) => {
    const f = e ?? m?.fight;
    const r = f && rounds.find((x) => x.round === f.round);
    if (!f || !r) return [];
    // A clip is watched from its own first sight (its text is about that moment); any other death from its last seconds.
    const first = m && !m.clip ? m.fight.firstSightMs : f.firstSightMs;
    const last = Math.max(first, f.endMs, m?.died ? m.fight.endMs : 0);
    const agent = e?.enemyAgent ?? match.players.find((p) => p.subject === f.enemyGuid)?.agent ?? null;
    return [{
      id: m?.id ?? e?.id ?? `fight-${f.round}-${first}`,
      top: !!m && stepped.has(m),
      reviewed: m?.clip?.status === "reviewed",
      clip: !!m?.clip,
      died: !!m?.died,
      debuff: m?.debuff ?? null,
      unseen: !!m?.unseen,
      line: m?.line ?? `Fight with ${agent ?? "an enemy"} · ${e?.outcome ?? "lost"}`,
      enemy: owner.get(Number(f.enemyGuid)) ?? f.enemyGuid,
      enemyAgent: agent,
      from: Math.max(r.start, r.start + first - o.viewer.loopPreMs),
      sight: r.start + first,
      to: r.start + last,
    }];
  }).sort((a, b) => a.sight - b.sight);
  if (o.startClipId !== null && !marks.some((m) => m.id === o.startClipId)) throw new Error(`clip ${o.startClipId} has no fight in the replay`);

  return {
    match: {
      mode,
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

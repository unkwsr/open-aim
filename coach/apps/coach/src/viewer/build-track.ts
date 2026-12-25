/**
 * Replay data → ClipTrack (the only shape the viewer reads). Deterministic.
 *
 * Input is a structural subset of `packages/replay`'s MatchData, so the
 * replay ingest output can be passed straight in. Movement `time_ms` is
 * replay time; everything in a RoundTrack is round-relative.
 */
import {
  ClipTrack,
  type AimRays,
  type Clip,
  type CoachConfig,
  type EngagementTick,
  type Engagement,
  type RoundTrack,
  type TrackEvent,
  type TrackPlayer,
  type TrackSample,
  type Vec3,
} from "@vaim-coach/contracts";

interface XYZ {
  x: number;
  y: number;
  z: number;
}

export interface ViewerMatch {
  match_id: string;
  map: string | null;
  players: { subject: string; character_net_guids: number[]; agent: string | null; team: string | null }[];
  rounds: { round: number; start_ms: number; end_ms: number | null }[];
  movement: { time_ms: number; character_net_guid: number; pos_x: number; pos_y: number; pos_z: number; yaw: number; pitch: number }[];
  damage: { time_ms: number; victim_subject: string | null; damager_subject: string | null; impact: XYZ | null; bone: string | null; killed: boolean }[];
  shots: { time_ms: number; subject: string; count: number; weapon_name?: string | null }[];
  debuffs?: { kind: "blind" | "concuss"; character_net_guid: number; start_ms: number; end_ms: number }[] | undefined;
  zones?: { kind: "smoke" | "wall"; size: number; x: number; y: number; z: number; yaw: number; start_ms: number; end_ms: number }[] | undefined;
}

export interface ClipTrackInput {
  match: ViewerMatch;
  meSubject: string;
  /** Eye / head height above the pawn origin, cm (replay calibration). */
  eyeZ: number;
  headZ: number;
  /** Every engagement of the match (ticks); the clip's own one must be included. */
  engagements: Engagement[];
  /** Every clip of the match (top N). */
  clips: Clip[];
  clip: Clip;
  viewer: CoachConfig["viewer"];
  /** Downsampling rate of positions and rays. 32 Hz keeps a round well under 1 MB. */
  hz?: number;
}

const wrap = (a: number) => {
  const r = ((a % 360) + 360) % 360;
  return r > 180 ? r - 360 : r;
};
const lerp = (a: number, b: number, f: number) => a + (b - a) * f;

type Mv = ViewerMatch["movement"][number];

/** Pose of `rows` (time-sorted) at t, interpolated; null outside or across a gap > 250 ms. */
export function poseAt(rows: Mv[], t: number): { pos: Vec3; yaw: number; pitch: number } | null {
  let lo = 0;
  let hi = rows.length - 1;
  let i = -1;
  while (lo <= hi) {
    const mid = (lo + hi) >> 1;
    if ((rows[mid]?.time_ms ?? Infinity) <= t) {
      i = mid;
      lo = mid + 1;
    } else hi = mid - 1;
  }
  const a = rows[i];
  if (!a) return null;
  const b = rows[i + 1];
  if (!b || b.time_ms - a.time_ms > 250) {
    return t - a.time_ms <= 125 ? { pos: [a.pos_x, a.pos_y, a.pos_z], yaw: a.yaw, pitch: wrap(a.pitch) } : null;
  }
  const f = b.time_ms === a.time_ms ? 0 : (t - a.time_ms) / (b.time_ms - a.time_ms);
  return {
    pos: [lerp(a.pos_x, b.pos_x, f), lerp(a.pos_y, b.pos_y, f), lerp(a.pos_z, b.pos_z, f)],
    yaw: (((a.yaw + wrap(b.yaw - a.yaw) * f) % 360) + 360) % 360,
    pitch: wrap(a.pitch) + wrap(wrap(b.pitch) - wrap(a.pitch)) * f,
  };
}

/** Unit view direction (UE: +X forward, +Y right, yaw grows right; pitch up positive). */
function dirOf(yaw: number, pitch: number): Vec3 {
  const y = (yaw * Math.PI) / 180;
  const p = (pitch * Math.PI) / 180;
  return [Math.cos(p) * Math.cos(y), Math.cos(p) * Math.sin(y), Math.sin(p)];
}

const boneOf = (b: string | null): TrackEvent["bone"] => {
  if (!b) return null;
  const s = b.toLowerCase();
  if (s.includes("head") || s.includes("neck")) return "head";
  if (s.includes("leg") || s.includes("foot") || s.includes("calf") || s.includes("thigh")) return "leg";
  return "body";
};

/**
 * Round track of the clip's round + aim/head rays over the clip's loop.
 * Sample pitch is stored signed (up positive), yaw in [0, 360).
 */
export function buildClipTrack(input: ClipTrackInput): ClipTrack {
  const { match, clip, meSubject } = input;
  const step = 1000 / (input.hz ?? 32);
  const engagement = input.engagements.find((e) => e.id === clip.engagementId);
  if (!engagement) throw new Error(`engagement ${clip.engagementId} of clip ${clip.id} not found`);

  const rounds = [...match.rounds].sort((a, b) => a.start_ms - b.start_ms);
  const ri = rounds.findIndex((r) => r.round === clip.round);
  const round = rounds[ri];
  if (!round) throw new Error(`round ${clip.round} not in match ${match.match_id}`);
  const start = round.start_ms;
  const rows = new Map<string, Mv[]>();
  const owner = new Map<number, string>();
  for (const p of match.players) for (const g of p.character_net_guids) owner.set(g, p.subject);
  let lastT = start;
  const hardEnd = round.end_ms ?? rounds[ri + 1]?.start_ms ?? Infinity;
  for (const m of match.movement) {
    if (m.time_ms < start || m.time_ms >= hardEnd) continue;
    const s = owner.get(m.character_net_guid);
    if (!s) continue;
    let list = rows.get(s);
    if (!list) rows.set(s, (list = []));
    list.push(m);
    lastT = Math.max(lastT, m.time_ms);
  }
  for (const list of rows.values()) list.sort((a, b) => a.time_ms - b.time_ms);
  const end = Number.isFinite(hardEnd) ? hardEnd : lastT;
  const durationMs = Math.max(0, end - start);
  const inRound = (t: number) => t >= start && t < start + durationMs + 1;

  const me = match.players.find((p) => p.subject === meSubject);
  if (!me) throw new Error("me is not in the match");
  const players: TrackPlayer[] = match.players
    .filter((p) => rows.has(p.subject))
    .map((p) => ({
      guid: p.subject,
      agent: p.agent,
      team: p.subject === meSubject || (me.team !== null && p.team === me.team) ? "ally" : "enemy",
      isMe: p.subject === meSubject,
    }));

  const deaths = new Map<string, number>();
  for (const d of match.damage) {
    if (d.killed && d.victim_subject && inRound(d.time_ms) && !deaths.has(d.victim_subject)) deaths.set(d.victim_subject, d.time_ms - start);
  }

  const samples: TrackSample[] = [];
  for (const p of players) {
    const list = rows.get(p.guid) ?? [];
    let next = -Infinity;
    for (const m of list) {
      const t = m.time_ms - start;
      if (t < next) continue;
      next = t + step;
      samples.push({
        t,
        guid: p.guid,
        pos: [m.pos_x, m.pos_y, m.pos_z],
        yaw: ((m.yaw % 360) + 360) % 360,
        pitch: wrap(m.pitch),
        alive: t < (deaths.get(p.guid) ?? Infinity),
      });
    }
  }
  samples.sort((a, b) => a.t - b.t || a.guid.localeCompare(b.guid));

  const events: TrackEvent[] = [];
  for (const s of match.shots) {
    if (inRound(s.time_ms)) events.push({ t: s.time_ms - start, kind: "shot", from: s.subject, to: null, bone: null });
  }
  for (const d of match.damage) {
    if (!inRound(d.time_ms) || !d.damager_subject) continue;
    events.push({ t: d.time_ms - start, kind: d.killed ? "kill" : "damage", from: d.damager_subject, to: d.victim_subject, bone: boneOf(d.bone) });
  }
  events.sort((a, b) => a.t - b.t);

  const clipByEng = new Map(input.clips.map((c) => [c.engagementId, c]));
  const ticks: EngagementTick[] = input.engagements
    .filter((e) => e.round === clip.round)
    .sort((a, b) => a.firstSightMs - b.firstSightMs)
    .map((e) => {
      const c = clipByEng.get(e.id);
      return { engagementId: e.id, clipId: c?.id ?? null, t: e.firstSightMs, endT: Math.max(e.firstSightMs, e.endMs), top: !!c };
    });

  const loop = {
    fromT: Math.max(0, engagement.firstSightMs - input.viewer.loopPreMs),
    toT: Math.min(durationMs, engagement.endMs + input.viewer.loopPostMs),
  };

  const myRows = rows.get(meSubject) ?? [];
  // Engagements name the enemy by pawn NetGUID; tracks are keyed by subject.
  const enemy = owner.get(Number(engagement.enemyGuid)) ?? engagement.enemyGuid;
  const enemyRows = rows.get(enemy) ?? [];
  const myDeath = deaths.get(meSubject) ?? Infinity;
  const enemyDeath = deaths.get(enemy) ?? Infinity;
  const rays: AimRays[] = [];
  for (let t = loop.fromT; t <= loop.toT; t += step) {
    if (t >= myDeath || t >= enemyDeath) break;
    const mp = poseAt(myRows, t + start);
    const ep = poseAt(enemyRows, t + start);
    if (!mp || !ep) continue;
    rays.push({
      t,
      eye: [mp.pos[0], mp.pos[1], mp.pos[2] + input.eyeZ],
      aimDir: dirOf(mp.yaw, mp.pitch),
      enemyHead: [ep.pos[0], ep.pos[1], ep.pos[2] + input.headZ],
    });
  }

  const track: RoundTrack = { matchId: match.match_id, map: match.map, round: clip.round, durationMs, players, samples, events, ticks };
  const summary = {
    id: clip.id,
    round: clip.round,
    t_round: clip.t_round,
    t_replay_ms: clip.t_replay_ms,
    enemy_agent: clip.enemy_agent,
    weapon: clip.weapon,
    dominant: clip.dominant,
    value: clip.value,
    z: clip.z,
    outcome: clip.outcome,
    line: clip.line,
  };
  return ClipTrack.parse({ clip: summary, track, rays, loop });
}

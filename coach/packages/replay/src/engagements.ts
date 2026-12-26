import type { Calibration } from "./calibration.js";
import { isHead } from "./calibration.js";
import type { Engagement, FirstBullet, MetricName, MetricValues, Outcome } from "@vaim-coach/contracts";
import { INTERNAL, type Settings } from "./settings.js";
import { aimError, angleBetween, dist, signedPitch, type AimError } from "./geometry.js";
import type { IdentityResult } from "./identity.js";
import type { DamageEvent, MatchData, RoundInfo, ShotEvent, Vec3 } from "./ingest/types.js";
import { median } from "./stats.js";
import type { Pose, Track } from "./tracks.js";
import { buildVisibility, type Visibility } from "./visibility.js";

/** A detected engagement: the contract row plus what the report needs that the contract does not carry. */
export interface Detected {
  engagement: Engagement;
  enemySubject: string;
  shots: number;
}

type Identity = Extract<IdentityResult, { ok: true }>;

interface Ctx {
  match: MatchData;
  tracks: Map<string, Track>;
  id: Identity;
  cal: Calibration;
  cfg: Settings;
  hHalf: number;
  vHalf: number;
  vis: Visibility;
}

type Ev = { t: number; shot?: ShotEvent; dmg?: DamageEvent };

/**
 * Detect my engagements, v1: view cone, no line of sight)
 * and compute their metrics (§7). Pure and deterministic.
 */
export function detectEngagements(
  match: MatchData,
  tracks: Map<string, Track>,
  id: Identity,
  cal: Calibration,
  cfg: Settings,
  /** Map collision triangles (replay cm) for line of sight; missing = walk grid. */
  walls?: Float32Array | null,
): Detected[] {
  const hHalf = cfg.engagement.viewConeHalfAngleDeg;
  // Vertical half-FOV of a 16:9 view with that horizontal half-FOV.
  const vHalf = (Math.atan(Math.tan((hHalf * Math.PI) / 180) / INTERNAL.aspect) * 180) / Math.PI;
  const deaths = new Map<string, number[]>();
  for (const d of match.damage) {
    if (!d.killed || !d.victim_subject) continue;
    let list = deaths.get(d.victim_subject);
    if (!list) deaths.set(d.victim_subject, (list = []));
    list.push(d.time_ms);
  }
  const eyeAt = (subject: string, t: number) => {
    const p = tracks.get(subject)?.at(t, INTERNAL.maxPoseGapMs);
    return p ? eyeOf(p, cal) : null;
  };
  const vis = buildVisibility({ match, eyeAt, deaths, cfg, walls });
  const ctx: Ctx = { match, tracks, id, cal, cfg, hHalf, vHalf, vis };
  const me = tracks.get(id.me);
  if (!me) return [];

  const rounds = [...match.rounds].sort((a, b) => a.start_ms - b.start_ms);
  const out: Detected[] = [];
  rounds.forEach((round, i) => {
    const roundEnd = round.end_ms ?? rounds[i + 1]?.start_ms ?? Number.POSITIVE_INFINITY;
    const inRound = (t: number) => t >= round.start_ms && t < roundEnd;
    const damage = match.damage.filter((d) => inRound(d.time_ms)).sort((a, b) => a.time_ms - b.time_ms);
    const myShots = match.shots
      .filter((s) => s.subject === id.me && inRound(s.time_ms))
      .sort((a, b) => a.time_ms - b.time_ms);
    const deaths = new Map<string, DamageEvent>();
    for (const d of damage) if (d.killed && d.victim_subject && !deaths.has(d.victim_subject)) deaths.set(d.victim_subject, d);

    const shotTarget = attributeShots(ctx, myShots);

    for (const enemy of [...id.enemies].sort()) {
      const shots = myShots.filter((s) => shotTarget.get(s) === enemy);
      const between = damage.filter(
        (d) =>
          (d.damager_subject === id.me && d.victim_subject === enemy) ||
          (d.damager_subject === enemy && d.victim_subject === id.me),
      );
      let prevEnd = -Infinity;
      for (const chain of eventChains(shots, between, cfg.engagement.quietEndMs)) {
        const e = buildEngagement(ctx, round, chain, enemy, deaths, prevEnd);
        prevEnd = chain[chain.length - 1]?.t ?? prevEnd;
        if (e) out.push(e);
      }
    }
  });
  return out.sort((a, b) => a.engagement.replayMs - b.engagement.replayMs || a.enemySubject.localeCompare(b.enemySubject));
}

function eyeOf(p: Pose, cal: Calibration): Vec3 {
  return { x: p.pos.x, y: p.pos.y, z: p.pos.z + cal.eye_z };
}

function headOf(p: Pose, cal: Calibration): Vec3 {
  // v1: no posture signal in movement.parquet, so the standing offset is used.
  return { x: p.pos.x, y: p.pos.y, z: p.pos.z + cal.head_z_standing };
}

/** Could I see this enemy's head at t? true / false (behind a wall) / null (unknown). */
function seenAt(ctx: Ctx, t: number, enemy: string): boolean | null {
  const ep = ctx.tracks.get(enemy)?.at(t, INTERNAL.maxPoseGapMs);
  return ep ? ctx.vis.seen(t, ctx.id.me, headOf(ep, ctx.cal), enemy) : null;
}

function errAt(ctx: Ctx, t: number, enemy: string): { err: AimError; range: number; me: Pose } | null {
  const mp = ctx.tracks.get(ctx.id.me)?.at(t, INTERNAL.maxPoseGapMs);
  const ep = ctx.tracks.get(enemy)?.at(t, INTERNAL.maxPoseGapMs);
  if (!mp || !ep) return null;
  const eye = eyeOf(mp, ctx.cal);
  const head = headOf(ep, ctx.cal);
  return { err: aimError(eye, mp.yaw, mp.pitch, head), range: dist(eye, head), me: mp };
}

function inCone(ctx: Ctx, e: { err: AimError; range: number } | null): boolean {
  return !!e && Math.abs(e.err.yaw) <= ctx.hHalf && Math.abs(e.err.pitch) <= ctx.vHalf && e.range <= ctx.cfg.engagement.maxRangeCm;
}

/** Each of my shots goes to the not-behind-a-wall enemy closest to the crosshair (within maxShotErrDeg), or nobody. */
function attributeShots(ctx: Ctx, shots: ShotEvent[]): Map<ShotEvent, string> {
  const out = new Map<ShotEvent, string>();
  for (const s of shots) {
    let best: { enemy: string; angle: number } | null = null;
    for (const enemy of ctx.id.enemies) {
      const e = errAt(ctx, s.time_ms, enemy);
      if (!e || !inCone(ctx, e) || e.err.total > INTERNAL.maxShotErrDeg || seenAt(ctx, s.time_ms, enemy) === false) continue;
      if (!best || e.err.total < best.angle) best = { enemy, angle: e.err.total };
    }
    if (best) out.set(s, best.enemy);
  }
  return out;
}

/**
 * Split the shots and damage between me and one enemy into chains: a new
 * chain starts after `quietMs` without events, and a kill ends a chain.
 * Every chain is one engagement, so every kill I make or take has one.
 */
function eventChains(shots: ShotEvent[], between: DamageEvent[], quietMs: number): Ev[][] {
  const events: Ev[] = [
    ...shots.map((shot): Ev => ({ t: shot.time_ms, shot })),
    ...between.map((dmg): Ev => ({ t: dmg.time_ms, dmg })),
  ].sort((a, b) => a.t - b.t || Number(a.dmg?.killed ?? false) - Number(b.dmg?.killed ?? false));
  const chains: Ev[][] = [];
  let cur: Ev[] = [];
  for (const ev of events) {
    const prev = cur[cur.length - 1];
    if (prev && ev.t - prev.t > quietMs) {
      chains.push(cur);
      cur = [];
    }
    cur.push(ev);
    if (ev.dmg?.killed) {
      chains.push(cur);
      cur = [];
    }
  }
  if (cur.length) chains.push(cur);
  return chains;
}

/**
 * First sight without line of sight, v1).
 *
 * Cone entry is useless here: enemies enter the wide view cone through walls,
 * so the error there is just the cone edge. Instead walk back from the first
 * event while I was reacting to this enemy: either my view was turning
 * (a flick, overshoot included) or the enemy was already near my crosshair
 * (a held angle). The earliest such sample is the reaction onset; the error
 * there is where my crosshair sat when the fight started. Capped at
 * confirmWindowMs before the first event, and never inside the previous fight
 * with this enemy (`after`): two fights cannot share a first sight.
 */
interface Onset {
  /** Reaction onset: first sight. */
  t: number;
  /**
   * When the onset came from the held-angle rule (enemy near the crosshair,
   * view not turning), the end of that held stretch. The walk-back stops where
   * the enemy crosses the near-crosshair line, so the error at the onset is
   * that threshold by construction; placement is the median over the stretch.
   */
  heldUntil: number | null;
}

function reactionOnset(ctx: Ctx, enemy: string, firstEvent: number, after: number): Onset {
  const me = ctx.tracks.get(ctx.id.me);
  if (!me) return { t: firstEvent, heldUntil: null };
  const floor = firstEvent - ctx.cfg.engagement.confirmWindowMs;
  const times = me.timesBetween(floor, firstEvent).filter((t) => t > after);
  if (times[times.length - 1] !== firstEvent) times.push(firstEvent);
  let onset = firstEvent;
  // End of the held (near, not turning) run that currently reaches back to `onset`.
  let heldUntil: number | null = null;
  for (let i = times.length - 1; i > 0; i--) {
    const t1 = times[i] ?? firstEvent;
    const t0 = times[i - 1] ?? firstEvent;
    const p0 = me.at(t0, INTERNAL.maxPoseGapMs);
    const p1 = me.at(t1, INTERNAL.maxPoseGapMs);
    const e0 = errAt(ctx, t0, enemy);
    if (!p0 || !p1 || !e0) break;
    // Behind a wall: they were not in sight yet, so the reaction cannot have started.
    if (seenAt(ctx, t0, enemy) === false) break;
    const speed = (angleBetween(p0.yaw, signedPitch(p0.pitch), p1.yaw, signedPitch(p1.pitch)) / Math.max(1, t1 - t0)) * 1000;
    const turning = speed >= INTERNAL.flickSpeedDegS;
    const near = e0.err.total <= INTERNAL.nearCrosshairDeg;
    if (!turning && !near) break;
    if (turning) heldUntil = null;
    else if (heldUntil === null) heldUntil = t1;
    onset = t0;
  }
  // No step taken at all: the enemy was near the crosshair at the first event only.
  if (onset === firstEvent) heldUntil = firstEvent;
  return { t: onset, heldUntil };
}

/** Crosshair error at first sight: at the onset after a turn, median over the held stretch otherwise. */
function sightError(ctx: Ctx, enemy: string, onset: Onset): { err: AimError; range: number } | null {
  const at = errAt(ctx, onset.t, enemy);
  if (!at || onset.heldUntil === null) return at;
  const times = ctx.tracks.get(ctx.id.me)?.timesBetween(onset.t, onset.heldUntil) ?? [];
  if (times[times.length - 1] !== onset.heldUntil) times.push(onset.heldUntil);
  const errs = times.flatMap((t) => {
    const e = errAt(ctx, t, enemy);
    return e ? [e.err] : [];
  });
  const yaw = median(errs.map((e) => e.yaw));
  const pitch = median(errs.map((e) => e.pitch));
  const total = median(errs.map((e) => e.total));
  if (yaw === null || pitch === null || total === null) return at;
  return { err: { yaw, pitch, total }, range: at.range };
}

function buildEngagement(
  ctx: Ctx,
  round: RoundInfo,
  inEng: Ev[],
  enemy: string,
  deaths: Map<string, DamageEvent>,
  /** Last event of the previous fight with this enemy this round. */
  prevEnd: number,
): Detected | null {
  const { cfg, id } = ctx;
  const me = id.me;
  const first = inEng[0];
  const lastEv = inEng[inEng.length - 1];
  if (!first || !lastEv) return null;
  const killed = lastEv.dmg?.killed === true;
  const end = killed ? lastEv.t : lastEv.t + cfg.engagement.quietEndMs;

  const engShots = inEng.flatMap((e) => (e.shot ? [e.shot] : []));
  const myDmg = inEng.flatMap((e) => (e.dmg?.damager_subject === me ? [e.dmg] : []));
  const killEv = inEng.find((e) => e.dmg?.killed)?.dmg;

  const myActs = inEng.some((e) => e.shot || e.dmg?.damager_subject === me);
  const onset = reactionOnset(ctx, enemy, first.t, prevEnd);
  const start = onset.t;
  const sight = sightError(ctx, enemy, onset);
  // Shot in the back without ever facing them, or through a wall: not an aim duel.
  if (!myActs && !(sight && inCone(ctx, sight) && seenAt(ctx, first.t, enemy) !== false)) return null;
  const firstShot = engShots[0] ?? null;
  const firstDmg = myDmg[0] ?? null;

  // Overshoot: did yaw_err cross zero by more than the threshold before the first shot?
  let overshootDeg: number | null = null;
  if (firstShot && sight) {
    const s0 = Math.sign(sight.err.yaw);
    let worst = 0;
    const times = (ctx.tracks.get(me)?.timesBetween(start, firstShot.time_ms) ?? []);
    times.push(firstShot.time_ms);
    for (const t of times) {
      const e = errAt(ctx, t, enemy);
      if (e && s0 !== 0) worst = Math.max(worst, -s0 * e.err.yaw);
    }
    overshootDeg = worst > cfg.thresholds.overshootDeg ? worst : 0;
  }

  let moving: number | null = null;
  if (engShots.length) {
    let total = 0;
    let mov = 0;
    for (const s of engShots) {
      const p = ctx.tracks.get(me)?.at(s.time_ms, INTERNAL.maxPoseGapMs);
      total += s.count;
      if (p && p.hspeed > cfg.thresholds.movingSpeedShare * cfg.thresholds.runSpeedCmS) mov += s.count;
    }
    moving = total ? mov / total : null;
  }

  // No shot fired counts as "miss" (the contract has no null here).
  let firstBullet: FirstBullet = "miss";
  if (firstShot) {
    const next = engShots[1]?.time_ms ?? Number.POSITIVE_INFINITY;
    const hit = myDmg.find(
      (d) =>
        d.time_ms >= firstShot.time_ms - INTERNAL.shotHitLeadMs &&
        d.time_ms <= Math.min(firstShot.time_ms + INTERNAL.shotHitWindowMs, next),
    );
    if (hit) firstBullet = boneClass(hit.bone);
  }

  let outcome: Outcome = "disengaged";
  if (killEv?.victim_subject === enemy && killEv.damager_subject === me) outcome = "won";
  else if (killEv?.victim_subject === me && killEv.damager_subject === enemy) {
    outcome = "lost";
    const ed = deaths.get(enemy);
    if (ed && id.teammates.has(ed.damager_subject ?? "") && ed.time_ms >= killEv.time_ms && ed.time_ms - killEv.time_ms <= cfg.engagement.tradeWindowMs)
      outcome = "traded";
  }

  const firstShotAim = firstShot ? errAt(ctx, firstShot.time_ms, enemy) : null;
  const aim = aimWindow(ctx, enemy, start, firstShot?.time_ms ?? Math.max(end, start), Math.max(end, start));
  // Leetify: time-to-damage of a second or more is not a duel reaction, so it is not measured.
  const ttd = firstDmg ? firstDmg.time_ms - start : null;
  const metrics: MetricValues = {
    xhair_yaw_err: sight ? round2(sight.err.yaw) : null,
    xhair_pitch_err: sight ? round2(sight.err.pitch) : null,
    flick_err: firstShotAim ? round2(firstShotAim.err.total) : null,
    overshoot: overshootDeg === null ? null : round2(overshootDeg),
    t_first_shot: firstShot ? firstShot.time_ms - start : null,
    t_first_dmg: ttd !== null && ttd < cfg.thresholds.ttdMaxMs ? ttd : null,
    moving_shot_share: moving === null ? null : round2(moving),
    off_head_share: aim.offHead === null ? null : round2(aim.offHead),
    settle_ms: aim.settleMs,
  };
  // Flashed or concussed going into the fight: the aim says nothing about skill, so nothing is measured.
  if (impaired(ctx, start, firstShot?.time_ms ?? Math.max(end, start))) for (const k of Object.keys(metrics) as MetricName[]) metrics[k] = null;
  const enemyInfo = ctx.match.players.find((p) => p.subject === enemy);
  const rel = (t: number) => Math.max(0, t - round.start_ms);
  const engagement: Engagement = {
    id: `${ctx.match.match_id}:r${round.round}:${Math.round(start)}:${enemy.slice(0, 8)}`,
    matchId: ctx.match.match_id,
    round: round.round,
    enemyGuid: String(enemyInfo?.character_net_guids.at(-1) ?? enemy),
    enemyAgent: enemyInfo?.agent ?? null,
    weapon: firstShot?.weapon_name ?? firstDmg?.weapon_name ?? null,
    firstSightMs: rel(start),
    firstShotMs: firstShot ? rel(firstShot.time_ms) : null,
    firstDmgMs: firstDmg ? rel(firstDmg.time_ms) : null,
    endMs: rel(Math.max(end, start)),
    replayMs: start,
    metrics,
    firstBullet,
    outcome,
  };
  return { engagement, enemySubject: enemy, shots: engShots.reduce((a, s) => a + s.count, 0) };
}

/** Was I blinded or concussed (plus a moment to recover) anywhere in [from, to]? */
function impaired(ctx: Ctx, from: number, to: number): boolean {
  const mine = ctx.match.players.find((p) => p.subject === ctx.id.me)?.character_net_guids ?? [];
  return (ctx.match.debuffs ?? []).some((d) => mine.includes(d.character_net_guid) && d.start_ms <= to && d.end_ms + INTERNAL.debuffRecoverMs >= from);
}

/**
 * Head level over first sight → first shot (or the end when I never fired)
 * and settle time over first sight → end, on my own movement samples,
 * skipping moments the enemy was behind a wall.
 *  - offHead: share of samples with |pitch error| > headLevelDeg (OP.GG's
 *    "head-level aim", inverted so that bigger is worse like every metric).
 *  - settleMs: ms until the crosshair is within settleDeg of the head and the
 *    view has stopped turning (OP.GG's "aim settle time"); null if never.
 */
function aimWindow(
  ctx: Ctx,
  enemy: string,
  from: number,
  shotAt: number,
  to: number,
): { offHead: number | null; settleMs: number | null } {
  const me = ctx.tracks.get(ctx.id.me);
  if (!me) return { offHead: null, settleMs: null };
  const { headLevelDeg, settleDeg } = ctx.cfg.thresholds;
  const times = me.timesBetween(from, to);
  if (times[0] !== from) times.unshift(from);
  if (times[times.length - 1] !== to) times.push(to);
  let total = 0;
  let off = 0;
  let settleMs: number | null = null;
  let prev: Pose | null = null;
  let prevT = from;
  for (const t of times) {
    const p = me.at(t, INTERNAL.maxPoseGapMs);
    const e = errAt(ctx, t, enemy);
    if (p && e && seenAt(ctx, t, enemy) !== false) {
      if (t <= shotAt) {
        total++;
        if (Math.abs(e.err.pitch) > headLevelDeg) off++;
      }
      const speed = prev && t > prevT
        ? (angleBetween(prev.yaw, signedPitch(prev.pitch), p.yaw, signedPitch(p.pitch)) / (t - prevT)) * 1000
        : 0;
      if (settleMs === null && e.err.total <= settleDeg && speed < INTERNAL.flickSpeedDegS) settleMs = Math.round(t - from);
    }
    prev = p;
    prevT = t;
  }
  return { offHead: total >= INTERNAL.minAimSamples ? off / total : null, settleMs };
}

export function boneClass(bone: string | null): FirstBullet {
  if (isHead(bone)) return "head";
  if (bone && /leg|foot|calf|thigh|knee/i.test(bone)) return "leg";
  return "body";
}

function round2(v: number): number {
  return Math.round(v * 100) / 100;
}

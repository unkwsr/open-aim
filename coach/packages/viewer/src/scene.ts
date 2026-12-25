import { METRIC_UNITS, type ClipTrack, type MetricName, type MinimapTransform, type TrackEvent } from "@vaim-coach/contracts";
import type { TrackIndex} from "./interp.js";
import { rayError } from "./interp.js";
import { add, dist, viewDir, worldToMap, type MapPoint } from "./minimap.js";

export interface SceneOptions {
  /** CoachConfig.engagement.viewConeHalfAngleDeg */
  coneHalfAngleDeg: number;
  /** Cone length in world cm. */
  coneLengthCm?: number;
  /** How long a shot/kill marker stays visible, ms. */
  eventFadeMs?: number;
}

export interface SceneDot extends MapPoint {
  guid: string;
  agent: string | null;
  team: "ally" | "enemy";
  isMe: boolean;
  alive: boolean;
  /** true for the enemy of the current clip */
  target: boolean;
}

export interface SceneTick {
  t: number;
  endT: number;
  top: boolean;
  /** the tick of the clip being shown */
  current: boolean;
  clipId: string | null;
}

export interface Scene {
  t: number;
  dots: SceneDot[];
  /** View cone of "me" as a polygon (apex first). */
  cone: MapPoint[] | null;
  /** Where I aimed vs where the enemy head was (both start at my eye). */
  rays: { eye: MapPoint; aim: MapPoint; head: MapPoint; yawErr: number; pitchErr: number } | null;
  events: (MapPoint & { kind: TrackEvent["kind"]; age: number })[];
  timeline: { durationMs: number; playhead: number; loop: { fromT: number; toT: number }; ticks: SceneTick[] };
  /** "R7 1:23 · replay 12:34.5" */
  stamp: string;
  /** VALORANT replay time at t, ms (for jumping in the game's own replay viewer). */
  replayT: number;
  line: string;
}

/** m:ss for round time, m:ss.d for replay time. */
export function fmtTime(ms: number, decimals = 0): string {
  const s = Math.max(0, ms) / 1000;
  const m = Math.floor(s / 60);
  const rest = s - m * 60;
  const sec = decimals > 0 ? rest.toFixed(decimals).padStart(3 + decimals, "0") : String(Math.floor(rest)).padStart(2, "0");
  return `${m}:${sec}`;
}

/** Pure: everything the renderer draws at time t. */
export function buildScene(ct: ClipTrack, index: TrackIndex, t: number, map: MinimapTransform, opts: SceneOptions): Scene {
  const { track, clip } = ct;
  const engagementTick = track.ticks.find((k) => k.clipId === clip.id) ?? null;
  const rays = index.raysAt(t);

  let cone: MapPoint[] | null = null;
  const dots: SceneDot[] = [];
  let targetGuid: string | null = null;
  for (const p of track.players) {
    const pose = index.poseAt(p.guid, t);
    if (!pose) continue;
    const pt = worldToMap(map, pose.pos);
    dots.push({ ...pt, guid: p.guid, agent: p.agent, team: p.team, isMe: p.isMe, alive: pose.alive, target: false });
    if (p.isMe && pose.alive) {
      const len = opts.coneLengthCm ?? 2500;
      const steps = 12;
      cone = [pt];
      for (let i = 0; i <= steps; i++) {
        const a = pose.yaw - opts.coneHalfAngleDeg + (2 * opts.coneHalfAngleDeg * i) / steps;
        cone.push(worldToMap(map, add(pose.pos, viewDir(a), len)));
      }
    }
  }

  // The clip's enemy: the player nearest to the head ray's end point.
  if (rays) {
    let best = Infinity;
    for (const p of track.players) {
      if (p.isMe || p.team !== "enemy") continue;
      const pose = index.poseAt(p.guid, t);
      if (!pose) continue;
      const d = Math.hypot(pose.pos[0] - rays.enemyHead[0], pose.pos[1] - rays.enemyHead[1]);
      if (d < best) {
        best = d;
        targetGuid = p.guid;
      }
    }
    for (const d of dots) d.target = d.guid === targetGuid;
  }

  let rayScene: Scene["rays"] = null;
  if (rays) {
    const len = dist(rays.eye, rays.enemyHead);
    const err = rayError(rays);
    rayScene = {
      eye: worldToMap(map, rays.eye),
      aim: worldToMap(map, add(rays.eye, rays.aimDir, len)),
      head: worldToMap(map, rays.enemyHead),
      yawErr: err.yaw,
      pitchErr: err.pitch,
    };
  }

  const fade = opts.eventFadeMs ?? 400;
  const events: Scene["events"] = [];
  for (const e of track.events) {
    if (e.t > t || t - e.t > fade) continue;
    const who = e.kind === "shot" ? e.from : (e.to ?? e.from);
    const pose = index.poseAt(who, e.t);
    if (!pose) continue;
    events.push({ ...worldToMap(map, pose.pos), kind: e.kind, age: t - e.t });
  }

  const offset = Math.max(0, clip.t_replay_ms - (engagementTick?.t ?? 0));
  return {
    t,
    dots,
    cone,
    rays: rayScene,
    events,
    timeline: {
      durationMs: track.durationMs,
      playhead: t,
      loop: ct.loop,
      ticks: track.ticks.map((k) => ({ t: k.t, endT: k.endT, top: k.top, current: k.clipId === clip.id, clipId: k.clipId })),
    },
    stamp: `R${clip.round + 1} ${fmtTime(t)} · replay ${fmtTime(t + offset, 1)}`,
    replayT: t + offset,
    line: clip.line,
  };
}

/** "12° left · 3° low" from the signed errors (§6 signs). */
export function errorText(yawErr: number, pitchErr: number): string {
  const h = `${Math.abs(yawErr).toFixed(0)}° ${yawErr > 0 ? "left" : "right"}`;
  const v = `${Math.abs(pitchErr).toFixed(0)}° ${pitchErr > 0 ? "low" : "high"}`;
  return `${h} · ${v}`;
}

/** My shots, damage dealt/taken and kills, for the timeline markers (everything when "me" is unknown). */
export function timelineEvents(track: ClipTrack["track"]): TrackEvent[] {
  const me = track.players.find((p) => p.isMe)?.guid;
  return me ? track.events.filter((e) => e.from === me || e.to === me) : [...track.events];
}

const METRIC_LABELS: Record<MetricName, string> = {
  xhair_yaw_err: "Crosshair yaw error",
  xhair_pitch_err: "Crosshair pitch error",
  flick_err: "Flick error",
  overshoot: "Overshoot",
  t_first_shot: "Time to first shot",
  t_first_dmg: "Time to damage",
  moving_shot_share: "Moving shots",
  off_head_share: "Off head level",
  settle_ms: "Settle time",
};

export interface MetricReadout {
  label: string;
  /** Big number, already formatted ("12.4", "412", "64"). */
  value: string;
  /** "°", "ms", "%". */
  unit: string;
  /** "+2.1σ" vs the player's baseline. */
  z: string;
}

/** Rail readout for a clip's dominant metric (deterministic, template only). */
export function metricReadout(metric: MetricName, value: number, z: number): MetricReadout {
  const unit = METRIC_UNITS[metric];
  const v = Math.abs(value);
  const text = unit === "deg" ? v.toFixed(v < 10 ? 1 : 0) : unit === "ms" ? Math.round(v).toString() : Math.round(v * 100).toString();
  const sign = z >= 0 ? "+" : "−";
  return { label: METRIC_LABELS[metric], value: text, unit: unit === "deg" ? "°" : unit === "ms" ? "ms" : "%", z: `${sign}${Math.abs(z).toFixed(1)}σ` };
}

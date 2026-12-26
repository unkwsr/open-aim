// Generated arena drills, one per weakness.
//
// Layout convention (same as openVaim's starter drill): the player stands at (0, 0, 10) with yaw 0
// and looks toward −z; +x is to the player's right; the floor is y = 0. Every field used below
// appears in openVaim's own scenarios at 26b770e, with the values its Studio compiles to.
//
// All templates are pure: the same params and `now` give the same bytes.
import { z } from "zod";
import type { AiDrill, DrillTemplate } from "@vaim-coach/contracts";
import { ARENA_ENV, buildScenario, type Actor, type Behavior, type Block, type Dispatcher, type Spawner, type Vec3 } from "./scenario.js";

// ---------------------------------------------------------------- params (MCP create_drill(template, params))
export const TemplateParams = z
  .object({
    /** 0 = mild, 1 = severe. Derived from the weakness z-score by `severityFromZ`. */
    severity: z.number().min(0).max(1).default(0.5),
    /** Mean signed yaw error, deg. > 0 = crosshair sat LEFT of the target (§6). */
    yawBiasDeg: z.number().min(-90).max(90).default(0),
    /** Mean signed pitch error, deg. > 0 = crosshair sat LOW (§6). */
    pitchBiasDeg: z.number().min(-90).max(90).default(0),
    /** Round length override, seconds. */
    durationS: z.number().int().min(30).max(300).optional(),
    /** pre_aim_map: VALORANT map name to pick a pre-aim drill for. Ignored by the generators. */
    map: z.string().max(40).optional(),
    // Targeting (get_aim_profile fills these from the measured data). All optional: unset = the drill as before.
    /** Flick drills: the screen direction your weak flicks go. Targets sit on that side of a centre reset dot. */
    flickDir: z.enum(["left", "right", "up", "down", "mixed"]).optional(),
    /** Flick drills: flick size band, degrees from the reset dot (swapped if given the wrong way round). */
    flickMinDeg: z.number().min(1).max(60).optional(),
    flickMaxDeg: z.number().min(2).max(90).optional(),
    /** Target distance, metres (flick panel, tracking lane, hold pillars). */
    distanceM: z.number().min(3).max(40).optional(),
    /** Tracking: bot strafe speed, m/s (5.4 = running with a rifle). */
    targetSpeed: z.number().min(1).max(8).optional(),
    /** Tracking: how often the bot changes direction (openVaim's tracking settings: smooth / stop-go / erratic). */
    strafeChanges: z.enum(["smooth", "stopgo", "erratic"]).optional(),
    /** Bot drills: only headshots count (openVaim rules.headshotOnly). */
    headOnly: z.boolean().optional(),
  })
  .strict();
export type TemplateParams = z.input<typeof TemplateParams>;
type P = z.output<typeof TemplateParams>;

/** z 1 → 0, z 4 → 1, clamped. */
export const severityFromZ = (zScore: number): number => round2(Math.min(1, Math.max(0, (zScore - 1) / 3)));

// ---------------------------------------------------------------- small helpers
const round2 = (n: number) => Math.round(n * 100) / 100;
const lerp = (a: number, b: number, t: number) => round2(a + (b - a) * t);
const v = (x: number, y: number, zz: number): Vec3 => ({ x: round2(x), y: round2(y), z: round2(zz) });
const clamp = (n: number, lo: number, hi: number) => Math.min(hi, Math.max(lo, n));
const rad = (deg: number) => (deg * Math.PI) / 180;
/** Eye height of the player in openVaim's arena (map_samples eye_height). */
const EYE = 1.6;
/** rules.headshotOnly when asked for (bot drills). */
const heads = (p: P) => (p.headOnly ? { headshotOnly: true as const } : {});

const PLAYER = { position: v(0, 0, 10), yaw: 0 };
const RED = "#ff4655";

function floor(): Block {
  return { id: "ground", shape: "plane", position: v(0, 0, 0), rotationY: 0, size: v(100, 0.4, 100), color: "#cfd2d4", collidable: true };
}
function box(id: string, at: Vec3, size: Vec3, color = "#26303b"): Block {
  return { id, shape: "box", position: at, rotationY: 0, size, color, collidable: true };
}

// openVaim Studio enemy ranks (studio/drill.js RANKS): reaction window, aim error, heads.
const RANKS = [
  { id: "silver", reaction: [0.6, 0.75], error: 5.5, heads: false },
  { id: "gold", reaction: [0.5, 0.62], error: 4.5, heads: false },
  { id: "platinum", reaction: [0.42, 0.52], error: 3.5, heads: true },
  { id: "diamond", reaction: [0.34, 0.44], error: 2.8, heads: true },
] as const;
function shooter(severity: number): Behavior {
  // Worse weakness → a little more pressure, capped at Diamond so it stays trainable.
  const r = RANKS[Math.min(RANKS.length - 1, Math.round(severity * (RANKS.length - 1)))] ?? RANKS[0];
  return {
    kind: "shooter",
    difficulty: r.heads ? "hard" : "easy",
    reaction: [...r.reaction],
    cadence: "weapon",
    aimErrorDeg: r.error,
    maxRangeM: 80,
    engage: "stop",
    resumeDelay: [0.4, 0.8],
  };
}
const reSpawn = (lo: number, hi: number): Behavior => ({ kind: "respawn", delay: [lo, hi], mode: "reSpawner" });

function sphereTarget(id: string, name: string, radius: number): Actor {
  return {
    id,
    name,
    body: { shape: "sphere", headSize: radius, radius },
    color: RED,
    behaviors: [reSpawn(0.05, 0.15)],
    hitSlow: true,
  };
}
function bot(id: string, name: string, behaviors: Behavior[], look?: string): Actor {
  return {
    id,
    name,
    body: { shape: "humanoid", headSize: 1, bodyWidth: 0.44, bodyHeight: 0, weapon: "vandal", ...(look ? { look } : {}) },
    color: RED,
    behaviors,
    health: 150,
  };
}

/** Bias text for descriptions: "you sat 3.1° left and 1.2° low". */
function biasText(p: P): string {
  const parts: string[] = [];
  if (Math.abs(p.yawBiasDeg) >= 1) parts.push(`${Math.abs(p.yawBiasDeg).toFixed(1)}° ${p.yawBiasDeg > 0 ? "left" : "right"}`);
  if (Math.abs(p.pitchBiasDeg) >= 1) parts.push(`${Math.abs(p.pitchBiasDeg).toFixed(1)}° ${p.pitchBiasDeg > 0 ? "low" : "high"}`);
  return parts.length ? ` In your games you sat ${parts.join(" and ")} on average.` : "";
}

// ---------------------------------------------------------------- templates
type Template = (p: P, now: Date) => AiDrill;

/**
 * Flick target layout shared by calibration_flicks and micro_flick.
 * - No targeting params: the classic panel (`base`), exactly as before.
 * - flickDir left/right/up/down: a big reset dot straight ahead plus one target at a time in a band on that side,
 *   flickMinDeg..flickMaxDeg from the dot. Kill the dot, flick out, kill, come back: every measured flick goes the
 *   weak way at the weak size.
 * - mixed (or no direction) with a size band / distance: the panel, sized so flicks land in the band.
 */
interface FlickBase { w: number; h: number; backdrop: number; maxAlive: number; gapPrev: number; radius: number; name: string; panel: string }
interface FlickLayout { blocks: Block[]; spawners: Spawner[]; actors: Actor[]; text: string }
const DIR_WORD = { left: "left", right: "right", up: "up", down: "down" } as const;

function flickLayout(p: P, base: FlickBase): FlickLayout {
  const D = p.distanceM ?? 10;
  const zPlane = round2(10 - D);
  const lo0 = p.flickMinDeg, hi0 = p.flickMaxDeg;
  const band = lo0 !== undefined || hi0 !== undefined
    ? (() => {
        const a = lo0 ?? Math.max(1, (hi0 ?? 10) / 3), b = hi0 ?? Math.min(90, (lo0 ?? 5) * 3);
        const lo = Math.min(a, b), hi = Math.max(a, b);
        return { lo, hi: Math.max(hi, lo + 1) };
      })()
    : null;
  const dir = p.flickDir && p.flickDir !== "mixed" ? p.flickDir : null;
  const target = sphereTarget("actor-1", base.name, base.radius);
  const at = (d: number) => (d === 10 ? "" : ` ${d} m away`);

  if (!dir) {
    if (!band && p.distanceM === undefined) {
      return {
        blocks: [floor(), box("backdrop", v(0, 2.5, -1.5), v(base.backdrop, 5, 0.4))],
        spawners: [panel("spawner-1", base.panel, v(0, 1.6, 0), v(base.w, base.h, 0), base.maxAlive, base.gapPrev)],
        actors: [target],
        text: "",
      };
    }
    // Panel sized to the band: half-width at the far end of it, flicks at least the near end apart.
    const scale = D / 10;
    const half = band ? Math.min(40, D * Math.tan(rad(Math.min(band.hi, 70)))) : (base.w / 2) * scale;
    const w = round2(Math.max(0.5, 2 * half)), hgt = round2(clamp(band ? half : (base.h / 2) * scale, 0.5, 2 * EYE - 0.6));
    return {
      blocks: [floor(), box("backdrop", v(0, 2.5 + Math.max(0, hgt / 2 - 2.5), zPlane - 1.5), v(Math.min(100, w + 4), Math.max(5, hgt + 2), 0.4))],
      spawners: [panel("spawner-1", "Panel", v(0, EYE, zPlane), v(w, hgt, 0), base.maxAlive, band ? clamp(band.lo, 2, 60) : base.gapPrev)],
      actors: [target],
      text: band ? ` Flicks of ${Math.round(band.lo)}-${Math.round(band.hi)}°${at(D)}.` : ` Targets${at(D)}.`,
    };
  }

  // Directional: reset dot + band on the weak side.
  const b = band ?? { lo: 4, hi: 12 };
  const horiz = dir === "left" || dir === "right";
  const hi = Math.min(b.hi, horiz ? 70 : 35), lo = Math.min(b.lo, hi - 1);
  const reset = sphereTarget("actor-2", "Reset dot", round2(Math.max(0.25, base.radius * 1.6)));
  reset.color = "#3ec7ff";
  let dot: Vec3, pos: Vec3, size: Vec3;
  if (horiz) {
    const s = dir === "left" ? -1 : 1;
    const near = D * Math.tan(rad(lo)), far = D * Math.tan(rad(hi));
    dot = v(0, EYE, zPlane);
    pos = v((s * (near + far)) / 2, EYE, zPlane);
    size = v(Math.max(0.2, far - near), 0.6, 0);
  } else {
    // Elevations (deg) of the reset dot and band ends; keep the whole band above the floor (y >= 0.3).
    const floorEl = (Math.atan((0.3 - EYE) / D) * 180) / Math.PI;
    const e0 = dir === "down" ? Math.min(40, Math.max(0, floorEl + hi + 0.5)) : Math.max(-10, Math.min(0, 45 - hi));
    const s = dir === "down" ? -1 : 1;
    const yAt = (el: number) => EYE + D * Math.tan(rad(el));
    const yNear = yAt(e0 + s * lo), yFar = yAt(e0 + s * hi);
    dot = v(0, yAt(e0), zPlane);
    pos = v(0, (yNear + yFar) / 2, zPlane);
    size = v(0.6, Math.max(0.2, Math.abs(yFar - yNear)), 0);
  }
  const top = Math.max(dot.y, pos.y + size.y / 2) + 1;
  const wide = Math.max(Math.abs(pos.x) + size.x / 2, 1) * 2 + 4;
  return {
    blocks: [floor(), box("backdrop", v(0, round2(top / 2), zPlane - 1.5), v(Math.min(100, wide), round2(Math.max(5, top)), 0.4))],
    spawners: [
      panel("spawner-1", "Weak side", pos, size, 1, clamp(Math.min(lo, 3), 1, 60)),
      { ...panel("spawner-2", "Reset", dot, v(0, 0, 0), 1, 0), spawnDelay: [0.05, 0.1] },
    ],
    actors: [target, reset],
    text: ` Shoot the blue dot in the middle, then flick ${DIR_WORD[dir]} ${Math.round(lo)}-${Math.round(hi)}° to the red target${at(D)}; that's the flick you miss.`,
  };
}
function panel(id: string, name: string, position: Vec3, size: Vec3, maxAlive: number, gapPrev: number): Spawner {
  return {
    id, name, kind: "area", actorTemplateId: id === "spawner-2" ? "actor-2" : "actor-1",
    position, size, rotationY: 0, faceTarget: true,
    maxAlive, spawnDelay: [0.05, 0.2], minAngularGap: 2, ...(gapPrev > 0 ? { minAngularGapFromPrevious: round2(gapPrev) } : {}),
  };
}

/** Warm-up: wide flicks to medium targets, one at a time. */
const calibrationFlicks: Template = (p, now) => {
  const L = flickLayout(p, { w: 8, h: 2.6, backdrop: 12, maxAlive: 1, gapPrev: 12, radius: 0.2, name: "Target", panel: "Panel" });
  return buildScenario({
    title: "Calibration flicks",
    description: `Warm-up: one medium target at a time anywhere in a wide panel 10 m away. Flick, click, reset. Get your mouse feel before ranked.${L.text}`,
    type: "basic",
    now,
    doc: () => ({
      environment: { ...ARENA_ENV },
      blocks: L.blocks,
      playerSpawn: PLAYER,
      spawners: L.spawners,
      actors: L.actors,
      rules: { duration: p.durationS ?? 45, scoring: "clicking", weapon: "vandal", playerMovable: false, fireMode: "hold" },
    }),
  });
};

/** Overshoot / flick error: small targets packed close, so every flick is short and must stop dead. */
const microFlick: Template = (p, now) => {
  const w = lerp(3, 2, p.severity), h = lerp(1.5, 1, p.severity), r = lerp(0.12, 0.09, p.severity);
  const L = flickLayout(p, { w, h, backdrop: 8, maxAlive: 3, gapPrev: 3, radius: r, name: "Small target", panel: "Cluster" });
  const plain = L.text === "";
  return buildScenario({
    title: "Micro-flick",
    description: (plain
      ? `Overshoot fix: small targets ${w} m apart at most, three at a time. Short flicks that stop on the target. Don't swing past and come back.`
      : `Flick fix: small targets. Stop dead on the target; don't swing past and come back.${L.text}`) + biasText(p),
    type: "basic",
    now,
    doc: () => ({
      environment: { ...ARENA_ENV },
      blocks: L.blocks,
      playerSpawn: PLAYER,
      spawners: L.spawners,
      actors: L.actors,
      rules: { duration: p.durationS ?? 60, scoring: "clicking", weapon: "vandal", playerMovable: false, fireMode: "hold" },
    }),
  });
};

/** Crosshair placement / first-bullet: bots pop in a lane; keep the crosshair at head height. */
const headLevel: Template = (p, now) => {
  // Sat left (yaw > 0) → targets lean right, so the drill drills the side you miss. Up to 2 m.
  const shift = round2(clamp(p.yawBiasDeg / 5, -1, 1) * 2);
  const width = lerp(8, 12, p.severity);
  return buildScenario({
    title: "Head-level placement",
    description: `Crosshair placement: a bot appears anywhere in a ${width} m lane. Keep your crosshair at head height before it shows; the first bullet should already be on the head.${biasText(p)}`,
    type: "basic",
    now,
    doc: () => ({
      environment: { ...ARENA_ENV },
      blocks: [floor(), box("backdrop", v(0, 2.5, -14), v(width + 6, 5, 0.4))],
      playerSpawn: PLAYER,
      spawners: [
        {
          id: "spawner-1", name: "Lane", kind: "area", actorTemplateId: "actor-1",
          position: v(shift, 0.3, -6), size: v(width, 0, 8), rotationY: 0, faceTarget: true, groundSnap: true,
          maxAlive: 1, spawnDelay: [0.3, 0.9],
        },
      ],
      actors: [bot("actor-1", "Bot", [reSpawn(0.3, 0.9)])],
      rules: { duration: p.durationS ?? 60, scoring: "clicking", weapon: "vandal", playerMovable: false, fireMode: "hold", ...heads(p) },
    }),
  });
};

/** Moving shots: strafing bots that shoot back, with cover. Stop, shoot, move. */
const counterStrafe: Template = (p, now) =>
  buildScenario({
    title: "Counter-strafe duels",
    description: "Moving shots fix: strafing bots that shoot back. Peek from the boxes, counter-strafe to a full stop, then shoot. Shots while moving miss and get you killed.",
    type: "basic",
    now,
    doc: () => ({
      environment: { ...ARENA_ENV },
      blocks: [floor(), box("cover-l", v(-3, 0.6, 6), v(1.5, 1.2, 1.5)), box("cover-r", v(3, 0.6, 6), v(1.5, 1.2, 1.5)), box("backdrop", v(0, 2.5, -14), v(20, 5, 0.4))],
      playerSpawn: PLAYER,
      spawners: [
        {
          id: "spawner-1", name: "Strafers", kind: "area", actorTemplateId: "actor-1",
          position: v(0, 0.3, -5), size: v(12, 0, 6), rotationY: 0, faceTarget: true, groundSnap: true,
          maxAlive: 2, spawnDelay: [0.4, 0.9],
        },
      ],
      actors: [
        bot("actor-1", "Strafer", [
          { kind: "strafe", speed: [2.97, 5.4], dwell: [0.15, 0.5], travel: [1, 2], counterStrafe: true },
          shooter(p.severity),
          reSpawn(0.4, 0.9),
        ]),
      ],
      rules: { duration: p.durationS ?? 60, scoring: "clicking", weapon: "vandal", playerMovable: true, fireMode: "hold", playerDeath: "endRound", ...heads(p) },
    }),
  });

/**
 * Hold layout: two pillars 14 m out; a bot behind each swings into the open, pauses, and goes
 * back. Long random quiet between swings trains reacting after waiting, like a real hold.
 */
function holdLayout(quiet: [number, number], swing: (side: -1 | 1) => Behavior[], looks: [string, string], zp = -4) {
  const blocks = [floor(), box("pillar-l", v(-3, 1.5, zp), v(2, 3, 2)), box("pillar-r", v(3, 1.5, zp), v(2, 3, 2)), box("backdrop", v(0, 2.5, Math.min(-14, zp - 10)), v(20, 5, 0.4))];
  const actors = [bot("actor-1", "Left swing", swing(-1), looks[0]), bot("actor-2", "Right swing", swing(1), looks[1])];
  const dispatchers: Dispatcher[] = [
    {
      id: "dispatcher-1", name: "Swings",
      routes: [{ templateId: "actor-1", streak: [1, 1] }, { templateId: "actor-2", streak: [1, 1] }],
      order: "random", maxAlive: 1, interval: quiet, faceTarget: true,
    },
  ];
  return { blocks, actors, dispatchers, spawners: [] as Spawner[] };
}
// Hidden behind a pillar as seen from (0, 0, 10) → out in the open → back. Pillar spans x ±(2..4), z −5..−3.
// `zp` = pillar z; the path runs 2.5 m behind the pillars (hidden from 5 m to 30 m, the range distanceM allows here).
const swingPath = (side: -1 | 1, zp = -4) => [v(side * 3.2, 0, zp - 2.5), v(side * 0.8, 0, zp - 2.5), v(side * 3.2, 0, zp - 2.5)];
/** Pillar z for a hold drill `distanceM` away (default 14 m), clamped to 5-30 m so the swings stay hidden. */
const pillarZ = (p: P) => round2(10 - clamp(p.distanceM ?? 14, 5, 30));

/** Slow first shot: long quiet holds broken by random swings from cover. */
const swingHolds: Template = (p, now) => {
  const quiet: [number, number] = [lerp(3, 4, p.severity), lerp(7, 10, p.severity)];
  const exposed = lerp(0.6, 0.35, p.severity);
  const zp = pillarZ(p);
  const L = holdLayout(
    quiet,
    (side) => [
      { kind: "cross", waypoints: swingPath(side, zp), speed: 5.4, respawn: true, interval: quiet, killImmediate: false, counterStrafe: true, pauses: [{ at: 1, wait: exposed }] },
      shooter(p.severity),
    ],
    ["jett", "reyna"],
    zp,
  );
  return buildScenario({
    title: "Quiet holds, random swings",
    description: `Slow first shot fix: hold the gap between two pillars${zp === -4 ? "" : ` ${round2(10 - zp)} m away`}. A bot swings out after ${quiet[0]}-${quiet[1]} s of nothing, stays ${exposed} s and shoots back. Stay sharp through the quiet.${p.headOnly ? " Only headshots count." : ""}`,
    type: "basic",
    now,
    doc: () => ({
      environment: { ...ARENA_ENV },
      ...L,
      playerSpawn: PLAYER,
      rules: { duration: p.durationS ?? 90, scoring: "clicking", weapon: "vandal", playerMovable: false, fireMode: "hold", playerDeath: "endRound", ...heads(p) },
    }),
  });
};

/** Anti-flash: a Phoenix curveball from behind the pillar, then the swing. Turn away, turn back, shoot. */
const antiFlash: Template = (p, now) => {
  const quiet: [number, number] = [2, 4];
  const L = holdLayout(
    quiet,
    (side) => [
      {
        kind: "cross", waypoints: swingPath(side), speed: 5.4, respawn: true, interval: quiet, killImmediate: false, counterStrafe: true,
        flashStops: [{ at: 1, target: v(side * 1.5, 2.2, -4.5), wait: 1, curve: side < 0 ? "right" : "left" }],
        pauses: [{ at: 1, wait: 1 }],
      },
      shooter(p.severity),
    ],
    ["phoenix", "phoenix"],
  );
  return buildScenario({
    title: "Anti-flash swings",
    description: "Anti-flash: a curveball pops from behind a pillar, then the bot swings. Turn away from the flash, turn back and take the fight.",
    type: "flash",
    now,
    doc: () => ({
      environment: { ...ARENA_ENV },
      ...L,
      playerSpawn: PLAYER,
      rules: { duration: p.durationS ?? 60, scoring: "clicking", weapon: "vandal", playerMovable: false, fireMode: "hold", playerDeath: "endRound", ...heads(p) },
    }),
  });
};

/**
 * Tracking: a bot strafes side to side in a lane and stops now and then, like openVaim's own BOT TRACKING.
 * Hold the mouse and keep the crosshair on it; the score is time on target (head counts double).
 * Worse tracking → a faster bot with shorter runs (more direction changes) in a wider lane.
 */
// openVaim's own tracking settings (drill-tweaks TRACK.move): run / stop times, seconds.
const STRAFE_MOVES = {
  smooth: { move: [30, 30], stop: [0, 0], text: "never stops" },
  stopgo: { move: [1, 2.2], stop: [0.35, 0.8], text: "stops now and then" },
  erratic: { move: [0.25, 0.8], stop: [0.08, 0.3], text: "changes direction often" },
} as const;
const tracking: Template = (p, now) => {
  const speed = round2(p.targetSpeed ?? lerp(4, 5.4, p.severity)), lane = lerp(5, 7, p.severity);
  const D = round2(p.distanceM ?? 8), z = round2(10 - D);
  const preset = p.strafeChanges ? STRAFE_MOVES[p.strafeChanges] : null;
  const move: [number, number] = preset ? [preset.move[0], preset.move[1]] : [lerp(1.4, 0.9, p.severity), lerp(2.4, 1.8, p.severity)];
  const stop: [number, number] = preset ? [preset.stop[0], preset.stop[1]] : [0.35, 0.8];
  return buildScenario({
    title: "Strafe tracking",
    description: `Tracking fix: a bot strafes in a ${lane} m lane ${D} m away at ${speed} m/s and ${preset?.text ?? "stops now and then"}. Hold the mouse and keep your crosshair on its head the whole round. Follow it smoothly; don't jump ahead of it.`,
    type: "basic",
    now,
    doc: () => ({
      environment: { ...ARENA_ENV },
      blocks: [floor(), box("backdrop", v(0, 2.5, Math.min(-14, z - 6)), v(lane + 10, 5, 0.4))],
      playerSpawn: PLAYER,
      spawners: [
        {
          id: "spawner-1", name: "Strafer", kind: "area", actorTemplateId: "actor-1",
          position: v(0, 0.3, z), size: v(0, 0, 0), rotationY: 0, faceTarget: true, groundSnap: true,
          maxAlive: 1, spawnDelay: [0.05, 0.05],
        },
      ],
      actors: [
        bot("actor-1", "Strafer", [
          { kind: "strafe", speed: [speed, speed], counterStrafe: true, dwell: [0, 0], travel: [lane, lane], stopGo: { move, stop } },
          reSpawn(1.5, 1.8),
        ], "bot"),
      ],
      rules: {
        duration: p.durationS ?? 60, scoring: "tracking", weapon: "vandal", playerMovable: false, fireMode: "hold",
        targetsInvincible: true, trackingZones: true, trackNoFire: true, trackMs: true,
      },
    }),
  });
};

/**
 * One generator per contract template. `pre_aim_map` generates the arena head-level drill; the
 * planner prefers a real pre-aim drill on the same map from the lobby when one exists (plan.ts).
 */
export const TEMPLATES: Record<DrillTemplate, Template> = {
  calibration_flicks: calibrationFlicks,
  micro_flick: microFlick,
  pre_aim_map: headLevel,
  counter_strafe: counterStrafe,
  hold_swing: swingHolds,
  anti_flash: antiFlash,
  tracking,
};

/** Build a generated drill. Params are parsed (MCP input is untrusted). */
export function generateDrill(template: DrillTemplate, params: TemplateParams = {}, now: Date = new Date()): AiDrill {
  return TEMPLATES[template](TemplateParams.parse(params), now);
}

// A drill that replays one fight from a match: same map, same start, and the enemy walks exactly as it did.
// Positions are map space (metres, Y up) on the floor; the caller converts them from the replay.
import type { AiDrill } from "@vaim-coach/contracts";
import { mapIdOf, mapNameOf } from "./maps.js";
import { ARENA_ENV, buildScenario, type Vec3 } from "./scenario.js";

export interface MomentInput {
  /** Any spelling of the map; a map without an id can't be drilled. */
  map: string;
  /** "R26 0:37". */
  when: string;
  /** Drill name, else made from the fight. */
  title?: string;
  /** Where I stood and how far I was turned (radians, three.js: 0 looks at -Z, left is positive). */
  me: { at: Vec3; yaw: number };
  weapon: string | null;
  enemy: { agent: string | null; path: Vec3[] };
  /** Smokes standing during the fight, centre on the floor. */
  smokes: Vec3[];
  /** Walls standing during the fight: middle of the box, its size and turn (radians). */
  walls: { at: Vec3; size: Vec3; turn: number }[];
  now: Date;
}

/** Samples per second of `enemy.path`. */
export const MOMENT_HZ = 30;
/** Time to finish the fight after the recorded walk ends. Short: each round is one try at the fight, won or lost. */
const SPARE_S = 3;
const GUNS = new Set(["classic", "shorty", "frenzy", "ghost", "bandit", "sheriff", "stinger", "spectre", "bucky", "judge", "bulldog", "guardian", "warden", "phantom", "vandal", "marshal", "outlaw", "operator", "ares", "odin"]);
const LOOKS = new Set(["phoenix", "astra", "breach", "brimstone", "chamber", "clove", "cypher", "deadlock", "fade", "gekko", "harbor", "iso", "jett", "kayo", "killjoy", "miks", "neon", "omen", "raze", "reyna", "sage", "skye", "sova", "tejo", "veto", "viper", "vyse", "waylay", "yoru"]);

const key = (s: string | null) => (s ?? "").toLowerCase().replace(/[^a-z0-9]/g, "");
const cm = (n: number) => Math.round(n * 100) / 100;
const at = (p: Vec3): Vec3 => ({ x: cm(p.x), y: cm(p.y), z: cm(p.z) });

/** Faster up or down than any ramp, m/s: a jump leaves the ground at 6.75 (measured in replays), running up 45° is 4.8. */
const OFF_GROUND = 5.2;

/** Which samples are in the air: from the jump (or drop) until the fall stops. */
export function airborne(path: Vec3[]): boolean[] {
  let air = false;
  let before = 0;
  return path.map((p, i) => {
    const v = (p.y - (path[i - 1] ?? p).y) * MOMENT_HZ;
    if (!air) air = Math.abs(v) > OFF_GROUND;
    else if (before < 0 && v > before + 0.3) air = false;
    before = v;
    return air;
  });
}

/** null when the map is unknown or the enemy was never recorded. */
export function momentDrill(m: MomentInput): AiDrill | null {
  const map = mapIdOf(m.map);
  const [first] = m.enemy.path;
  if (!map || !first) return null;
  const air = airborne(m.enemy.path);
  const seconds = Math.ceil(m.enemy.path.length / MOMENT_HZ) + SPARE_S;
  const gun = key(m.weapon);
  const look = key(m.enemy.agent);
  const who = m.enemy.agent ?? "enemy";
  return buildScenario({
    title: m.title ?? `${m.when} ${who} · ${mapNameOf(map)}`,
    description: `Your fight with ${who} on ${mapNameOf(map)}, ${m.when}. You start where you stood and ${who} moves exactly as in the match. One round is one try.`,
    type: "hold",
    now: m.now,
    doc: () => ({
      environment: { ...ARENA_ENV, map },
      blocks: m.walls.map((w, i) => ({ id: `wall-${i + 1}`, shape: "box" as const, position: at(w.at), rotationY: Math.round(w.turn * 1000) / 1000, size: at(w.size), color: "#7fd6e0", collidable: true })),
      playerSpawn: { position: at(m.me.at), yaw: Math.round(m.me.yaw * 1000) / 1000 },
      spawners: [{ id: "spawner-1", name: who, kind: "area", actorTemplateId: "actor-1", position: at(first), size: { x: 0, y: 0, z: 0 }, faceTarget: true, groundSnap: false, maxAlive: 1, spawnDelay: [0.3, 1] }],
      actors: [{
        id: "actor-1",
        name: who,
        body: { shape: "humanoid", headSize: 1, bodyWidth: 0.44, bodyHeight: 0, look: LOOKS.has(look) ? look : "bot", weapon: "vandal" },
        color: "#ff4655",
        behaviors: [
          // Per frame: x, y, z, crouched (replays don't say), fired, in the air.
          { kind: "replay", hz: MOMENT_HZ, frames: m.enemy.path.flatMap((p, i) => [cm(p.x), cm(p.y), cm(p.z), 0, 0, air[i] ? 1 : 0]), playback: "once", speed: 1, randomStart: false, fireWhen: "sees", hold: "move" },
          { kind: "shooter", difficulty: "hard", reaction: [0.42, 0.52], cadence: "weapon", aimErrorDeg: 3.5, maxRangeM: 80, engage: "move", resumeDelay: [0.4, 0.8] },
          { kind: "respawn", delay: [0.4, 0.9], mode: "never" },
        ],
        health: 150,
      }],
      rules: { duration: seconds, scoring: "clicking", weapon: GUNS.has(gun) ? gun : "vandal", playerMovable: true, fireMode: "hold" },
      ...(m.smokes.length ? { props: m.smokes.map((p, i) => ({ kind: "smoke" as const, id: `smoke-${i + 1}`, position: at(p), agent: "omen" as const, at: 0, life: seconds })) } : {}),
    }),
  });
}

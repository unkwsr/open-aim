// Turns a scene doc into a scenario file ({ item, scene }) laid out as docs/scenario-format.md says.
// The doc vocabulary below (blocks, spawners, actors, behaviors, rules) is limited to pieces
// that already appear in openVaim's own scenarios/ at 26b770e, so the game knows every field.
import { AiDrill, type DrillType } from "@vaim-coach/contracts";
import { sceneHashFor, seedFor, shareCodeFor, stamp } from "./ids.js";
import { aiName, MAX_DESCRIPTION } from "./naming.js";

export interface Vec3 { x: number; y: number; z: number }

export interface Block {
  id: string;
  shape: "plane" | "box";
  position: Vec3;
  rotationY: number;
  size: Vec3;
  color: string;
  collidable: boolean;
}

export interface Spawner {
  id: string;
  name: string;
  kind: "fixed" | "area" | "grid";
  actorTemplateId: string;
  position: Vec3;
  size: Vec3;
  maxAlive: number;
  spawnDelay: [number, number];
  faceTarget?: boolean;
  groundSnap?: boolean;
  rotationY?: number;
  columns?: number;
  rows?: number;
  /** Studio target zones: min degrees between live targets / from the previous one. */
  minAngularGap?: number;
  minAngularGapFromPrevious?: number;
}

export type Behavior = Record<string, unknown> & { kind: string };

export interface Actor {
  id: string;
  name: string;
  body: Record<string, unknown> & { shape: "humanoid" | "sphere" };
  color: string;
  behaviors: Behavior[];
  health?: number;
  hitSlow?: boolean;
}

export interface Dispatcher {
  id: string;
  name: string;
  routes: { templateId: string; streak: [number, number] }[];
  order: "random";
  maxAlive: number;
  interval: [number, number];
  faceTarget: boolean;
  total?: number;
}

export interface Rules {
  duration: number;
  scoring: "clicking" | "tracking";
  weapon: string;
  playerMovable: boolean;
  fireMode: "hold" | "single";
  playerDeath?: "endRound";
  perfectAccuracy?: boolean;
  /** Only head hits damage (openVaim headshot-only-v1). */
  headshotOnly?: boolean;
  // Tracking drills (as openVaim's own bot-tracking.json): targets don't die, head/body zones,
  // no gun (hold the mouse to track), score in ms on target.
  targetsInvincible?: boolean;
  trackingZones?: boolean;
  trackNoFire?: boolean;
  trackMs?: boolean;
}

export interface SceneDoc {
  schemaVersion: 2;
  meta: { id: string; name: string; seed: number; createdAt: 0 };
  environment: Record<string, unknown>;
  blocks: Block[];
  playerSpawn: { position: Vec3; yaw: number };
  spawners: Spawner[];
  actors: Actor[];
  dispatchers?: Dispatcher[];
  props?: { kind: "smoke"; id: string; position: Vec3; agent: "omen"; at: number; life: number }[];
  rules: Rules;
}

/** The arena environment of openVaim's starter drill. */
export const ARENA_ENV = {
  skyColor: "#111820",
  fogNear: 14,
  fogFar: 33,
  ambientIntensity: 1.55,
  keyLightIntensity: 2.2,
  lightingVersion: 2,
  fogEnabled: false,
} as const;

export interface ScenarioInput {
  /** Title without the prefix; `AI · ` is added here. */
  title: string;
  description: string;
  type: DrillType;
  /** Builds the doc once the final name and scene key are known. */
  doc: (meta: SceneDoc["meta"]) => Omit<SceneDoc, "meta" | "schemaVersion">;
  now: Date;
  /** Lobby position. Ours sort after the built-ins. */
  sort?: number;
}

export const AUTHOR = "vaim-coach";
export const AI_SORT = 900;

export function buildScenario(input: ScenarioInput): AiDrill {
  const name = aiName(input.title);
  const description = input.description.trim().slice(0, MAX_DESCRIPTION);
  const shareCode = shareCodeFor(name);
  const sceneKey = `set-${shareCode}`;
  const meta: SceneDoc["meta"] = { id: sceneKey, name, seed: seedFor(name), createdAt: 0 };
  const doc: SceneDoc = { schemaVersion: 2, meta, ...input.doc(meta) };
  const text = JSON.stringify(doc);
  const docBytes = Buffer.byteLength(text, "utf-8");
  const time = stamp(input.now);
  // Parse on the way out: contracts are law at every boundary (README.md rule 3).
  return AiDrill.parse({
    item: {
      createTime: time,
      description,
      docBytes,
      featured: false,
      mapId: typeof doc.environment.map === "string" ? doc.environment.map : null,
      name,
      parSeconds: null,
      playCount: 0,
      sceneKey,
      shareCode,
      sort: input.sort ?? AI_SORT,
      status: 1,
      type: input.type,
      updateTime: time,
    },
    scene: {
      authorNickname: AUTHOR,
      authorUid: AUTHOR,
      blockCount: doc.blocks.length,
      createTime: time,
      description,
      docBytes,
      name,
      playCount: 0,
      sceneHash: sceneHashFor(text),
      sceneKey,
      schemaVersion: 2,
      shareCode,
      updateTime: time,
      doc: text,
    },
  });
}

/** Parse a scenario's doc back into an object (tests, validator). */
export const parseDoc = (s: AiDrill): SceneDoc =>
  (typeof s.scene.doc === "string" ? JSON.parse(s.scene.doc) : s.scene.doc) as SceneDoc;

import { readFileSync } from "node:fs";
import path from "node:path";

const ascent = "ascent-a-main-attack-pre-aim-easy";
const key = {
  w: "KeyW", a: "KeyA", s: "KeyS", d: "KeyD",
  jump: "Space", crouch: "ControlLeft", walk: "ShiftLeft",
};

function frames(segments) {
  return segments.flatMap(([length, actions = "", buttons = [], mouse = [0, 0]]) =>
    Array.from({ length }, (_, frame) => ({
      keys: actions ? actions.split(" ").map(action => key[action]) : [],
      buttons,
      mouse: frame === 0 ? mouse : [0, 0],
    })));
}

const movement = {
  "ascent-walk": [[24], [170, "w"], [60, "w d"], [20, "", [], [1000, 0]], [130, "w"], [50]],
  "ascent-strafe": [[24], [100, "a"], [12, "d"], [65], [100, "d"], [12, "a"], [65]],
  "ascent-jump": [[24], [45, "w"], [1, "w jump"], [100, "w"], [50]],
  "ascent-crouch": [[24], [60, "crouch"], [100, "w crouch"], [50, "w"], [50]],
  "ascent-shift": [[24], [100, "w walk"], [100, "w"], [60, "w walk"], [45]],
  "ascent-wall": [[24], [100, "d"], [115, "w d"], [55]],
  "ascent-step": [[24], [280, "w"], [45]],
};

const weapons = new Set(["vandal", "phantom", "sheriff", "operator"]);
const drills = {
  cross: ["ascent-dock-hold-vs-flashes-hard", null, 480],
  strafe: ["ascent-b-retake-from-ct-pre-aim-hard", "actor-3", 300],
  replay: ["creator-ascent-mid-hold-snipers", "actor-1", 300],
};

function loadScene(upstream, name) {
  const file = path.join(upstream, "scenarios", name + ".json");
  const { doc } = JSON.parse(readFileSync(file, "utf8")).scene;
  return typeof doc === "string" ? JSON.parse(doc) : doc;
}

function arena(upstream, weapon) {
  const doc = loadScene(upstream, ascent);
  delete doc.environment.map;
  doc.blocks.length = 1;
  doc.playerSpawn = { position: { x: 0, y: 0, z: 0 }, yaw: 0 };
  const [spawner] = doc.spawners;
  spawner.position = { x: 0, y: 0, z: -8 };
  spawner.spawnDelay = [0, 0];
  doc.spawners = [spawner];
  doc.rules.weapon = weapon;
  delete doc.rules.playerDeath;
  return doc;
}

function combat(name, upstream) {
  const weapon = name.slice("shot-".length);
  if (name.startsWith("shot-") && weapons.has(weapon)) {
    const doc = arena(upstream, weapon);
    doc.actors[0].behaviors = [];
    doc.actors[0].health = 500;
    const tape = weapon === "operator"
      ? [[32], [56, "", [2]], [1, "", [2, 0]], [32, "", [2]],
         [1, "", [2], [1200, 0]], [224, "", [2]], [1, "", [2, 0]], [12]]
      : [[32], [1, "", [0]], [45], [1, "", [], [1200, 0]], [1, "", [0]], [16]];
    return { doc, tape: frames(tape) };
  }
  const kind = name.slice("drill-".length);
  if (!name.startsWith("drill-")) throw Error("Unknown scenario: " + name);
  if (kind === "respawn" || kind === "shooter") {
    const doc = arena(upstream, "vandal");
    const [actor] = doc.actors;
    actor.behaviors = actor.behaviors.filter(behavior => behavior.kind === kind);
    if (kind === "respawn") {
      actor.health = 1;
      Object.assign(actor.behaviors[0], { mode: "reSpawner", delay: [0.4, 0.9] });
    } else {
      // Match the easy shooter recorded at 91eb5be even with newer scene files.
      Object.assign(actor.behaviors[0], { difficulty: "easy", reaction: [0.6, 0.75], aimErrorDeg: 5.5 });
    }
    return { doc, tape: frames(kind === "respawn" ? [[32], [1, "", [0]], [160]] : [[320]]) };
  }
  if (!Object.hasOwn(drills, kind)) throw Error("Unknown scenario: " + name);
  const [source, actor, length] = drills[kind];
  const doc = loadScene(upstream, source);
  delete doc.rules.playerDeath;
  if (actor) {
    doc.actors = doc.actors.filter(template => template.id === actor);
    doc.spawners = doc.spawners.filter(node => node.actorTemplateId === actor);
    delete doc.dispatchers;
    delete doc.rules.spawnerPick;
  }
  return { doc, tape: frames([[length]]) };
}

export function scenario(name, upstream) {
  const settings = { seed: 8675309, sensitivity: 0.4 };
  if (!Object.hasOwn(movement, name)) return { ...combat(name, upstream), ...settings };
  const source = name === "ascent-step" ? "ascent-a-retake-pre-aim-easy" : ascent;
  const doc = loadScene(upstream, source);
  doc.actors = [];
  doc.spawners = [];
  if (name === "ascent-wall") {
    doc.playerSpawn.position.x = -40;
    doc.playerSpawn.position.z = -45.5;
  }
  return { doc, tape: frames(movement[name]), ...settings };
}

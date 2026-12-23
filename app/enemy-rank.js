// Enemy rank per drill (marker enemy-rank-v1). The lobby's drill cards let you pick how well the bots shoot
// back: "off" (they don't shoot) or Iron to Radiant. main.js keeps the picks in <userData>/enemy-ranks.json and
// applies one when the game asks for that drill's scene (SCENE_PREFIX), so it works the same in Worker Test and
// the normal launcher. The scene's sceneHash gets "-r<rank>" added, so the game keeps separate records per rank.
//
// Rank numbers are the Creator's table (app/studio/drill.js RANKS / shooter()); keep the two the same.
"use strict";

const RANKS = [
  ["off", "Don't shoot", null, "#8b909a"],
  ["iron", "Iron", { reaction: [0.9, 1.1], error: 9, heads: false }, "#8d8d8d"],
  ["bronze", "Bronze", { reaction: [0.75, 0.9], error: 7, heads: false }, "#c08552"],
  ["silver", "Silver", { reaction: [0.6, 0.75], error: 5.5, heads: false }, "#c9d2d6"],
  ["gold", "Gold", { reaction: [0.5, 0.62], error: 4.5, heads: false }, "#e8b84a"],
  ["platinum", "Platinum", { reaction: [0.42, 0.52], error: 3.5, heads: true }, "#3fb6c8"],
  ["diamond", "Diamond", { reaction: [0.34, 0.44], error: 2.8, heads: true }, "#c07fe6"],
  ["ascendant", "Ascendant", { reaction: [0.28, 0.36], error: 2.2, heads: true }, "#3fc07a"],
  ["immortal", "Immortal", { reaction: [0.22, 0.3], error: 1.6, heads: true }, "#e0475e"],
  ["radiant", "Radiant", { reaction: [0.17, 0.23], error: 1.1, heads: true }, "#ffe08a"],
];
// Native training presets. Accuracy is before spread, headShare is conditional.
const profile = (reactionMs, stopMs, accuracy, headShare, counterStrafe, crouchDelayMs, crouchHoldMs, strafeCm) =>
  ({ reactionMs, stopMs, accuracy, headShare, counterStrafe, crouchDelayMs, crouchHoldMs, strafeCm, strafeChance: 75, stepSpeed: 90 });
const COMBAT = {
  iron:      profile(475, 300, 32, 10, 10, 350, 650, 55),
  bronze:    profile(420, 260, 37, 12, 20, 300, 600, 60),
  silver:    profile(360, 220, 42, 16, 30, 250, 550, 65),
  gold:      profile(305, 180, 47, 20, 40, 210, 500, 70),
  platinum:  profile(255, 150, 54, 25, 50, 180, 450, 75),
  diamond:   profile(220, 120, 62, 30, 60, 150, 400, 80),
  ascendant: profile(190, 100, 70, 35, 75, 120, 350, 85),
  immortal:  profile(170, 80, 78, 42, 85, 100, 300, 90),
  radiant:   profile(145, 60, 87, 50, 95, 80, 250, 95),
};

// Shared by the settings controls and the native launch validator.
const LIMITS = {
  reactionMs: [0, 2000], stopMs: [0, 2000], accuracy: [0, 100], headShare: [0, 100],
  counterStrafe: [0, 100], crouchDelayMs: [0, 1000], crouchHoldMs: [100, 1000], strafeCm: [30, 150],
  strafeChance: [0, 100], stepSpeed: [50, 100],
};

// The IPC scene already contains the selected rank, including drill overrides.
// Only modify existing shooters. Never arm a silent actor.
// Use the scene's actual environment and explicit drill metadata. Training
// arenas can share the same drill types as real maps.
const TRAINING_MAPS = new Set(["ascent", "bonsai", "triad", "plummet", "jam", "infinity", "rook", "duality", "juliett", "pitt", "port", "canyon"]);
const MAP_DRILLS = new Set(["aim", "hold", "moment", "flash"]);
function isMapDrill(doc, item) {
  const rules = doc?.rules;
  return MAP_DRILLS.has(item?.type) && TRAINING_MAPS.has(doc?.environment?.map ?? item?.mapId)
    && rules?.playerMovable === true && rules.scoring === "clicking"
    && !rules.trackNoFire && !rules.isoDuel && !rules.razeIntercept;
}

// Ordinary recorded routes and live Hunters can react. Mirrors and
// ability-driven opponents must retain control of their own movement.
function canReact(actor) {
  return !actor.behaviors?.some(b => b?.kind === "replay" &&
    (b.copy === 1 || ![0, 2].includes(b.live ?? 0)));
}

function applyCombat(doc, raw, item, custom = false) {
  if (!isMapDrill(doc, item)) return;
  let saved;
  try { saved = raw && JSON.parse(raw); } catch {}
  if (!custom && (saved?.mode === "classic" || (!saved?.mode && saved?.enabled === false))) return;
  const rank = defaultRank(doc);
  let target = COMBAT[rank];
  if (target && custom && saved) {
    // Older profiles contain only the four shooting controls.
    target = { ...target };
    for (const [key, [low, high]] of Object.entries(LIMITS)) {
      if (Number.isFinite(saved[key]) && saved[key] >= low && saved[key] <= high) target[key] = saved[key];
    }
  }
  for (const actor of bots(doc)) {
    if (!canReact(actor)) continue;
    // Respect authored hit slowdown, including an explicit opt-out. Apply
    // light tagging to moving targets even when enemy shooting is off.
    if (actor.hitSlow == null) {
      actor.hitSlow = true;
      actor.aimLightTag = true;
    }
    const actions = actor.behaviors || [];
    const reactive = saved?.reactive === true;
    // Movement belongs to the actor. A strafe route can run with the rank off.
    const strafes = actions.some(b => b?.kind === "strafe" && !b.airHop && !b.orbit && !b.stopGo);
    const reacts = reactive && target && actions.some(b => b?.kind === "shooter");
    if (saved?.crouchTaps !== false && (strafes || reacts)) actor.aimCrouchTaps = true;
    else delete actor.aimCrouchTaps;
    if (!target) continue;
    for (const b of actions) {
      if (b?.kind === "shooter") b.humanized = reactive ? { ...target, reactive: true, shootFirst: saved.shootFirst !== false } : { ...target };
    }
  }
}

const IDS = RANKS.map((r) => r[0]);
const isRank = (id) => IDS.includes(id);

const parseDoc = (scene) => (typeof scene.doc === "string" ? JSON.parse(scene.doc) : scene.doc);
// Bots = the humanoid actors. Drills without any (target spheres on the range) get no rank picker.
// Raze Intercept owns its rocket attack and retry loop; firearm ranks must not add rifle fire or end the round.
const bots = (doc) => (doc?.rules?.razeIntercept ? [] : Array.isArray(doc && doc.actors) ? doc.actors.filter((a) => a && a.body && a.body.shape === "humanoid") : []);

// The rank a drill has as it was made: the most common rank among its shooting bots, matched by reaction time
// (and head aim); "off" when no bot shoots.
function defaultRank(doc) {
  const counts = new Map();
  for (const a of bots(doc)) for (const b of a.behaviors || []) {
    if (!b || b.kind !== "shooter") continue;
    const mid = Array.isArray(b.reaction) ? (b.reaction[0] + b.reaction[1]) / 2 : 0.5;
    const heads = b.difficulty === "hard";
    let best = null, bestD = Infinity;
    for (const [id, , r] of RANKS) {
      if (!r) continue;
      const d = Math.abs((r.reaction[0] + r.reaction[1]) / 2 - mid) + (r.heads === heads ? 0 : 0.03);
      if (d < bestD) { bestD = d; best = id; }
    }
    counts.set(best, (counts.get(best) || 0) + 1);
  }
  let pick = "off", n = 0;
  for (const [id, c] of counts) if (c > n || (c === n && IDS.indexOf(id) > IDS.indexOf(pick))) { pick = id; n = c; }
  return pick;
}

function shooter(id, old) {
  const r = RANKS.find((x) => x[0] === id)[2];
  return {
    kind: "shooter", difficulty: r.heads ? "hard" : "easy", reaction: [...r.reaction], cadence: "weapon",
    aimErrorDeg: r.error, maxRangeM: (old && old.maxRangeM) || 80, engage: (old && old.engage) || "stop",
    resumeDelay: (old && Array.isArray(old.resumeDelay) && old.resumeDelay) || [0.4, 0.8],
  };
}

// Every bot gets the rank's shooting ("off": none). Other behaviors are kept as they are.
// own-silent-v1 (30 Nov 2026): keepSilent (your own Creator drill): bots you set to "Doesn't shoot" stay silent.
function applyRank(doc, id, keepSilent = false) {
  const out = JSON.parse(JSON.stringify(doc));
  for (const a of bots(out)) {
    const list = a.behaviors || (a.behaviors = []);
    const at = list.findIndex((b) => b && b.kind === "shooter");
    const old = at >= 0 ? list[at] : null;
    if (keepSilent && at < 0) continue;
    if (at >= 0) list.splice(at, 1);
    if (id !== "off") list.splice(at >= 0 ? at : list.length, 0, shooter(id, old));
  }
  return out;
}

// Info for the lobby card: can it have a rank, which one it has now, and which one it was made with.
function info(scene, picked) {
  try {
    const doc = parseDoc(scene);
    if (!bots(doc).length) return { eligible: false };
    const made = defaultRank(doc);
    return { eligible: true, made, rank: picked === "custom" || isRank(picked) ? picked : made };
  } catch {
    return { eligible: false };
  }
}

// rank-rules-v1 (user, 14 Nov 2026): when the bots shoot back, they can kill you (the round ends when you die);
// at Immortal and Radiant you also get your HP back on every kill. "Don't shoot" keeps the drill's own rules.
// Hold-site drills (name has "hold" or the lobby type is "hold", 4-5 bots on a map) get the HP refill from Diamond up (user, 14 Nov 2026).
const HEAL_FROM = "immortal", HEAL_FROM_HOLD_SITE = "diamond";
// Call with the scene as stored (before drill-shuffle.js removes aimShuffle): bots = Creator bots, or humanoid actors.
function isHoldSite(scene, type) {
  try {
    if (!/hold/i.test(scene.name || "") && type !== "hold") return false;
    const doc = parseDoc(scene);
    if (!doc.environment || !doc.environment.map || doc.environment.map === "range") return false;
    const n = scene.aimShuffle && Array.isArray(scene.aimShuffle.groups) ? scene.aimShuffle.groups.length : bots(doc).length;
    return n >= 4 && n <= 5;
  } catch { return false; }
}
// rank-refill-removed-v1 (12 Dec 2026, user): the rank no longer gives or takes HP refill; no rank card says so.
const healFrom = () => null;
function rankRules(doc, id, holdSite, ownDrill = false) {
  if (id === "off") return false;
  // rules-split-v1 (17 Nov 2026, user: "separate this so these issues stop happening"). Two kinds of drill, two
  // rule sets, never mixed:
  //  - YOUR OWN Creator drill (played from the Creator / your own drills): its own settings ONLY. "Bots can kill me",
  //    "Refill HP when I kill a bot" and "HP per kill" are exactly what you set; the rank never touches them.
  //  - Every other drill (main page, Workshop, the game's own): the RANK decides. Bots that shoot can kill you; HP
  //    refill (full) only from Immortal (Diamond on hold sites), never below, whatever the drill file says.
  // (Replaces studio-heal-keep-v1 / studio-death-keep-v1 / lobby-death-fix-v1, which mixed the two.)
  if (ownDrill) return false;
  const rules = doc.rules || (doc.rules = {});
  const before = JSON.stringify([rules.playerDeath, rules.healOnKill, rules.healAmount, rules.shieldOnKill, rules.shieldAmount]);
  // iso-duel-death-v1 (29 Nov 2026, user: "keep duels going"): the ISO ULT duel card handles your death itself (a loss,
  // the bot leaves, the next duel starts with full HP), so dying never ends that round.
  if (rules.isoDuel) delete rules.playerDeath; else
  rules.playerDeath = "endRound";
  // rank-refill-removed-v1 (12 Dec 2026, user: "remove that rule ... it caused a lot of bugs"): HP refill is
  // the drill's own setting on every drill (Refill HP, HP per kill, shield). The rank never adds or removes it.
  return JSON.stringify([rules.playerDeath, rules.healOnKill, rules.healAmount, rules.shieldOnKill, rules.shieldAmount]) !== before;
}

// The scene sent to the game: the picked rank's shooting (if it differs from how the drill was made) and the
// rank's rules (rankRules). The sceneHash only changes with the shooting, so records stay per rank as before.
function sceneWithRank(scene, picked, holdSite = isHoldSite(scene), ownDrill = false) {
  if (!scene) return scene;
  let doc;
  try { doc = parseDoc(scene); } catch { return scene; }
  if (!bots(doc).length) return scene;
  const made = defaultRank(doc);
  // Custom has a separate score key. Start with a normal shooter for the native profile.
  const id = picked === "custom" || isRank(picked) ? picked : made;
  const next = id === made ? JSON.parse(JSON.stringify(doc)) : applyRank(doc, id === "custom" ? "gold" : id, ownDrill);
  if (!rankRules(next, id, holdSite, ownDrill) && id === made) return scene;
  const text = JSON.stringify(next);
  return {
    ...scene,
    doc: typeof scene.doc === "string" ? text : next,
    docBytes: Buffer.byteLength(text),
    ...(id === made ? {} : { sceneHash: `${scene.sceneHash || "scene"}-r${id}` }),
  };
}

// A map can have several routes. Count actual spawn slots, never the number
// of actor templates or the stale IDs sometimes left in a spawnerPick pool.
function botSlots(doc, item) {
  const map = doc?.environment?.map ?? item?.mapId;
  if (!isMapDrill(doc, item)) return null;
  const sp = doc.spawners;
  if (!Array.isArray(sp) || !sp.length) return null;
  const ids = new Set(bots(doc).map(a => a.id));
  if (!sp.every(s => s?.id && ids.has(s.actorTemplateId) && ["fixed", "area"].includes(s.kind)
      && !s.trigger && !s.afterKill && !s.crosshairTrigger && (s.maxAlive === 1 || (s.kind === "area" && s.maxAlive === 2)))
      || new Set(sp.map(s => s.id)).size !== sp.length) return null;
  // Keep scripted peeks/holders intact. Each dispatcher chooses one of its
  // own routes and occupies one slot, even if it has several possible spots.
  const scripted = doc.dispatchers || [];
  if (!Array.isArray(scripted) || !scripted.every(d => d?.maxAlive === 1 && d.total === 1
      && d.routes?.length && d.routes.every(r => ids.has(r.templateId)))) return null;
  const reserved = scripted.length;
  const max = reserved + sp.reduce((sum, s) => sum + s.maxAlive, 0);
  if (max < 5 || reserved >= 5) return null;
  const pick = doc.rules.spawnerPick;
  const pool = new Set(pick?.pool || []);
  const fixed = sp.filter(s => !pool.has(s.id));
  const standard = reserved + fixed.reduce((sum, s) => sum + s.maxAlive, 0)
    + Math.min(sp.length - fixed.length, pick?.count ?? 0);
  return { map, min: 5, max, standard, reserved };
}

function countOptions(scene, item) {
  try { return botSlots(parseDoc(scene), item); } catch { return null; }
}

// Only called on the private native launch document. The engine samples
// spawnerPick without replacement using the round seed, including on retry.
function applyBotCount(doc, raw, item) {
  let counts;
  try { counts = raw && JSON.parse(raw)?.mapCounts; } catch { return false; }
  if (!counts || typeof counts !== "object") return false;
  const slots = botSlots(doc, item);
  if (!slots) return false;
  const wanted = counts[slots.map];
  if (!Number.isSafeInteger(wanted) || wanted < slots.min) return false;
  const count = Math.min(wanted, slots.max) - slots.reserved;
  const sp = doc.spawners;
  if (count === slots.max - slots.reserved) {
    if (!doc.rules.spawnerPick) return false;
    delete doc.rules.spawnerPick;
  } else if (count <= sp.length) {
    // Prefer distinct locations before filling a second slot in a wide area.
    for (const s of sp) s.maxAlive = 1;
    doc.rules.spawnerPick = { pool: sp.map(s => s.id), count };
  } else {
    // Abyss has two areas with two slots each. For 21 bots, keep all 20
    // primary spots and let the round seed choose which area gets the extra.
    const extras = [], taken = new Set(sp.map(s => s.id));
    for (const s of sp) if (s.maxAlive === 2) {
      s.maxAlive = 1;
      let id = s.id + "-extra";
      while (taken.has(id)) id += "-2";
      taken.add(id);
      extras.push({ ...s, id });
    }
    doc.rules.spawnerPick = { pool: extras.map(s => s.id), count: count - sp.length };
    sp.push(...extras);
  }
  return true;
}

function supportsReactions(scene, item) {
  try {
    const doc = parseDoc(scene);
    return isMapDrill(doc, item) && bots(doc).some(canReact);
  } catch { return false; }
}

module.exports = { TRAINING_MAPS, countOptions, applyBotCount, LIMITS, supportsReactions, COMBAT, applyCombat, RANKS, IDS, isRank, defaultRank, applyRank, rankRules, isHoldSite, healFrom, info, sceneWithRank };

// The Studio's drill format and how it becomes a game scene.
//
// A drill is what the Studio edits: a place (the training range or a map), where you
// stand, the round rules and a list of things on the map (bots, target zones, walls,
// smokes). compile() turns it into the scene file the game plays (schemaVersion 2).

import { arenaSpan, arenaBlocks, surfaceFor, darkArena, targetColor, arenaColor, arenaRect, arenaWallHeight } from './arena.js';
import { wallDepth } from './transform.js';
import { strafeSettings, botSpeed, adTurnRange, adPauseRange } from './strafe.js';
import { orbitPlan } from './orbit.js';
import { MAP_SOLIDS } from './map-solids.js';

export const MAPS = [
  ["ascent", "Ascent"], ["bonsai", "Split"], ["triad", "Haven"], ["plummet", "Summit"],
  ["jam", "Lotus"], ["infinity", "Abyss"], ["rook", "Corrode"], ["duality", "Bind"],
  ["juliett", "Sunset"], ["pitt", "Pearl"], ["port", "Icebox"], ["canyon", "Fracture"],
  ["aimrush1", "Aim Rush — Layout 1"], ["aimrush2", "Aim Rush — Layout 2"],
  ["fastreflex", "Aim Reflex"],
];
export const mapLabel = (id) => (MAPS.find((m) => m[0] === id) || [id, id])[1];

export const WEAPONS = [
  ["classic", "Classic"], ["shorty", "Shorty"], ["frenzy", "Frenzy"], ["ghost", "Ghost"], ["bandit", "Bandit"], ["sheriff", "Sheriff"], ["headhunter", "Headhunter"],
  ["stinger", "Stinger"], ["spectre", "Spectre"], ["bucky", "Bucky"], ["judge", "Judge"],
  ["bulldog", "Bulldog"], ["guardian", "Guardian"], ["warden", "Warden"], /* warden-bandit-v1 */ ["phantom", "Phantom"], ["vandal", "Vandal"],
  ["marshal", "Marshal"], ["outlaw", "Outlaw"], ["operator", "Operator"], ["tourdeforce", "Tour de Force"], ["ares", "Ares"], ["odin", "Odin"],
];
export const weaponLabel = (id) => (WEAPONS.find((w) => w[0] === id) || [id, id])[1];

// "phoenix" is the game's default look (no look set on the bot).
export const LOOKS = [
  ["phoenix", "Phoenix"], ["bot", "Training bot"], ["bot-red", "Red bot"], ["bot-purple", "Purple bot"],
  ...["astra", "breach", "brimstone", "chamber", "clove", "cypher", "deadlock", "fade", "gekko", "harbor", "iso", "jett", "kayo",
    "killjoy", "miks", "neon", "omen", "raze", "reyna", "sage", "skye", "sova", "tejo", "veto", "viper", "vyse", "waylay", "yoru"]
    .map((id) => [id, id === "kayo" ? "KAY/O" : id[0].toUpperCase() + id.slice(1)]),
];

// Flashes a bot can throw: [agent, name, what it does, curve choices or null].
export const FLASH_AGENTS = [
  ["phoenix", "Phoenix", "Curveball: bends around the corner and pops in front of you.", [["right", "Curves right"], ["left", "Curves left"]]],
  ["kayo", "KAY/O", "FLASH/drive: thrown at a spot, bounces off what it hits and pops 0.5 s later (or 1.3 s after the throw).", null],
  ["reyna", "Reyna", "Leer: an eye that blinds you while you look at it.", null],
  ["breach", "Breach", "Flashpoint: goes through the wall and pops on your side.", null],
  ["skye", "Skye", "Guiding Light: a hawk flies out and pops.", [["straight", "Flies straight"], ["left", "Swings left"], ["right", "Swings right"]]],
  ["yoru", "Yoru", "Blindside: bounces off a wall, then pops.", null],
];
export const FLASH_FUSE = 0.7; // seconds from throw to pop (preview)
export const PHOENIX_FUSE = 0.6; // phoenix-real-v1: Phoenix pops at 0.6 s (game BiMsX6Xn Ii)
// Pop heights (m above the thrower's floor). Reyna's eye and KAY/O's lob can go higher.
export const FLASH_HEIGHTS = [[1.2, "Low"], [2.2, "Head height"], [3.5, "High"]];
export const FLASH_HEIGHTS_HIGH = [...FLASH_HEIGHTS, [5, "Very high"], [6.5, "Highest"]];
export const flashHeights = (agent) => (agent === "kayo" ? [[0, "Floor"], ...FLASH_HEIGHTS_HIGH] : agent === "reyna" ? FLASH_HEIGHTS_HIGH : FLASH_HEIGHTS);
// Game numbers (BiMsX6Xn.js): bots throw from 1.2 m above their feet; Reyna's eye flies straight for 0.4 s
// and at most 8.41 m (through walls), turns on 0.4 s later and lasts 1.6 s; KAY/O lobs with 0.7 x 9.8 m/s²
// gravity and pops at the star after 0.7 s.
export const FLASH_THROW_Y = 1.2, REYNA_REACH = 8.41;
// One flash's flight for the preview: point(u) for u 0..1 of the flight, where it pops (at), flight
// seconds (fly) and how long the pop stays visible (glow). from/target: {x, y, z} (y: thrower floor + 1.2 /
// floor + pop height).
// Yoru's Blindside bounces: where it hits and the surface it bounces off. "wall" (default): the star is on a
// wall at the pop height, facing the thrower; "floor": the star is on the ground under it. floorY: thrower's floor.
export function yoruBounce(flash, from, star, floorY) {
  // Aimed with the mouse in the 3D view: the exact point and surface (normal turned toward the thrower).
  if (flash.hit && flash.normal) {
    const h = flash.hit, n = flash.normal, toward = (from.x - h.x) * n.x + ((from.y ?? 0) + 1.2 - h.y) * n.y + (from.z - h.z) * n.z;
    const s = toward < 0 ? -1 : 1, len = Math.hypot(n.x, n.y, n.z) || 1;
    return { target: { x: h.x, y: h.y, z: h.z }, normal: { x: s * n.x / len, y: s * n.y / len, z: s * n.z / len } };
  }
  if (flash.bounce === "floor") return { target: { x: star.x, y: floorY, z: star.z }, normal: { x: 0, y: 1, z: 0 } };
  const nx = from.x - star.x, nz = from.z - star.z, n = Math.hypot(nx, nz) || 1;
  return { target: { x: star.x, y: floorY + (flash.height ?? 2.2), z: star.z }, normal: { x: nx / n, y: 0, z: nz / n } };
}
// The game's Yoru flight (BiMsX6Xn ym/bf, zt): arc at 29 m/s with 0.45 g to the bounce, then rebound for 0.6 s.
const YORU = { speed: 29, gravity: 9.8 * 0.45, windup: 0.6, floatUp: 0.98, keep: 0.3 };
function yoruFlight(o, e, t) {
  const r = YORU.speed, s = YORU.gravity, a = e.x - o.x, z = e.z - o.z, c = Math.hypot(a, z), l = e.y - o.y, A = r * r, h = A * A - s * (s * c * c + 2 * l * A);
  let v0, T;
  if (c > 1e-6 && h >= 0) { const C = (A - Math.sqrt(h)) / (s * c), v = 1 / Math.sqrt(1 + C * C); v0 = { x: a / c * r * v, y: r * C * v, z: z / c * r * v }; T = c / (r * v); }
  else { const C = Math.hypot(a, l, z) || 1; T = C / r; v0 = { x: a / C * r, y: l / C * r + 0.5 * s * T, z: z / C * r }; }
  const d = { x: v0.x, y: v0.y - s * T, z: v0.z }, m = d.x * t.x + d.y * t.y + d.z * t.z, k = YORU.keep;
  const v1 = { x: (d.x - t.x * m) * k - t.x * m * k, y: (d.y - t.y * m) * k - t.y * m * k, z: (d.z - t.z * m) * k - t.z * m * k };
  const at = (time) => time <= T ? { x: o.x + v0.x * time, y: o.y + v0.y * time - 0.5 * s * time * time, z: o.z + v0.z * time }
    : (q => ({ x: e.x + v1.x * q, y: e.y + v1.y * q + 0.5 * YORU.floatUp * q * q, z: e.z + v1.z * q }))(Math.min(time - T, YORU.windup));
  return { bounceAt: T, total: T + YORU.windup, at };
}

// phoenix-reach-v1: Phoenix's curveball as the game flies it (BiMsX6Xn pm; VALORANT Projectile_Phoenix_E_FlareCurve:
// 20 m/s, turns -25 deg -> 90 deg over 0.6 s, speed x1 until half way then down to x0.7, 6 deg upward, 0.042857 s
// steps, pops at 0.6 s). Its reach is fixed: in VALORANT you only choose the direction and the side it curves to.
const PHX = { speed: 20, dt: 0.042857, bendTime: 0.6, upArc: 6, fuse: PHOENIX_FUSE };
const keyAt = (keys, x) => { if (x <= keys[0][0]) return keys[0][1]; for (let i = 1; i < keys.length; i++) if (x <= keys[i][0]) { const [a, va] = keys[i - 1], [b, vb] = keys[i]; return b === a ? vb : va + (vb - va) * (x - a) / (b - a); } return keys[keys.length - 1][1]; };
const PHX_TURN = [[0, -25], [0.6, 90]], PHX_SPEED = [[0, 1], [0.5, 1], [1, 0.7]];
export function phoenixPoint(o, yaw, right, T, scale = 1) {
  const side = right ? 1 : -1, up = PHX.upArc * Math.PI / 180;
  let x = o.x, y = o.y, z = o.z, f = 0;
  for (let i = 0; i < 256 && f < T; i++) {
    const h = Math.min(PHX.dt, T - f), m = yaw + side * keyAt(PHX_TURN, Math.min(f, PHX.bendTime)) * Math.PI / 180;
    const g = PHX.speed * scale * keyAt(PHX_SPEED, f / PHX.fuse), p = Math.cos(up) * g * h;
    x += Math.cos(m) * p; z += Math.sin(m) * p; y += Math.sin(up) * g * h; f += h;
  }
  return { x, y, z };
}
const PHX_END = phoenixPoint({ x: 0, y: 0, z: 0 }, 0, true, PHOENIX_FUSE);
export const PHOENIX_REACH = Math.hypot(PHX_END.x, PHX_END.z); // ~9.47 m from the throw to the pop
export const PHOENIX_RISE = PHX_END.y; // ~1.17 m above the throw height
// The star for a throw from `from` aimed toward `at`: always PHOENIX_REACH away.
export function phoenixStar(from, at) {
  const dx = at.x - from.x, dz = at.z - from.z, len = Math.hypot(dx, dz);
  const ux = len > 1e-6 ? dx / len : 0, uz = len > 1e-6 ? dz / len : 1;
  return { x: Math.round((from.x + ux * PHOENIX_REACH) * 100) / 100, z: Math.round((from.z + uz * PHOENIX_REACH) * 100) / 100 };
}
// The flight that lands on `target` (yaw solved like the game's kS).
function phoenixFlight(from, target, right) {
  const e = phoenixPoint({ x: 0, y: 0, z: 0 }, 0, right, PHOENIX_FUSE), d = Math.hypot(target.x - from.x, target.z - from.z);
  const yaw = Math.atan2(target.z - from.z, target.x - from.x) - Math.atan2(e.z, e.x), scale = d / (Math.hypot(e.x, e.z) || 1);
  // the curve's own rise, then eased to the chosen pop height so the line ends on the star
  const end = phoenixPoint(from, yaw, right, PHOENIX_FUSE, scale), lift = target.y - end.y;
  const point = (u) => { const q = phoenixPoint(from, yaw, right, u * PHOENIX_FUSE, scale); return { x: q.x, y: q.y + lift * u, z: q.z }; };
  return { at: point(1), fly: PHOENIX_FUSE, glow: 0.6, point };
}

// kayo-sim-v1: KAY/O's FLASH/drive as the game flies it (BiMsX6Xn __aimKyoFlight; VALORANT data): aimed at the star
// at 18 m/s, gravity x0.3, bounces (0.4 / 0.6, stops under 1 m/s) and pops 0.5 s after the first bounce, or 1.3 s
// (underhand 0.7 s) after the throw. The Creator only knows the thrower's floor (a round also has the map's walls).
export const KAYO = { speed: 18, gravity: 9.8 * 0.3, fuse: 1.3, fuseUnder: 0.7, afterBounce: 0.5 };
function kayoFlight(from, target, under, floorY) {
  const dx = target.x - from.x, dy = target.y - from.y, dz = target.z - from.z, L = Math.hypot(dx, dy, dz) || 1;
  let v = { x: dx / L * KAYO.speed, y: dy / L * KAYO.speed, z: dz / L * KAYO.speed }, p = { ...from }, t = 0, end = under ? KAYO.fuseUnder : KAYO.fuse, bounce = null;
  const pts = [{ ...p }], st = 1 / 120;
  while (t < end - 1e-9) {
    const h = Math.min(st, end - t); v.y -= KAYO.gravity * h;
    let n = { x: p.x + v.x * h, y: p.y + v.y * h, z: p.z + v.z * h };
    if (n.y <= floorY && v.y < 0) {
      n.y = floorY; v = { x: v.x * 0.4, y: -v.y * 0.4, z: v.z * 0.4 };
      if (Math.hypot(v.x, v.y, v.z) < 1) v = { x: 0, y: 0, z: 0 };
      if (bounce === null) { bounce = t + h; end = Math.min(end, bounce + KAYO.afterBounce); }
    }
    p = n; t += h; pts.push({ ...p });
  }
  return { at: { ...p }, fly: end, glow: 0.6, bounceAt: bounce, point: (u) => pts[Math.min(pts.length - 1, Math.round(u * (pts.length - 1)))] };
}

export function flashFlight(agent, from, target, curve, normal, opts = {}) {
  if (agent === "kayo") return kayoFlight(from, target, opts.under === true, opts.floorY ?? from.y - FLASH_THROW_Y);
  if (agent === "phoenix" || !agent) return phoenixFlight(from, target, opts.right !== false);
  const dx = target.x - from.x, dy = target.y - from.y, dz = target.z - from.z;
  if (agent === "yoru" && normal) {
    const f = yoruFlight(from, target, normal);
    return { at: f.at(f.total), fly: f.total, glow: 0.6, bounce: { ...target }, point: (u) => f.at(u * f.total) };
  }
  if (agent === "reyna") {
    const d = Math.hypot(dx, dy, dz) || 1, k = Math.min(d, REYNA_REACH) / d;
    const at = { x: from.x + dx * k, y: from.y + dy * k, z: from.z + dz * k };
    return { at, fly: 0.4, glow: 2, short: d > REYNA_REACH, point: (u) => ({ x: from.x + dx * k * u, y: from.y + dy * k * u, z: from.z + dz * k * u }) };
  }
  if (agent === "kayo") {
    const T = FLASH_FUSE, g = 9.8 * 0.7, vy = (dy + 0.5 * g * T * T) / T;
    return { at: { ...target }, fly: T, glow: 0.6, point: (u) => { const s = u * T; return { x: from.x + dx * u, y: from.y + vy * s - 0.5 * g * s * s, z: from.z + dz * u }; } };
  }
  // Phoenix and the rest: the map curve, rising to the pop height with a small arc.
  return { at: { ...target }, fly: agent === "phoenix" || !agent ? PHOENIX_FUSE : FLASH_FUSE, glow: 0.6, point: (u) => { const q = curve ? curve(u) : { x: from.x + dx * u, z: from.z + dz * u }; return { x: q.x, y: from.y + dy * u + Math.sin(Math.PI * u) * 0.8, z: q.z }; } };
}

// Only Omen in the Studio: the other agents' smokes didn't work as Studio smokes (10 Nov 2026).
// Older drills with another agent's smoke open as Omen (normalize below).
export const SMOKE_AGENTS = [["omen", "Omen"], ["cypher", "Cypher"]];
// The game's smokes (JQ in CnrSARj_.js): seconds at full size, how far the cloud's middle sits above
// where it lands, and its radius. Sight is blocked by a ball of that radius around the middle.
export const SMOKE_SPECS = {
  brimstone: { life: 19.25, lift: 0, radius: 4.1 }, omen: { life: 14.7, lift: 0.65, radius: 4.1 },
  astra: { life: 15, lift: 0, radius: 4.75 }, clove: { life: 13.5, lift: 0.65, radius: 4.1 },
  miks: { life: 16.25, lift: 0, radius: 4.1 }, jett: { life: 2.5, lift: 0.65, radius: 3.35 },
  cypher: { life: 6.4, lift: 0, radius: 3.35, height: 2.9, cylinder: true },
};
export const smokeSpec = (s) => SMOKE_SPECS[s.agent] || SMOKE_SPECS.omen;

// How well a bot shoots back. reaction: seconds from seeing you to the first shot;
// error: aim error in degrees; heads: whether it aims at your head (hard) or body/legs.
export const RANKS = [
  ["off", "Doesn't shoot", null],
  ["iron", "Iron", { reaction: [0.9, 1.1], error: 9, heads: false }],
  ["bronze", "Bronze", { reaction: [0.75, 0.9], error: 7, heads: false }],
  ["silver", "Silver", { reaction: [0.6, 0.75], error: 5.5, heads: false }],
  ["gold", "Gold", { reaction: [0.5, 0.62], error: 4.5, heads: false }],
  ["platinum", "Platinum", { reaction: [0.42, 0.52], error: 3.5, heads: true }],
  ["diamond", "Diamond", { reaction: [0.34, 0.44], error: 2.8, heads: true }],
  ["ascendant", "Ascendant", { reaction: [0.28, 0.36], error: 2.2, heads: true }],
  ["immortal", "Immortal", { reaction: [0.22, 0.3], error: 1.6, heads: true }],
  ["radiant", "Radiant", { reaction: [0.17, 0.23], error: 1.1, heads: true }],
];

// What a bot does. Each one is a card in the "Add" tray.
export const MOVES = {
  still: { label: "Stands still", short: "Holder", tip: "Stands on its spot and holds the angle." },
  strafe: { label: "Strafes left and right", short: "Strafer", tip: "A-D strafes on its spot, stopping at each end like a real player." },
  peek: { label: "Peeks out, then hides", short: "Peeker", tip: "Swings out from cover, A-D strafes at the peek spot, then goes back behind cover. Again and again." },
  bait: { label: "Waits for your aim", short: "Baiter", tip: "Stands still and holds fire until your crosshair touches another bot, then moves like a holder, peeker, runner, rusher or any other bot (you pick)." }, // baiter-v1
  cross: { label: "Runs across", short: "Runner", tip: "Runs from one point to another and disappears, then comes again." },
  patrol: { label: "Walks a route", short: "Rusher", tip: "Walks along a route you draw, stopping where you want." },
  orbit: { label: "Moves along a circular arc", short: "Orbit", tip: "Moves around a fixed center. Full circles loop; shorter arcs go back and forth." },
  copycat: { label: "Copies your recorded run", short: "Copycat", tip: "Record yourself moving from its spot (strafes, stops, crouches, jumps); it repeats that run and shoots at you." },
  hunter: { label: "Hunts you down", short: "Hunter", tip: "Runs in around walls and peeks you from spots you pick, a different way each time: spot, way in, peek move and what it does after (set Shoots back)." },
  mirror: { label: "Copies you live", short: "Mirror", tip: "Moves the way you move, right now: strafes, stops, crouches and jumps with you. Boxes and walls stop it, so it hides behind cover." },
};

// mirror-bot-v1 (27 Nov 2026): a Mirror bot copies your movement live during the round (game patch
// tools/patch-mirror-bot.cjs). Your movement is turned to the line from the bot to your start:
// mirrorSide "same" moves it the same way on your screen ("flip": the other way), mirrorDepth "toward"
// brings it toward you when you walk toward it ("away": it backs off). mirrorDelay: seconds behind you.
// mirrorReach: how far it goes for each metre you go.
export const MIRROR_DELAY = [0, 1], MIRROR_REACH = [0.5, 2];
export const MIRROR_MAX_SPEED = 14; // m/s: catches up after a wall, never teleports
// rush-bot-v1 (27 Nov 2026): a Hunter bot (move "hunter") runs to you around boxes and walls (game patch
// tools/patch-rush-bot.cjs), stops when it sees you within hunterHold metres and, with hunterJiggle > 0, A-D strafes
// that many metres while it holds. It knows built boxes / walls, the arena edges and the Aim Rush maps' cover
// (map-solids.js); on other maps it does not know the map's walls.
export const HUNTER_HOLD = [3, 60], HUNTER_JIGGLE = [0, 2]; // rush-push-v5: default fight range 10 m
// rush-peek-v8: hunterFight "peek" (wide peek once past the peek line, hunterPeek m in front of your start, then stand and
// shoot), true (swing + A-D, rush-fight-v4) or false (stands still while it shoots).
export const HUNTER_PEEK = [1, 30];
// rush-pose-v1 (30 Nov 2026): hunterPose, what a Hunter does with its body while it fights (game patch
// tools/patch-rush-pose.cjs): "stand", "crouch" (crouches whenever it stops to shoot), "jump" (jumps when the fight
// starts, then again every 0.6-1.6 s after landing) or "random" (crouch or jump, picked each fight). Not for Run in.
// hunter-jiggle-v1: hunterJiggle2, what a "wide peek once" Hunter does just before its wide swing (game patch
// tools/patch-rush-jiggle-peek.cjs): "none", "jiggle" (1-2 quick 0.6 m shoulder peeks first) or "random" (coin flip).
export const HUNTER_JIGGLE_PEEKS = [["none", "Wide only"], ["jiggle", "Jiggle first"], ["random", "Random"]];
export const HUNTER_POSES = [["stand", "Stand"], ["crouch", "Crouch"], ["jump", "Jump"], ["random", "Random"]];
// hunter-v2 (2 Dec 2026): the new Hunter (bot.hunterV 2). Each time it shows up it builds a run from the parts you tick:
// a way in (hunterVias, none = its own way, bent a bit each time), a peek spot (hunterDots, none = where it first sees you),
// a peek move, what it does after, how it stands while it shoots; never the same combination twice in a row.
// hunterChaos 0-100: how much timings, speeds, swing lengths and the way in vary. Game: tools/hunter-v2/game.js.
export const H2_MOVES = [["wide", "Wide swing", "Swings out wide past the corner, then shoots"], ["jiggle", "Jiggle first", "1-2 quick shoulder peeks to bait your shot, then the wide swing"], ["delay", "Waits first", "Waits behind the corner 0.3-2 s, then swings"], ["crouch", "Crouch peek", "Short swing, then crouches to shoot"], ["jump", "Jump peek", "Jumps as it swings out, keeps jumping while it shoots"], ["hold", "Just holds", "Stands on the spot and holds the angle"]];
export const H2_AFTER = [["hold", "Holds the angle", "Stays and shoots while it sees you"], ["repeek", "Falls back, re-peeks", "Shoots a moment (or until you shoot at it), backs into cover, comes back at another spot"], ["push", "Pushes you", "Shoots a moment, then runs at you with A-D swings"]];
export const H2_FIGHTS = [["stand", "Stand"], ["ad", "A-D"], ["crouch", "Crouch"], ["jump", "Jump"]];
export const H2_MAX_DOTS = 4, H2_MAX_VIAS = 3;
const h2pts = (a, max) => (Array.isArray(a) ? a.filter((p) => p && Number.isFinite(p.x) && Number.isFinite(p.z)).slice(0, max).map((p) => ({ x: p.x, z: p.z })) : []);
const h2list = (a, all, dflt) => { const ok = Array.isArray(a) ? a.filter((v) => all.some(([k]) => k === v)) : []; return ok.length ? ok : dflt; };
export const isHunter2 = (bot) => !!bot && bot.move === "hunter" && bot.hunterV === 2;
export function hunter2Parts(bot) {
  return {
    dots: h2pts(bot.hunterDots, H2_MAX_DOTS), vias: h2pts(bot.hunterVias, H2_MAX_VIAS),
    moves: h2list(bot.hunterMoves, H2_MOVES, ["wide"]), after: h2list(bot.hunterAfter, H2_AFTER, ["hold"]), fights: h2list(bot.hunterFights, H2_FIGHTS, ["stand"]),
    chaos: Math.max(0, Math.min(100, Number.isFinite(bot.hunterChaos) ? bot.hunterChaos : 50)) / 100,
  };
}
// An old Hunter as a new one (Creator "Switch to the new Hunter"): its stop spot / fight style carried over.
export function toHunter2(bot) {
  const f = bot.hunterFight;
  Object.assign(bot, {
    hunterV: 2, hunterDots: bot.hunterStop ? [{ ...bot.hunterStop }] : [], hunterVias: [],
    hunterMoves: f === "peek" ? (bot.hunterJiggle2 === "jiggle" ? ["jiggle"] : bot.hunterJiggle2 === "random" ? ["wide", "jiggle"] : ["wide"]) : ["hold"],
    hunterAfter: f === "rush" ? ["push"] : ["hold"],
    hunterFights: f === true ? ["ad"] : bot.hunterPose === "crouch" ? ["crouch"] : bot.hunterPose === "jump" ? ["jump"] : bot.hunterPose === "random" ? ["crouch", "jump"] : ["stand"],
    hunterChaos: 50,
  });
  return bot;
}

// Copycat recordings: the longest run you can record, and how many samples a second are kept.
export const RECORD_SECONDS = 30;
export const TRACK_HZ = 30;
export const PLAYBACKS = [["loop", "Loop"], ["once", "Once, then stand"], ["pingpong", "Back and forth"]];

export const SPEEDS = { walk: 2.97, run: 5.4 };
export const ARMOR = [[100, "No armor (100)"], [125, "Light armor (125)"], [150, "Heavy armor (150)"]];
export const TARGET_SIZES = { small: 0.12, medium: 0.2, large: 0.32 };
// dot-bots-v1 (19 Nov 2026): a bot can be a dot (form "dot"): it moves exactly like the bot (strafe, peek, routes,
// copycat runs) but its body is one ball of the target size, floating dotHeight metres above the floor, in the
// arena's target color. One hit kills it; it never shoots. The game needs no patch: the ball is a "sphere" body and
// its spawner / route / run is lifted by the height (spawner groundSnap off). See liftDots() in compile.
export const DOT_HEIGHT = 1.6; // your eye height: a straight shot from the start hits it, like a standing bot's head
export const isDot = (bot) => bot && bot.form === "dot";
export const dotRadius = (bot) => TARGET_SIZES[bot.dotSize] || TARGET_SIZES.medium;
// dot-color-v1 (3 Dec 2026): a dot can have its own color (bot.dotColor '#rrggbb'); otherwise the drill's Targets color.
export const dotColor = (drill, bot) => /^#[0-9a-f]{6}$/i.test(bot?.dotColor || '') ? bot.dotColor.toLowerCase() : targetColor(drill);
// dot-bots-v2: a Dot card of its own (still or strafing). Dropped near a wall it sticks to the wall's face (dotWallSnap),
// with wall: { x, z } = the way the face points; it then faces out of the wall, so a strafing dot moves along it.
export function newDot(at) {
  // dot-body-hp-v1 (4 Dec 2026): new dots have 150 HP and take body damage (Vandal 40 = 4 hits); saved dots keep theirs.
  return Object.assign(newBot("still", at), { form: "dot", shoots: "off", width: 2, wall: null, dotHp: 150 });
}
// The nearest wall face within reach of (x, z): built walls and boxes (and windows / doors / pillars as boxes) whose
// height covers `y`, and the arena's boundary walls. Returns { x, z, normal: { x, z } } with the dot's middle just
// off the face, or null.
export function dotWallSnap(drill, x, z, y, radius, reach = 0.6) {
  let best = null;
  const take = (dist, px, pz, nx, nz) => { if (dist <= reach && (!best || dist < best.dist)) best = { dist, x: px + nx * (radius + 0.02), z: pz + nz * (radius + 0.02), normal: { x: nx, z: nz } }; };
  for (const it of drill.items) {
    if (it.invisible || !(it.kind === "wall" || (it.kind === "block" && ["box", "floor", "pillar", "window", "door"].includes(it.shape)))) continue;
    const w = it.kind === "wall" ? it.length : it.w, d = it.kind === "wall" ? (Number.isFinite(it.depth) ? it.depth : 0.3) : it.shape === "pillar" ? it.w : it.d;
    const hgt = it.kind === "wall" ? it.height : it.h, base = (it.y || 0) + (it.lift || 0);
    if (Number.isFinite(y) && (y < base - 0.1 || y > base + (hgt || 0) + 0.1)) continue;
    const a = ((it.turn || 0) * Math.PI) / 180, c = Math.cos(a), s = Math.sin(a);
    // world -> local (inverse of x = cx + lx*c + lz*s, z = cz - lx*s + lz*c)
    const dx = x - it.x, dz = z - it.z, lx = dx * c - dz * s, lz = dx * s + dz * c, hw = w / 2, hd = d / 2;
    if (Math.abs(lx) > hw + reach || Math.abs(lz) > hd + reach) continue;
    const toWorld = (px, pz) => ({ x: it.x + px * c + pz * s, z: it.z - px * s + pz * c });
    const faces = [[hw, 0, 1, 0], [-hw, 0, -1, 0], [0, hd, 0, 1], [0, -hd, 0, -1]];
    for (const [fx, fz, nx, nz] of faces) {
      const along = nx ? Math.abs(lz) <= hd + 0.01 : Math.abs(lx) <= hw + 0.01;
      if (!along) continue;
      const dist = nx ? Math.abs(lx - fx) : Math.abs(lz - fz);
      const p = nx ? toWorld(fx, Math.max(-hd, Math.min(hd, lz))) : toWorld(Math.max(-hw, Math.min(hw, lx)), fz);
      const n = { x: nx * c + nz * s, z: -nx * s + nz * c };
      take(dist, p.x, p.z, n.x, n.z);
    }
  }
  if (arenaWallHeight(drill) > 0 && drill.place === "range") {
    const r = arenaRect(drill);
    take(Math.abs(x - r.x0), r.x0, z, 1, 0); take(Math.abs(r.x1 - x), r.x1, z, -1, 0);
    take(Math.abs(z - r.z0), x, r.z0, 0, 1); take(Math.abs(r.z1 - z), x, r.z1, 0, -1);
  }
  if (!best) return null;
  const q = (v) => Math.round(v * 1000) / 1000;
  return { x: q(best.x), z: q(best.z), normal: { x: q(best.normal.x), z: q(best.normal.z) } };
}
export const DOT_MAX_HEIGHT = 30; // dot-bots-v4: as high as the tallest wall you can build
export const dotHeight = (bot) => Math.max(0.2, Math.min(DOT_MAX_HEIGHT, Number.isFinite(bot.dotHeight) ? bot.dotHeight : DOT_HEIGHT));

// Bumped whenever compile() changes what it writes; the Studio re-saves older drills.
export const COMPILER = 35; // 35: circular arc movement; 34: configurable arrival shooting chance for peekers; 33: crossing and RUSH support live or fixed facing; 32: peekers and strafers face the live player even without a shooter; 31: hold peekers use arrival combat; shooting never extends route pauses; 30: finish the peek approach, optional arrival burst, then A-D stop-shoot; 29: A-D follows the live player direction; 28: random zones pick a new hidden point on each turn; 27: ad-custom-v1 (Custom A-D: time-random turns for Strafer, Peeker, Hunter) // 26: Rushers with random spots show up (rusher-spots-v1); 25: random turns may repeat the last bot (repeat); 24: taking turns with Pause 0 has no random extra; 23: random player starts (playerSpawns); 22: per-spot peek strafe width, copycat with spots starts at round start; 21: Studio smokes are always Omen; 20: peeker strafe width (peekWidth) and "random" strafe-or-hold at the peek (dispatcher route groups, aim-dispatch-group in BiMsX6Xn.js); 19: a peeker with its own dispatcher (random wait/spots) waits back-after after a kill; 18: flashing/once peekers wait their own back-after time after a kill; // 16: Unpredictable strafe taps / full speed, crouch "Only when fully stopped"; 17: Yoru flash bounce surface (normal)
export const DEFAULT_JUMP_HEIGHT = 1.15;

let counter = 0;
export const newId = (prefix) => `${prefix}-${Date.now().toString(36)}-${(counter++).toString(36)}`;

export function newDrill(place = "range") {
  return {
    v: 1,
    name: "My drill",
    note: "",
    place,
    rangeSize: "medium",
    arenaTheme: "charcoal",
    start: { x: 0, y: 0, z: 8, facing: 0 },
    round: { goal: "score", time: 60, par: 0, weapon: "vandal", auto: true, move: false, die: false, ammo: false, order: "together", atOnce: 1, gap: 1 },
    items: [],
  };
}

// studio-respawn-zero-v1 (17 Nov 2026): "Comes back after" can be 0. Every respawn gets up to 0.3 s random extra,
// except at 0, which means right away (no extra, no 0.2 s floor).
const backSpread = (t) => (t > 0 ? 0.3 : 0);

// bait-peeker-v1: a Bait peeker is a peeker (move "peek") with bait: true; its crosshairTrigger (mode "hold")
// keeps it behind cover until you aim at crosshairTrigger.target. botKind() is the type shown in the Studio.
export const botKind = (b) => (b && b.bait ? "bait" : b && b.move); // baiter-v1: a Baiter keeps the move it acts like
export function baitTrigger(target) {
  return { target: target || null, mode: "hold", zone: "any", coneDeg: 0, requireSight: true, dwell: 0, delay: 0, resetOnLeave: true, repeatable: true, holdShooter: true };
}
// The compiled trigger for the game: aiming at any of the target's actors (its random spots too).
function compileCrosshair(ct, drill) {
  if (!ct || !ct.target) return null;
  const i = drill.items.findIndex((it) => it.id === ct.target);
  if (i < 0) return null;
  const k = i + 1;
  const dwell = r2(Math.max(0, Math.min(10, Number(ct.dwell) || 0)));
  const cdelay = r2(Math.max(0, Math.min(10, Number(ct.delay) || 0)));
  return {
    targets: [`actor-${k}`, ...Array.from({ length: 63 }, (_, v) => `actor-${k}-spot${v + 2}`)],
    zone: ct.zone || "any",
    coneDeg: r2(Math.max(0, Math.min(90, Number(ct.coneDeg) || 0))),
    requireSight: ct.requireSight !== false,
    dwell: [dwell, dwell],
    delay: [cdelay, cdelay],
    resetOnLeave: ct.resetOnLeave !== false,
    repeatable: ct.repeatable !== false,
    holdShooter: !!ct.holdShooter,
  };
}
export function newBot(move, at) {
  const bait = move === "bait"; // bait-peeker-v1
  if (bait) move = "peek";
  const bot = {
    id: newId("bot"), kind: "bot", move, x: at.x, y: at.y, z: at.z,
    look: "phoenix", weapon: "", crouch: false, form: "person", dotSize: "medium", dotHeight: DOT_HEIGHT, wall: null, shoots: "off", hp: 150, back: true, backAfter: 1.5,
    speed: "run", speedScale: null, width: 3, wait: 1.2, delay: 0, orbitRadius: 4, orbitArc: 360, orbitStart: 0, orbitClockwise: true, orbitFacing: "player", peekStrafe: true, peekShootChance: 50, coverWait: 1, unpredictable: false,
    // peekStrafe (peekers): true strafes A-D at the peek, false holds still, "random" picks one each time it
    // comes out. peekWidth: how wide that A-D strafe is (metres, end to end).
    peekWidth: PEEK_WIDTH, adTurn: move === 'peek' ? [0.06, 0.14] : move === 'hunter' ? [0.25, 0.5] : [0.2, 0.45], adPause: [0.05, 0.2], adBurst: 0, adBurstTaps: 4, adHold: 0, adHoldMin: 0.4, adHoldMax: 1, peekAd: false, hunterAdCustom: false,
    // spots: extra places it can show up instead ({ x, y, z, route? }), one picked at random each time.
    // randomWait (peekers): 0 to this many extra seconds behind cover, different every peek.
    spots: [], randomWait: 0,
    // zone (holders, strafers, peekers): it shows up anywhere inside a w x d metre area (w across
    // your view, d toward you) around its spot - a peeker's peek spot - never at a point you placed.
    zone: { on: false, w: 6, d: 2, turn: 0 },
    // tradeOf: id of another bot; this one shows up only when you kill that one, tradeMin-tradeMax
    // seconds later (a trade), once per kill. null: shows up with the round / its trigger line.
    // tradeStart: a trade that is also there when the round starts (so a ring of trades can begin).
    // tradeStartMin/Max: when that first appearance comes, seconds into the round (random between).
    tradeOf: null, tradeMin: 0.3, tradeMax: 1, tradeStart: false, tradeStartMin: 0, tradeStartMax: 0,
    hitSlow: false, jump: false, jumpHeight: DEFAULT_JUMP_HEIGHT, jumpMin: 1.5, jumpMax: 3,
    // crouchStill: occasional crouches start only once the bot has fully stopped (a strafer stays stopped until it stands up).
    crouchRandom: false, crouchStill: true, crouchMin: 0.5, crouchMax: 1.2, crouchGapMin: 2, crouchGapMax: 4,
    facing: null, // null: turns to face you; a number: always faces that way (game yaw, degrees)
    peekFacing: null, // peek-facing-v1: the same for a peeker (its own field)
    flash: { on: false, agent: "phoenix", curve: "right", wait: 1, height: 2.2, at: 1, target: null, bounce: "wall" }, // bounce: Yoru only, "wall" | "floor"
    // trigger: null (shows up with the round) or { a: {x, z}, b: {x, z} }: a line on the map;
    // the bot shows up `delay` seconds after you cross it.
    trigger: null,
    crosshairTrigger: null,
    bait: false, // bait-peeker-v1
  };
  if (move === "peek") bot.route = [{ x: at.x - 2, y: at.y, z: at.z, wait: 0 }, { x: at.x, y: at.y, z: at.z, wait: 1.2 }];
  if (move === "cross") bot.route = [{ x: at.x - 4, y: at.y, z: at.z, wait: 0 }, { x: at.x + 4, y: at.y, z: at.z, wait: 0 }];
  if (move === "patrol") bot.route = [{ x: at.x, y: at.y, z: at.z, wait: 0 }, { x: at.x, y: at.y, z: at.z + 5, wait: 1 }];
  if (move === "peek" || move === "cross" || move === "patrol") Object.assign(bot, { x: bot.route[0].x, y: bot.route[0].y, z: bot.route[0].z });
  // track: the recorded run (see trackFromTake), null until you record one.
  // fireWhen "mine": shoots only in the moments you fired while recording, without stopping;
  // "sees": stops and shoots as soon as it sees you, like the other bots.
  Object.assign(bot, { track: null, playback: "loop", replaySpeed: 1, mirror: false, randomStart: false, fireWhen: "mine" });
  if (move === "copycat") bot.shoots = "gold";
  if (bait) Object.assign(bot, { bait: true, crosshairTrigger: baitTrigger(null) }); // bait-peeker-v1
  Object.assign(bot, { mirrorSide: "same", mirrorDepth: "toward", mirrorDelay: 0, mirrorReach: 1, hunterHold: 10, hunterJiggle: 0, hunterFight: "peek", hunterPeek: 5, hunterLine: null, hunterPose: "stand", hunterJiggle2: "none", hunterStop: null,
    hunterDots: [], hunterVias: [], hunterMoves: ["wide", "jiggle", "delay"], hunterAfter: ["hold", "repeek"], hunterFights: ["stand", "ad"], hunterChaos: 50 });
  if (move === "hunter") { bot.shoots = "gold"; bot.hunterV = 2; } // hunter-v2: new Hunters are the new kind
  return bot;
}

// Fills in settings added after a drill was saved, so older drills open with every option.
export function normalize(drill) {
  // Older dark presets used Plain to hide a heavy tile pattern. Replace their
  // bright helper overlay once; newly chosen Plain remains genuinely plain.
  if ((drill.compiled || 0) < 6 && drill.arenaTheme !== 'original' && drill.floorSurface === 'plain') drill.floorSurface = 'tile';
  // Retain old flat/grid choices, collapse decorative surfaces to the grid,
  // and preserve custom colors on individual building pieces.
  if (drill.arenaTheme === 'original') {
    drill.floorSurface ||= 'plain'; drill.wallSurface ||= 'plain';
  }
  drill.arenaTheme = darkArena(drill) ? 'charcoal' : 'light';
  for (const key of ['floorSurface', 'wallSurface']) if (drill[key] === 'stone') drill[key] = 'tile';
  for (const item of drill.items) if (item.kind === 'smoke' && !SMOKE_AGENTS.some(([a]) => a === item.agent)) item.agent = 'omen';
  for (const item of drill.items) if (item.kind === 'wall' || item.kind === 'block') {
    if (item.surface === 'stone') item.surface = 'tile';
    if (!/^#[0-9a-f]{6}$/i.test(item.surfaceColor || '')) delete item.surfaceColor;
  }
  for (const it of drill.items) {
    if (it.kind !== "bot") continue;
    // bait-peeker-v1: a peeker that held still until you aimed (Shows up > When I aim at a bot > Hold & swing)
    // is now a Bait peeker.
    if (it.bait === undefined && it.crosshairTrigger && (it.crosshairTrigger.mode || "hold") === "hold") it.bait = true;
    const fresh = newBot(it.move, it);
    for (const k of ["spots", "randomWait", "zone", "tradeOf", "tradeMin", "tradeMax", "tradeStart", "tradeStartMin", "tradeStartMax", "peekStrafe", "peekWidth", "peekFacing", "peekShootChance", "orbitRadius", "orbitArc", "orbitStart", "orbitClockwise", "orbitFacing", "speedScale", "form", "dotSize", "dotHeight", "wall", "coverWait", "flash", "unpredictable", "adTurn", "adPause", "adBurst", "adBurstTaps", "adHold", "adHoldMin", "adHoldMax", "peekAd", "hunterAdCustom", "hitSlow", "jump", "jumpHeight", "jumpMin", "jumpMax", "crouchRandom", "crouchStill", "crouchMin", "crouchMax", "crouchGapMin", "crouchGapMax",
      "track", "playback", "replaySpeed", "mirror", "randomStart", "fireWhen", "trigger", "crosshairTrigger", "bait", "mirrorSide", "mirrorDepth", "mirrorDelay", "mirrorReach", "hunterHold", "hunterJiggle", "hunterFight", "hunterPeek", "hunterLine", "hunterPose", "hunterJiggle2", "hunterStop", "hunterDots", "hunterVias", "hunterMoves", "hunterAfter", "hunterFights", "hunterChaos"]) if (it[k] === undefined) it[k] = fresh[k];
  }
  return drill;
}

// drill-locks-v1: agents a drill can lock (agent-picker.js list; "none" = no agent / no abilities).
export const LOCK_AGENTS = ["none", "jett", "neon", "chamber", "reyna", "iso", "raze", "cypher"];

export const newTargets = (at) => ({
  id: newId("tz"), kind: "targets", x: at.x, y: at.y, z: at.z, lift: 1.6, width: 6, height: 2.5,
  count: 1, size: "medium", vanish: 0, motion: "still", color: "#2fe0c8",
});
export const newWall = (at) => ({ id: newId("wall"), kind: "wall", x: at.x, y: at.y, z: at.z, length: 4, height: 2, turn: 0 });
// Invisible wall: blocks walking (you and bots) but not sight or bullets.
export const newBarrier = (at) => ({ ...newWall(at), id: newId("air"), invisible: true, length: 6, height: 4 });

// ---------- structures you build (Build tray) ----------
// w: width (left-right), d: depth (front-back), h: height, lift: how far the bottom is above
// the floor it stands on, turn: degrees. Ramps and stairs go up toward their front (+d side).
export const BLOCK_SHAPES = {
  box: { label: "Box", tip: "A crate or block to stand on or hide behind.", w: 2, d: 2, h: 1.2, lift: 0, color: "#8a7356" },
  floor: { label: "Floor", tip: "A flat platform, raised off the ground. Climb it with a ramp or stairs.", w: 6, d: 6, h: 0.3, lift: 2, color: "#6b7280" },
  ramp: { label: "Ramp", tip: "A slope up to a higher floor.", w: 3, d: 6, h: 2.3, lift: 0, color: "#7a8190" },
  stairs: { label: "Stairs", tip: "Steps up to a higher floor.", w: 2.5, d: 5, h: 2.3, lift: 0, color: "#7a8190" },
  window: { label: "Window wall", tip: "A wall with a window to shoot through.", w: 4, d: 0.3, h: 3, lift: 0, color: "#59606b" },
  door: { label: "Door wall", tip: "A wall with a doorway to walk through.", w: 4, d: 0.3, h: 3, lift: 0, color: "#59606b" },
  pillar: { label: "Pillar", tip: "A round column.", w: 1, d: 1, h: 3, lift: 0, color: "#9aa1ae" },
  room: { label: "Room", tip: "Four walls, floor and roof; one side left open.", w: 6, d: 6, h: 3, lift: 0, color: "#59606b" },
  // floor-marks-v1 (2 Dec 2026): flat marks painted on the floor. No collision: you, bots and bullets pass through.
  paint: { label: "Paint", tip: "Colors part of the floor. Flat: it doesn't raise the ground.", w: 4, d: 4, h: 0.02, lift: 0, color: "#3ba55c" },
  arrow: { label: "Arrow", tip: "An arrow painted on the floor to show a direction.", w: 1.2, d: 3, h: 0.02, lift: 0, color: "#ffd84a" },
  // studio-hold-dot-v1: like Counter Raze Ult's dot. Nothing in the game is built for it (rules.holdDot instead).
  holddot: { label: "Hold dot", tip: "Bots and the round timer wait until you hold your crosshair on this dot. Red: keep holding. Green: go.", w: 0.3, d: 0.3, h: 0.02, lift: 0, color: "#ff3b30" },
};
export const MARK_SHAPES = ["paint", "arrow", "holddot"];
export const FLOOR_MARK_TOOLS = ["paint", "arrow"];
export const isMark = (b) => !!b && b.kind === "block" && MARK_SHAPES.includes(b.shape);
export const markColor = (b) => /^#[0-9a-f]{6}$/i.test(b.surfaceColor || "") ? b.surfaceColor : b.color || BLOCK_SHAPES[b.shape].color;
const MARK_THICK = 0.02;
// floor-marks-v2: Paint shapes (rect / circle / ring) and marks on walls (b.wall: stands up, faces out along +z;
// b.wallHeight = middle above the floor; arrows there point b.arrowDir up / down / left / right).
export const PAINT_SHAPES = [["rect", "Rectangle"], ["circle", "Circle"], ["ring", "Ring"]];
export const ARROW_DIRS = [["up", "Up"], ["down", "Down"], ["left", "Left"], ["right", "Right"]];
export const paintShape = (b) => (PAINT_SHAPES.some(([k]) => k === b.paintShape) ? b.paintShape : "rect");
export const isRound = (b) => b.shape === "paint" && paintShape(b) !== "rect";
export const markOnWall = (b) => b.wall === true;
// Stands up (in a wall's plane): marks on walls, and the hold dot always.
export const markUpright = (b) => b.wall === true || b.shape === "holddot";
export const markWallHeight = (b) => (Number.isFinite(b.wallHeight) ? Math.max(0.05, Math.min(30, b.wallHeight)) : b.shape === "holddot" ? 1.6 : 1.5);
export const HOLD_DOT = { deg: 1.5, ready: 0.2 };
export const holdDeg = (b) => (Number.isFinite(b.holdDeg) ? Math.max(0.3, Math.min(10, b.holdDeg)) : HOLD_DOT.deg);
export const holdReady = (b) => (Number.isFinite(b.holdReady) ? Math.max(0, Math.min(5, b.holdReady)) : HOLD_DOT.ready);
// studio-hold-dot-v2: keep holding through a random wait, dot before every bot, how long green stays.
const holdSec = (v) => (Number.isFinite(v) ? Math.max(0, Math.min(10, Math.round(v * 100) / 100)) : 0);
export const holdWait = (b) => { const lo = holdSec(b.holdWaitMin); return [lo, Math.max(lo, holdSec(b.holdWaitMax))]; };
// hold-dot-pairs-v1 (2 Dec 2026): a hold dot can have its own bot (holdBot = bot id). That bot comes exactly
// holdLead s after the dot turns green, every rep: the game keeps the drill clock still for the lead (rules.holdDot.lead)
// and the bot itself gets no delays of its own (holdSyncDrill). The dot then always comes back before it (every).
export const HOLD_LEAD = 0.3;
export const holdLead = (b) => (Number.isFinite(b.holdLead) ? Math.max(0, Math.min(2, Math.round(b.holdLead * 100) / 100)) : HOLD_LEAD);
export const HOLD_BOT_MOVES = [["still", "Holder", "Stands in the angle and shows up there"], ["peek", "Peeker", "Comes out from behind cover"], ["strafe", "Strafer", "Shows up and strafes left and right"]];
export function holdPair(drill) {
  const dot = drill.items.find((i) => i.kind === "block" && i.shape === "holddot");
  const bot = dot && dot.holdBot ? drill.items.find((i) => i.kind === "bot" && i.id === dot.holdBot) : null;
  return dot && bot ? { dot, bot } : null;
}
function holdSyncDrill(drill) {
  const pair = holdPair(drill);
  if (!pair) return drill;
  const sync = { delay: 0, back: true, backAfter: 0.05, holdSync: true, tradeOf: null, tradeStart: false, trigger: null, randomWait: 0 };
  return { ...drill, items: drill.items.map((i) => (i === pair.bot ? { ...i, ...sync } : i)) };
}
export const holdGreen = (b) => (b.holdGreen === "bot" || b.holdGreen === "short" ? b.holdGreen : "always"); // default: stays (user, 2 Dec)
// floor-marks-v3: a wall arrow's angle, clockwise from up as you look at the wall (old arrowDir kept working).
export const wallArrowAngle = (b) => Number.isFinite(b.wallAngle) ? ((b.wallAngle % 360) + 360) % 360 : ({ up: 0, right: 90, down: 180, left: 270 })[b.arrowDir] ?? 0;
export const ringWidth = (b) => Math.max(0.05, Math.min(Math.max(0.1, b.w) / 2, Number.isFinite(b.ringWidth) ? b.ringWidth : 0.3));
// The mark's pieces around its middle. Floor: in the floor plane (x across, z along; +z is the arrow's tip), rotY
// turns a piece. Wall: in the wall plane (x across, y up), no turned pieces (the game only turns blocks around y),
// so round shapes and arrow heads are built from thin strips.
export function markParts(b) {
  const w = Math.max(0.1, b.w), d = isRound(b) || b.shape === "holddot" ? w : Math.max(0.1, b.d), t = MARK_THICK / 2, wall = markUpright(b);
  // (u, v): across / along in the mark's plane; hu, hv half sizes.
  const flat = (u, v, hu, hv, rotY = 0, shape = "box") => wall
    ? { shape, center: { x: u, y: v, z: 0 }, half: { x: hu, y: hv, z: t }, rotY: 0 }
    : { shape, center: { x: u, y: 0, z: v }, half: { x: hu, y: t, z: hv }, rotY };
  const R = w / 2;
  if (b.shape === "paint" || b.shape === "holddot") {
    const kind = b.shape === "holddot" ? "circle" : paintShape(b);
    if (kind === "rect") return [flat(0, 0, w / 2, d / 2)];
    const rw = kind === "ring" ? ringWidth(b) : R, Ri = R - rw;
    if (!wall) {
      if (kind === "circle") return [flat(0, 0, R, R, 0, "cylinder")];
      const n = Math.max(16, Math.min(64, Math.round(R * 12))), seg = (2 * Math.PI * (R - rw / 2)) / n * 1.08, out = [];
      for (let i = 0; i < n; i++) { const a = (i / n) * 2 * Math.PI, rm = R - rw / 2; out.push(flat(Math.sin(a) * rm, Math.cos(a) * rm, seg / 2, rw / 2, a)); }
      return out;
    }
    const rows = Math.max(12, Math.min(48, Math.round(w * 10))), hgt = w / rows, out = [];
    for (let i = 0; i < rows; i++) {
      const v = -R + hgt * (i + 0.5), near = Math.max(0, Math.abs(v) - hgt / 2);
      const co = Math.sqrt(Math.max(0, R * R - near * near));
      if (kind === "circle" || near >= Ri) { out.push(flat(0, v, co, hgt / 2)); continue; }
      const ci = Math.sqrt(Math.max(0, Ri * Ri - (Math.abs(v) + hgt / 2) ** 2)), half = Math.max(0.01, (co - ci) / 2);
      out.push(flat(-(ci + co) / 2, v, half, hgt / 2), flat((ci + co) / 2, v, half, hgt / 2));
    }
    return out;
  }
  // Arrow: shaft + head, tip at +v.
  const th = Math.max(0.05, w * 0.3), hl = Math.min(d * 0.6, w * 0.7);
  if (!wall) {
    const tip = d / 2 - th / 2, shaftEnd = tip - th * 0.5, parts = [flat(0, (-d / 2 + shaftEnd) / 2, th / 2, (shaftEnd + d / 2) / 2)];
    for (const sgn of [-1, 1]) {
      const ex = sgn * (w / 2 - th / 2), ez = tip - hl, dx = ex, dz = ez - tip;
      parts.push(flat(ex / 2, (tip + ez) / 2, th / 2, (Math.hypot(dx, dz) + th) / 2, Math.atan2(dx, dz)));
    }
    return parts;
  }
  // Wall: the arrow (shaft + head) turned by its angle, filled with thin horizontal strips (scanlines).
  const base = d / 2 - hl, ang = (wallArrowAngle(b) * Math.PI) / 180, ca = Math.cos(ang), sa = Math.sin(ang);
  const turn = ([u, v]) => [u * ca + v * sa, -u * sa + v * ca];
  const polys = [[[-th / 2, -d / 2], [th / 2, -d / 2], [th / 2, base + 0.01], [-th / 2, base + 0.01]], [[-w / 2, base], [w / 2, base], [0, d / 2]]].map((q) => q.map(turn));
  const vs = polys.flat().map((q) => q[1]), v0 = Math.min(...vs), v1 = Math.max(...vs);
  const rows = Math.max(24, Math.min(80, Math.round((v1 - v0) * 20))), rh = (v1 - v0) / rows, out = [];
  for (let i = 0; i < rows; i++) {
    const vc = v0 + rh * (i + 0.5), spans = [];
    for (const q of polys) {
      let lo = Infinity, hi = -Infinity;
      for (let k = 0; k < q.length; k++) {
        const [ua, va] = q[k], [ub, vb] = q[(k + 1) % q.length];
        if ((va - vc) * (vb - vc) > 0 || va === vb) continue;
        const u = ua + ((vc - va) / (vb - va)) * (ub - ua); lo = Math.min(lo, u); hi = Math.max(hi, u);
      }
      if (hi > lo) spans.push([lo, hi]);
    }
    spans.sort((x, y) => x[0] - y[0]);
    const merged = [];
    for (const sp of spans) { const last = merged[merged.length - 1]; if (last && sp[0] <= last[1]) last[1] = Math.max(last[1], sp[1]); else merged.push([...sp]); }
    for (const [lo, hi] of merged) out.push(flat((lo + hi) / 2, vc, Math.max(0.01, (hi - lo) / 2), rh / 2 + 0.002));
  }
  return out;
}
// The game blocks for a mark: one thin block per piece, no collision. Arrows sit a bit above paint.
export function markBlocks(b, id, baseY) {
  const main = gameBlock(b, id, baseY), a = main.rotationY, c = Math.cos(a), s = Math.sin(a);
  return markParts(b).map((p, i) => ({
    ...main, id: i ? `${id}-${i}` : id, shape: p.shape, rotationY: r2(a + p.rotY),
    position: pos(main.position.x + p.center.x * c + p.center.z * s, main.position.y + p.center.y, main.position.z - p.center.x * s + p.center.z * c),
    size: pos(p.half.x * 2, p.half.y * 2, p.half.z * 2),
  }));
}
export const BLOCK_COLORS = [["#6b7280", "Concrete"], ["#3a4049", "Dark"], ["#8a7356", "Wood"], ["#b9a27a", "Sand"], ["#9aa1ae", "Light"], ["#7a2f36", "Red"], ["#2b6f68", "Teal"]];

export function newBlock(shape, at) {
  const s = BLOCK_SHAPES[shape];
  return { id: newId("blk"), kind: "block", shape, x: at.x, y: at.y, z: at.z, w: s.w, d: s.d, h: s.h, lift: s.lift, turn: 0, color: s.color, open: "front" };
}

// studio-air-floor: a Floor piece nobody sees. You and the bots stand on it; bullets and sight pass through.
export const newAirFloor = (at) => ({ ...newBlock("floor", at), id: newId("airfl"), invisible: true, color: "#7fd8ff" });

const OPEN_FACE = { front: "pz", back: "nz", left: "nx", right: "px" };

// The game block for a structure (center position, size, rotation, shape details).
export function gameBlock(b, id, baseY) {
  if (isMark(b)) {
    const w = Math.max(0.1, b.w), d = isRound(b) || b.shape === "holddot" ? w : Math.max(0.1, b.d), common = { id, shape: "box", rotationY: r2(rad(b.turn || 0)), color: markColor(b), collidable: false, bulletCollidable: false };
    // floor-marks-v2: on a wall it stands up (d = how tall), its back 1 cm off the wall face.
    if (markUpright(b)) return { ...common, position: pos(b.x, baseY + markWallHeight(b), b.z), size: pos(w, d, MARK_THICK) };
    const top = baseY + (b.shape === "arrow" ? 0.04 : 0.02); // floor-marks-v1
    return { ...common, position: pos(b.x, top - MARK_THICK / 2, b.z), size: pos(w, MARK_THICK, d) };
  }
  const shape = { box: "box", floor: "box", ramp: "ramp", stairs: "stairs", window: "opening", door: "opening", pillar: "cylinder", room: "hollow" }[b.shape];
  const w = Math.max(0.05, b.w), h = Math.max(0.05, b.h), d = Math.max(0.05, b.d); // studio-free-size
  const block = {
    id, shape, position: pos(b.x, baseY + (b.lift || 0) + h / 2, b.z), rotationY: r2(rad(b.turn || 0)),
    size: pos(b.shape === "pillar" ? w : w, h, b.shape === "pillar" ? w : d), color: b.color || "#6b7280", collidable: true,
  };
  if (b.shape === "stairs") block.steps = Math.max(2, Math.min(400, Math.round(h / 0.25)));
  // Keep the default opening proportions as the whole window wall is resized.
  if (b.shape === "window") block.hole = { width: r2(w * .75), height: r2(h * .4), offsetX: 0, offsetY: r2(h / 30) };
  if (b.shape === "door") { const dh = r2(h * (2.2 / 3)); block.hole = { width: r2(w * .35), height: dh, offsetX: 0, offsetY: r2((dh - h) / 2) }; }
  if (b.shape === "room") { block.thickness = 0.3; if (b.open && b.open !== "none") block.openFaces = [OPEN_FACE[b.open]]; }
  return block;
}

// Heights you can stand on at (x, z) on top of structures (excluding `skipId`).
export function structureTops(items, x, z, skipId) {
  const tops = [];
  for (const b of items) {
    if (b.kind !== "block" || b.id === skipId || b.shape === "window" || b.shape === "door" || b.shape === "room" || isMark(b)) continue;
    const a = rad(b.turn || 0), c = Math.cos(a), s = Math.sin(a);
    const dx = x - b.x, dz = z - b.z;
    const lx = dx * c - dz * s, lz = dx * s + dz * c;
    const bottom = (b.y || 0) + (b.lift || 0);
    if (b.shape === "pillar") { if (Math.hypot(lx, lz) <= b.w / 2) tops.push(bottom + b.h); continue; }
    if (Math.abs(lx) > b.w / 2 || Math.abs(lz) > b.d / 2) continue;
    const f = lz / b.d + 0.5; // 0 at the low (back) end, 1 at the high (front) end
    if (b.shape === "ramp") tops.push(bottom + b.h * f);
    else if (b.shape === "stairs") { const n = Math.max(2, Math.round(b.h / 0.25)); tops.push(bottom + (b.h * Math.min(n, Math.ceil(f * n))) / n); }
    else tops.push(bottom + b.h);
  }
  return tops.map((y) => Math.round(y * 100) / 100);
}
// height: metres it floats above the floor (0: on the floor like in the game; raise it for one-ways).
// life: seconds it stays at full size (0: as long as that agent's smoke in the game).
export const newSmoke = (at) => ({ id: newId("smoke"), kind: "smoke", x: at.x, y: at.y, z: at.z, agent: "omen", at: 0, height: 0, life: 0 });

export const itemName = (drill, item) => {
  const same = drill.items.filter((i) => (i.kind === "bot" ? i.kind === item.kind && isDot(i) === isDot(item) && (isDot(i) || botKind(i) === botKind(item)) /* baiter-v3: Baiters count together */
    : i.kind === "block" ? i.kind === item.kind && i.shape === item.shape && !!i.invisible === !!item.invisible
    : i.kind === item.kind && !!i.invisible === !!item.invisible));
  const n = same.indexOf(item) + 1;
  if (item.kind === "bot") return isDot(item) ? `Dot ${n}` : `${MOVES[botKind(item)].short} ${n}`;
  if (item.kind === "block") return item.invisible ? `Invisible floor ${n}` : `${BLOCK_SHAPES[item.shape].label} ${n}`;
  if (item.invisible) return `Invisible wall ${n}`;
  const smokeLabel = item.kind === "smoke" && item.agent === "cypher" ? "Cypher Cage" : "Smoke";
  return `${{ targets: "Targets", wall: "Wall", smoke: smokeLabel }[item.kind]} ${n}`;
};

// ---------- checks, in plain words ----------

// A starter trigger line for a bot: across your way to it, 40% of the way from your start,
// 6 m long. You drag its ends where you want.
export function newTrigger(bot, start) {
  const dx = bot.x - start.x, dz = bot.z - start.z, len = Math.hypot(dx, dz) || 1;
  const mx = start.x + dx * 0.4, mz = start.z + dz * 0.4, ax = -dz / len * 3, az = dx / len * 3;
  const r1 = (n) => Math.round(n * 10) / 10;
  return { a: { x: r1(mx + ax), z: r1(mz + az) }, b: { x: r1(mx - ax), z: r1(mz - az) } };
}

// levels (bot-walls-v1, optional): every floor height at a point; with it, bot lines that go through walls are listed.
export function problems(drill, floorAt, levels = null) {
  const out = [];
  // studio-hold-dot-v1: one hold dot per drill.
  const holdDots = drill.items.filter((i) => i.kind === "block" && i.shape === "holddot");
  for (const extra of holdDots.slice(1)) out.push({ id: extra.id, text: `${itemName(drill, extra)} is not used: a drill has one hold dot (${itemName(drill, holdDots[0])}).`, soft: true });
  if (levels) for (const item of drill.items) {
    if (item.kind !== "bot") continue;
    const name = itemName(drill, item), where = (h) => (h.spot ? ` (spot ${h.spot + 1})` : "");
    const hits = botWallHits(drill, item, levels), first = (k) => hits.find((h) => h.kind === k);
    let h;
    if ((h = first("route"))) out.push({ id: item.id, text: `${name}'s route goes through a wall${where(h)}, marked red on the map. Move its points so every line stays on the floor.`, soft: true });
    if ((h = first("peek"))) out.push({ id: item.id, text: `${name}'s A-D steps at the peek spot reach into a wall${where(h)}. Make "How wide" smaller or move the peek spot.`, soft: true });
    if ((h = first("zone"))) out.push({ id: item.id, text: `Part of ${name}'s random zone is behind a wall${where(h)}, so it could show up inside it. Make the zone smaller or move it.`, soft: true });
    if ((h = first("strafe"))) out.push({ id: item.id, text: `${name} stands right at a wall${where(h)} and can't strafe there. Move it a little away from the wall.`, soft: true });
    else if (item.move === "strafe") {
      const r = strafeRoom(drill, levels, item, drill.start);
      if (r.limited) out.push({ id: item.id, text: `${name}'s strafe (${item.width || 3} m) would reach a wall, so it strafes ${r.width} m here. Set its width to ${r.width} m or move it.`, soft: true });
    }
  }
  const shootables = drill.items.filter((i) => i.kind === "bot" || i.kind === "targets");
  if (!shootables.length) out.push({ text: "Add at least one bot or target to shoot." });
  for (const item of drill.items) {
    const name = itemName(drill, item);
    if (item.kind === "bot" && item.route && item.route.length < 2) out.push({ id: item.id, text: `${name} needs at least 2 route points.` });
    if (item.kind === "bot" && item.move === "copycat") {
      if (!item.track) out.push({ id: item.id, text: `${name} has no run yet. Select it and press "Record my movement".` });
      else if (trackBlocked(drill, item)) out.push({ id: item.id, text: `${name}'s run goes through a wall or box. Move it or record again.`, soft: true });
    }
    if (item.kind === "bot" && item.trigger && !drill.round.move) out.push({ id: item.id, text: `${name} waits for you to cross its line, but you can't move. Turn on "I can walk around" in drill settings.` });
    if (floorAt && floorAt(item.x, item.z) === null) out.push({ id: item.id, text: `${name} is off the floor. Drag it onto the floor.` });
    if (floorAt && item.route) item.route.forEach((p, i) => {
      if (i > 0 && floorAt(p.x, p.z) === null) out.push({ id: item.id, text: `${name}: route point ${i + 1} is off the floor.` });
    });
  }
  if (floorAt && floorAt(drill.start.x, drill.start.z) === null) out.push({ id: "start", text: "Your start spot is off the floor." });
  if (drill.items.filter((i) => i.kind === "smoke").length > 8) out.push({ text: "Use at most 8 smokes." });
  if (drill.round.goal === "track" && !drill.items.some((i) => (i.kind === "bot" && i.move !== "still") || (i.kind === "targets" && i.motion !== "still"))) {
    out.push({ text: "Tracking needs something that moves: add a strafer, runner or moving targets.", soft: true });
  }
  for (const ring of autoTradesOn(drill) ? [] : stuckTradeRings(drill)) {
    out.push({ id: ring[0].id, text: `${ring.map((b) => itemName(drill, b)).join(", ")} each wait for a kill of another, so none of them ever shows up. Select one and turn on "Also there at the start" under Shows up.`, soft: true });
  }
  if (drill.round.order === "waves" && drill.round.goal !== "track") {
    const plans = wavePlans(drill), waved = inWaves(drill);
    if (!plans.length) out.push({ text: "Bots show up in waves, but no wave has a bot yet. Add bots to a wave in drill settings." });
    for (const b of drill.items) {
      if (b.kind !== "bot" || !waved.has(b.id)) continue;
      if (b.trigger) out.push({ id: b.id, text: `${itemName(drill, b)} is in a wave, so its trigger line is not used.`, soft: true });
    }
    // waves-trades-v1: a trade needs its target in the same group.
    for (const p of plans.filter((q) => !q.play)) for (const x of p.bots) {
      const missing = waveTradeMissing(drill, x.bot, p.bots);
      if (missing) out.push({ id: x.bot, text: `${itemName(drill, drill.items.find((i) => i.id === x.bot))} trades ${itemName(drill, missing)}, but ${itemName(drill, missing)} isn't in ${p.name}, so there it comes with the group instead (a trade only counts kills in its own group).`, soft: true });
    }
    if (drill.round.goal === "clear" && drill.items.some((i) => i.kind === "bot" && !waved.has(i.id))) {
      out.push({ text: "In \"Clear them all\" with waves, bots that are in no wave are there from the start and must be killed too.", soft: true });
    }
  }
  if (drill.round.goal === "clear" && drill.items.some((i) => i.kind === "bot" && i.move === "patrol" && i.back)) {
    out.push({ text: "In \"Clear them all\", bots don't come back after a kill.", soft: true });
  }
  return out;
}

// ---------- compile to a game scene ----------

const r2 = (n) => Math.round(n * 1000) / 1000;
const rad = (deg) => (deg * Math.PI) / 180;
const pos = (x, y, z) => ({ x: r2(x), y: r2(y), z: r2(z) });
// Game yaw for "looking from a toward b": yaw 0 looks down -z, positive turns left.
const yawTo = (a, b) => Math.atan2(-(b.x - a.x), -(b.z - a.z));


function shooter(rank) {
  const r = (RANKS.find((x) => x[0] === rank) || RANKS[0])[2];
  if (!r) return null;
  return {
    kind: "shooter", difficulty: r.heads ? "hard" : "easy", reaction: [...r.reaction], cadence: "weapon",
    aimErrorDeg: r.error, maxRangeM: 80, engage: "stop", resumeDelay: [0.4, 0.8],
  };
}

function humanoid(bot) {
  const body = { shape: "humanoid", headSize: 1, bodyWidth: 0.44, bodyHeight: 0 };
  if (bot.look && bot.look !== "phoenix") body.look = bot.look;
  if (bot.crouch && !bot.crouchRandom && bot.move !== "copycat" && bot.move !== "mirror" && bot.move !== "hunter") body.motion = "crouch";
  if (bot.weapon) Object.assign(body, { weapon: bot.weapon }); // no dropWeapon: bots keep their gun when they die
  return body;
}

// Side-to-side direction (unit x/z) for something at `p` facing `start`.
export function acrossFrom(p, start) {
  const dx = start.x - p.x, dz = start.z - p.z;
  const len = Math.hypot(dx, dz) || 1;
  return { x: -dz / len, z: dx / len };
}
const toward = (p, start, m) => {
  const dx = start.x - p.x, dz = start.z - p.z;
  const len = Math.hypot(dx, dz) || 1;
  return { x: p.x + (dx / len) * m, z: p.z + (dz / len) * m };
};

// A-D steps around the peek spot (metres) and the short stop after each, repeated for the whole
// time out in the open, so a 5 s peek strafes for 5 s instead of standing still and strafing at the end.
// The steps are for the default 1.4 m width; a peeker's "How wide" (peekWidth) scales them.
export const PEEK_WIDTH = 1.4;
const PEEK_JIGGLE = [0.7, -0.5, 0.6, -0.7, 0.4, -0.6];
const JIGGLE_WAIT = [0.15, 0.25, 0.2];
const HOP_EXTRA = 0.23;
// An extra spot can have its own strafe width (spot.peekWidth); otherwise it uses the bot's.
export const spotPeekWidth = (bot, spot) => peekWidth(spot && Number.isFinite(spot.peekWidth) ? { ...bot, peekWidth: spot.peekWidth } : bot);
export const peekWidth = (bot) => Math.max(0.4, Math.min(8, Number.isFinite(bot.peekWidth) ? bot.peekWidth : PEEK_WIDTH));
// What a peeker does at the peek: [true] strafes, [false] holds, [true, false] either one at random each time.
// flash-chance-v1 (30 Nov 2026): flash.chance (25 / 50 / 75; absent or 100 = every time) for a bot that throws a flash.
// No game patch: the bot gets "with flash" and "without flash" versions of each spot in one route group, in that
// ratio (25 %: 1 with, 3 without), and the game's dispatcher picks one of a group's versions at random each time it
// comes out (aim-dispatch-group), like a strafe-or-hold peeker. flashWays: the versions' flash on/off; [null] = as set.
// flash-chance-slider-v1 (19 Dec 2026): any 5..95 % from a Studio slider (5 % steps), not only 25/50/75. The
// versions stay two (with / without flash); the ratio comes from repeated routes to them (at most 20 per spot),
// so a 35 % bot is 7 "with" + 13 "without" route entries, not 20 copies of the bot.
export const flashChance = (bot) => {
  if (!(bot && bot.flash && bot.flash.on && Array.isArray(bot.route))) return 100;
  const c = Number(bot.flash.chance);
  return Number.isFinite(c) && c > 0 && c < 100 ? Math.min(95, Math.max(5, Math.round(c / 5) * 5)) : 100;
};
const gcd = (a, b) => (b ? gcd(b, a % b) : a);
export const flashWays = (bot) => {
  const c = flashChance(bot);
  if (c === 100) return [null];
  const g = gcd(c, 100), n = 100 / g, k = c / g;
  return Array.from({ length: n }, (_, i) => i < k);
};
const withFlashWay = (bot, on) => (on === null ? bot : { ...bot, flash: { ...bot.flash, on, chance: 100 } });
export const peekModes = (bot) => (bot.peekStrafe === "random" ? [true, false] : [!!bot.peekStrafe]);
// ad-custom-v1: a Custom peeker's A-D steps are rolled from adTurn / adPause instead of the fixed jiggle:
// each leg moves at full speed for a random time from adTurn (stopping at the lane edge -> it turns early),
// then stops at the spot for a random adPause. Seeded by bot id and spot, so the Studio preview shows
// exactly the steps compile() writes into the route.
function adPeekSteps(spot, a, open, speed, width, ad, seed) {
  let s0 = 2166136261;
  for (const c of String(seed)) s0 = Math.imul(s0 ^ c.charCodeAt(0), 16777619);
  const random = () => { s0 = (Math.imul(s0, 1664525) + 1013904223) | 0; return (s0 >>> 0) / 4294967296; };
  const range = pair => pair[0] + random() * (pair[1] - pair[0]);
  const half = width / 2, steps = [];
  let t = 0, cur = 0, dir = random() < .5 ? -1 : 1;
  for (let i = 0; t < open && i < 600; i++) {
    const T = range(ad.turn);
    let s = cur + dir * speed * T;
    if (Math.abs(s) > half) s = Math.sign(s) * half;
    const wait = range(ad.pause);
    t += Math.abs(s - cur) / speed + HOP_EXTRA + wait;
    cur = s; dir = -dir;
    steps.push({ x: spot.x + a.x * s, y: spot.y, z: spot.z + a.z * s, wait });
  }
  return steps;
}
function peekSteps(spot, a, open, speed, width = PEEK_WIDTH) {
  const steps = [];
  const scale = width / PEEK_WIDTH;
  let t = 0, prev = 0;
  for (let i = 0; t < open; i++) {
    const s = PEEK_JIGGLE[i % PEEK_JIGGLE.length] * scale;
    const wait = JIGGLE_WAIT[i % JIGGLE_WAIT.length];
    // + HOP_EXTRA: in the game each short hop also spends ~0.23 s speeding up and stopping
    // (measured with previews/bot-motion/peek-open-time.mjs), so the total matches the setting.
    t += Math.abs(s - prev) / speed + HOP_EXTRA + wait;
    prev = s;
    steps.push({ x: spot.x + a.x * s, y: spot.y, z: spot.z + a.z * s, wait });
  }
  return steps;
}

// Where a bot with a route goes, in order: points with how long it stays at each, whether it
// loops back to the first point (never disappears) or disappears at the last one, and which
// point it throws its flash from. compile() and the Studio's preview both use this, so the
// preview moves exactly like the game.
// once: bots take turns (one at a time), so a peeker peeks once and hides for good.
export function plan(bot, start, once = false) {
  if (bot.move === "orbit") return orbitPlan(bot);
  if (!bot.route || bot.route.length < 2) return null;
  const flash = !!(bot.flash && bot.flash.on);
  if (bot.move === "peek") {
    const [cover, spot] = bot.route;
    const a = strafeAxis(bot, start, spot); // across your view, or along its own left / right (peekFacing)
    const vanish = flash || once;
    const pts = [{ ...cover, wait: vanish ? 0 : bot.coverWait ?? 1 }];
    // A flashing peeker stops at the edge of its cover, throws, then swings.
    if (flash) pts.push({ x: cover.x + (spot.x - cover.x) * 0.2, y: cover.y, z: cover.z + (spot.z - cover.z) * 0.2, wait: 0 });
    if (bot.peekStrafe) {
      // Arrive at the spot and start strafing right away; the steps fill the whole time in the open.
      pts.push({ ...spot, wait: 0.1 });
      const open = Math.max(0.2, bot.wait - 0.1), speed = botSpeed(bot), w = peekWidth(bot);
      pts.push(...(bot.peekAd
        ? adPeekSteps(spot, a, open, speed, w, { turn: adTurnRange(bot), pause: adPauseRange(bot) }, bot.id + ":" + spot.x + "," + spot.z)
        : peekSteps(spot, a, open, speed, w)));
    } else pts.push({ ...spot, wait: Math.max(0.1, bot.wait) });
    if (vanish) pts.push({ ...cover, wait: 0 });
    return { pts, loop: !vanish, flashAt: flash ? 1 : -1, hidden: bot.coverWait ?? 1,
      ...(fixedYaw(bot) === null ? { facePlayer: true } : {}),
      peekCombat: { firstShotChance: Math.max(0, Math.min(100, Number.isFinite(bot.peekShootChance) ? bot.peekShootChance : 50)) / 100, at: flash ? 2 : 1, last: pts.length - (vanish ? 2 : 1), ...(!bot.peekStrafe ? { hold: true } : {}) },
      ...(bot.peekStrafe && fixedYaw(bot) === null ? { facePlayerStrafe: [flash ? 2 : 1, pts.length - (vanish ? 2 : 1), a.x, a.z] } : {}) };
  }
  const pts = bot.route.map((p) => ({ ...p, wait: p.wait || 0 }));
  const flashAt = flash ? Math.max(1, Math.min(pts.length - 1, bot.flash.at || 1)) : -1;
  if (flashAt > 0) pts[flashAt] = { ...pts[flashAt], wait: 0 };
  // studio-waves-v1: a rusher in a wave walks its route once and is gone at the end (waveOnce).
  return { pts, loop: bot.move === "patrol" && !flash && !bot.waveOnce, flashAt, hidden: bot.backAfter,
    ...(["cross", "patrol"].includes(bot.move) && fixedYaw(bot) === null ? { facePlayer: true } : {}) };
}

// Where the flash pops (x, z): the one set on the map, or a spot in front of the thrower.
export function flashTarget(bot, start) {
  const from = flashFrom(bot, start);
  // phoenix-control-v1: any star the user drags is used as it is (the game bends the curve to reach it);
  // with no star, Phoenix pops at its real reach toward you.
  if (bot.flash && bot.flash.target) return bot.flash.target;
  if (bot.flash && (bot.flash.agent || "phoenix") === "phoenix") return from ? phoenixStar(from, start) : null;
  if (!from) return null;
  return toward(from, start, bot.move === "peek" ? 2.5 : 4);
}
// Where the bot throws its flash from (x, z).
export function flashFrom(bot, start) {
  const p = plan(bot, start);
  if (!p || p.flashAt < 0) return null;
  return p.pts[p.flashAt]; // the point the game throws from (compile uses the same point)
}

// ---------- copycat runs ----------
// A run is kept around the bot's spot, turned so "toward" points from the bot to your start
// spot; moving or turning the bot (or your start) takes the whole run with it.
// track: { hz, secs, p: [side, up, toward, crouch, fired, in the air, ...] }, hz samples a second.
// copycat-record-ms-v1 (2 Dec 2026, CM-A): runs recorded since then also have track.m, one entry per sample of p:
// [ms, age, look, dir, ...] and track.agent ("jett", "neon", "raze", ...: the agent you recorded with). ms = movement state (previews/copycat-motion/STATE.md: 0 normal, 1 Neon sprint, 2 Neon slide,
// 3 Jett dash, 4 Updraft, 5 glide, 6 satchel launch, 7 shift-walk), age = seconds since that state started,
// look = where you looked and dir = the way the move goes (the slide's / dash's own locked direction, else where you
// moved), both radians from "toward" to "side". Older runs have no m and play as before.
const TRACK_STRIDE = 6, MOVE_STRIDE = 4;
const round2 = (n) => Math.round(n * 100) / 100;
const round3 = (n) => Math.round(n * 1000) / 1000;
const validMoves = (t) => !!t && Array.isArray(t.m) && Array.isArray(t.p) && t.m.length === (t.p.length / TRACK_STRIDE) * MOVE_STRIDE && t.m.every(Number.isFinite);
const AGENT_CODES = [null, "jett", "neon", "raze", "reyna", "iso", "chamber"]; // game aimStudioRecord agent code

// copycat-trim-v1 (19 Nov 2026): track.cut = [from, to] seconds of the recording to keep. The recording
// itself is never changed, so Reset brings the whole run back. The bot appears where the kept part
// starts (its place in the recording), not on its own spot. TRIM_MIN is the shortest run you can keep.
export const TRIM_MIN = 0.25;
export function trimRange(track) {
  const full = (track && track.secs) || 0, c = track && track.cut;
  if (!Array.isArray(c) || c.length !== 2 || !c.every(Number.isFinite)) return [0, full];
  const from = Math.max(0, Math.min(full - TRIM_MIN, c[0]));
  return [round2(from), round2(Math.max(from + TRIM_MIN, Math.min(full, c[1])))];
}
// The part of the run that plays: { hz, secs, p, smokes } with the cut applied (the same track when uncut).
export function cutTrack(track) {
  if (!track || !Array.isArray(track.p) || !track.cut) return track;
  const [from, to] = trimRange(track), hz = track.hz, count = track.p.length / TRACK_STRIDE;
  if (from <= 0 && to >= track.secs) return track;
  const a = Math.max(0, Math.min(count - 2, Math.round(from * hz)));
  const b = Math.max(a + 1, Math.min(count - 1, Math.round(to * hz)));
  const out = { hz, secs: round2((b - a) / hz), p: track.p.slice(a * TRACK_STRIDE, (b + 1) * TRACK_STRIDE) };
  if (validMoves(track)) out.m = track.m.slice(a * MOVE_STRIDE, (b + 1) * MOVE_STRIDE); // ages stay: a state cut in half keeps its time
  if (track.name) out.name = track.name;
  if (track.agent) out.agent = track.agent;
  const start = a / hz, end = b / hz;
  if (Array.isArray(track.rz)) { // copycat-raze-arms-v1
    const rz = track.rz.filter((e) => Array.isArray(e) && e[0] >= start && e[0] <= end).map((e) => [round2(e[0] - start), ...e.slice(1)]);
    if (rz.length) out.rz = rz;
  }
  if (Array.isArray(track.smokes)) {
    const sm = track.smokes.filter((s) => Array.isArray(s) && s[0] >= start && s[0] <= end).map((s) => [round2(s[0] - start), s[1], s[2], s[3]]);
    if (sm.length) out.smokes = sm;
  }
  return out;
}

function trackAxes(bot, start) {
  const dx = start.x - bot.x, dz = start.z - bot.z, len = Math.hypot(dx, dz) || 1;
  const toward = { x: dx / len, z: dz / len };
  return { toward, side: { x: -toward.z, z: toward.x } };
}

// The scene for recording a copycat's run: you start on the bot's spot, facing your usual
// start spot, where a still bot stands to aim at. Walls and buildings stay; other bots don't.
export function recordingDrill(drill, bot) {
  const d = JSON.parse(JSON.stringify(drill));
  d.name = `Recording: ${itemName(drill, bot)}`;
  d.items = d.items.filter((i) => i.kind === "wall" || i.kind === "block");
  d.items.push(Object.assign(newBot("still", drill.start), { look: "bot", shoots: "off", back: true, backAfter: 0.5 }));
  d.start = { x: bot.x, y: bot.y, z: bot.z, facing: (yawTo(bot, drill.start) * 180) / Math.PI };
  d.round = { ...d.round, goal: "score", time: RECORD_SECONDS, move: true, die: false, ammo: false, order: "together", par: 0 };
  return d;
}
export function compileRecording(drill, bot, floorAt) {
  const { doc } = compile(recordingDrill(drill, bot), floorAt);
  doc.rules.studioRecord = true; // the game keeps your movement (studio-replay-record)
  return doc;
}

// take: what the game kept while recording (globalThis.__aimStudioTake):
// ticks[tick] = [x, y, z, crouch, firing, in the air], dt seconds apart. The first tick is
// the bot's spot. Standing still before the first move is cut to a quarter second.
// copycat-record-ms-v1: newer takes add [..., ms, tick that state started, yaw, move direction, agent code]
// (game aimStudioMoveState) -> track.m, track.agent.
export function trackFromTake(take, bot, start) {
  if (!take || !Array.isArray(take.ticks) || !(take.dt > 0)) return null;
  const all = take.ticks.slice(0, (take.last || take.ticks.length - 1) + 1);
  const tickOf = [], ticks = [];
  all.forEach((k, tick) => { if (Array.isArray(k)) { tickOf.push(tick); ticks.push(k); } });
  if (ticks.length < 2) return null;
  const dt = take.dt, o = ticks[0];
  // Your Cloudburst smokes: [index into ticks, x, y, z], in the order they landed.
  const smokeAt = new Map(tickOf.map((tick, i) => [tick, i]));
  const smokes = Object.entries(take.smokes || {})
    .map(([tick, at]) => [smokeAt.get(Number(tick)), ...(Array.isArray(at) ? at : [])])
    .filter((s) => s[0] !== undefined && s.length === 4 && s.every(Number.isFinite))
    .sort((a, b) => a[0] - b[0]);
  let first = ticks.findIndex((k) => Math.hypot(k[0] - o[0], k[2] - o[2]) > 0.02 || k[3] > 0 || k[4] || k[5]);
  if (smokes.length && (first < 0 || smokes[0][0] < first)) first = smokes[0][0]; // a smoke counts as moving
  if (first < 0) return null; // never moved
  first = Math.max(0, first - Math.round(0.25 / dt));
  const used = ticks.slice(first, first + Math.round(RECORD_SECONDS / dt) + 1);
  const { toward, side } = trackAxes(bot, start);
  const n = Math.floor((used.length - 1) * dt * TRACK_HZ) + 1, last = used.length - 1, p = [];
  // A shot counts for a little while around it, so a copycat that fires "when I shot"
  // still gets its own reaction time to find you.
  const window = Math.round(0.12 / dt);
  // copycat-record-ms-v1: movement state per sample (the state of the tick the sample falls in; age at the sample's own time).
  const moves = used.every((k) => k.length >= 11 && [6, 7, 8, 9, 10].every((i) => Number.isFinite(k[i]))) ? [] : null;
  const rel = (y) => { const fx = -Math.sin(y), fz = -Math.cos(y); return round2(Math.atan2(fx * side.x + fz * side.z, fx * toward.x + fz * toward.z)); };
  const usedTick = (i) => tickOf[first + i];
  for (let j = 0; j < n; j++) {
    const k = j / TRACK_HZ / dt, a = Math.min(last, Math.floor(k)), b = Math.min(last, a + 1), w = k - a;
    const at = (i) => used[a][i] + (used[b][i] - used[a][i]) * w;
    const dx = at(0) - o[0], dz = at(2) - o[2];
    let fired = 0;
    for (let i = Math.max(0, a - window); i <= Math.min(last, b + window); i++) if (used[i][4]) { fired = 1; break; }
    p.push(round2(dx * side.x + dz * side.z), round2(at(1) - o[1]), round2(dx * toward.x + dz * toward.z), round2(at(3)), fired, used[Math.min(last, Math.round(k))][5] ? 1 : 0);
    if (moves) {
      const r = used[a], ya = used[a][8], yaw = ya + Math.atan2(Math.sin(used[b][8] - ya), Math.cos(used[b][8] - ya)) * w;
      moves.push(r[6] | 0, round3(Math.max(0, (usedTick(a) + w - r[7]) * dt)), rel(yaw), rel(r[9]));
    }
  }
  const track = { hz: TRACK_HZ, secs: round2((n - 1) / TRACK_HZ), p };
  if (moves) { track.m = moves; const ag = AGENT_CODES[used[0][10]]; if (ag) track.agent = ag; }
  // smokes: [seconds into the run, side, up, toward] per smoke, like the run's own positions.
  const runSmokes = [];
  for (const [i, x, y, z] of smokes) {
    const t = (i - first) * dt;
    if (t < 0 || t > track.secs) continue;
    const dx = x - o[0], dz = z - o[2];
    runSmokes.push([round2(t), round2(dx * side.x + dz * side.z), round2(y - o[1]), round2(dx * toward.x + dz * toward.z)]);
  }
  if (runSmokes.length) track.smokes = runSmokes;
  // copycat-raze-arms-v1 (2 Dec 2026): Raze's Blast Pack / Showstopper events, kept by the game after the 11 numbers of a
  // tick (aimStudioRazeEvents): groups of [kind, a, b, c, d, e, f]. kind 1 throw (from, velocity), 2 stick (at, normal),
  // 3 blast (at, armed), 4 launcher out (quick), 5 rocket fired (from, direction), 6 rocket blast (at), 7 launcher put away.
  // Jett (copycat-jett-arms-v1): 8 knives out, 9 knife throw (look direction, knives, fan), 11 knives away, 12 Cloudburst thrown.
  // Stored per event as [seconds into the run, kind, ...] with points / directions on the run's axes (side, up, toward).
  const rz = [], ax = (x, z) => [round3(x * side.x + z * side.z), round3(x * toward.x + z * toward.z)];
  used.forEach((k, i) => {
    for (let j = 11; j + 7 <= k.length; j += 7) {
      const kind = k[j], v = k.slice(j + 1, j + 7); if (!(kind >= 1 && kind <= 12) || !v.every(Number.isFinite)) continue;
      const t = round3(i * dt); if (t > track.secs) continue;
      const pt = kind === 1 || kind === 2 || kind === 3 || kind === 5 || kind === 6;
      // copycat-jett-arms-v1: 8 knives out, 9 knife throw (look direction at a..c, knives, fan), 11 knives away, 12 smoke thrown.
      if (kind === 9) { const [s9, w9] = ax(v[0], v[2]); rz.push([t, kind, s9, round3(v[1]), w9, v[3], v[4], v[5]]); continue; }
      if (!pt) { rz.push([t, kind, ...v]); continue; }
      const [s0, w0] = ax(v[0] - o[0], v[2] - o[2]), vec = kind === 1 || kind === 2 || kind === 5;
      const [s1, w1] = vec ? ax(v[3], v[5]) : [v[3], v[5]];
      rz.push([t, kind, s0, round3(v[1] - o[1]), w0, vec ? s1 : v[3], vec ? round3(v[4]) : v[4], vec ? w1 : v[5]]);
    }
  });
  if (rz.length) track.rz = rz;
  return track;
}
// copycat-raze-arms-v1: the run's Raze events in world space, as the game plays them: [seconds, kind, a..f] flat (8 each).
export function copycatRaze(bot, start) {
  const t = cutTrack(bot.track);
  if (!t || !Array.isArray(t.rz) || !t.rz.length) return null;
  const { toward, side } = trackAxes(bot, start), flip = bot.mirror ? -1 : 1, out = [];
  const P = (sd, u, w) => [round3(bot.x + side.x * sd * flip + toward.x * w), round3((bot.y || 0) + u), round3(bot.z + side.z * sd * flip + toward.z * w)];
  const V = (sd, u, w) => [round3(side.x * sd * flip + toward.x * w), round3(u), round3(side.z * sd * flip + toward.z * w)];
  for (const e of t.rz) {
    if (!Array.isArray(e) || e.length !== 8 || !e.every(Number.isFinite)) continue;
    const [at, kind, a, b, c, d, f, g] = e;
    if (kind === 9) { out.push(at, kind, ...V(a, b, c), d, f, g); continue; } // copycat-jett-arms-v1
    if (kind === 4 || kind === 7 || kind >= 8) { out.push(at, kind, a, b, c, d, f, g); continue; }
    const vec = kind === 1 || kind === 2 || kind === 5;
    out.push(at, kind, ...P(a, b, c), ...(vec ? V(d, f, g) : [d, f, g]));
  }
  return out.length ? out : null;
}

// The run's smokes in world positions, as the game plays them: [seconds, x, y, z, ...] (flat).
export function copycatSmokes(bot, start) {
  const t = cutTrack(bot.track);
  if (!t || !Array.isArray(t.smokes) || !t.smokes.length) return null;
  const { toward, side } = trackAxes(bot, start), flip = bot.mirror ? -1 : 1, out = [];
  for (const s of t.smokes) {
    if (!Array.isArray(s) || s.length !== 4 || !s.every(Number.isFinite)) continue;
    const [at, sd, u, w] = s;
    out.push(at, round2(bot.x + side.x * sd * flip + toward.x * w), round2((bot.y || 0) + u), round2(bot.z + side.z * sd * flip + toward.z * w));
  }
  return out.length ? out : null;
}

// The run in world positions, as the game plays it: [x, y, z, crouch, fired, in the air, ...].
export function copycatFrames(bot, start) {
  const t = cutTrack(bot.track);
  if (!t || !Array.isArray(t.p) || t.p.length < TRACK_STRIDE) return null;
  const { toward, side } = trackAxes(bot, start), flip = bot.mirror ? -1 : 1, out = [];
  for (let i = 0; i + TRACK_STRIDE <= t.p.length; i += TRACK_STRIDE) {
    const s = t.p[i] * flip, u = t.p[i + 1], w = t.p[i + 2];
    out.push(round2(bot.x + side.x * s + toward.x * w), round2((bot.y || 0) + u), round2(bot.z + side.z * s + toward.z * w), t.p[i + 3], t.p[i + 4], t.p[i + 5]);
  }
  return out;
}

// copycat-record-ms-v1: the run's movement states as the game plays them, one entry per frame:
// [ms, age, look, dir, ...]; look / dir are world yaws (forward = (-sin, -cos)), mirrored with the run. null for old runs.
export function copycatMoves(bot, start) {
  const t = cutTrack(bot.track);
  if (!validMoves(t)) return null;
  const { toward, side } = trackAxes(bot, start), flip = bot.mirror ? -1 : 1, out = [];
  const world = (a) => { const s = Math.sin(a) * flip, w = Math.cos(a); return round2(Math.atan2(-(side.x * s + toward.x * w), -(side.z * s + toward.z * w))); };
  for (let i = 0; i + MOVE_STRIDE <= t.m.length; i += MOVE_STRIDE) out.push(t.m[i], t.m[i + 1], world(t.m[i + 2]), world(t.m[i + 3]));
  return out;
}

// Where a copycat is `seconds` into the round (the Studio's preview), timed like the game.
export function copycatAt(bot, start, seconds, frames = copycatFrames(bot, start)) {
  if (!frames) return null;
  const count = frames.length / TRACK_STRIDE, hz = bot.track.hz, length = (count - 1) / hz;
  let time = Math.max(0, seconds) * Math.max(0.75, Math.min(1.25, bot.replaySpeed || 1));
  if (length <= 0) time = 0;
  else if (bot.playback === "pingpong") { const p = time % (2 * length); time = p > length ? 2 * length - p : p; }
  else if (bot.playback === "once") time = Math.min(time, length);
  else time %= length;
  const k = time * hz, a = Math.min(count - 1, Math.floor(k)), b = Math.min(count - 1, a + 1), w = k - a;
  const at = (i) => frames[a * TRACK_STRIDE + i] + (frames[b * TRACK_STRIDE + i] - frames[a * TRACK_STRIDE + i]) * w;
  return { x: at(0), y: at(1), z: at(2), crouch: at(3), fired: frames[a * TRACK_STRIDE + 4] === 1 };
}

// True when the run passes through a wall, box, pillar or window wall (standing on top of a
// box is fine; doorways are open).
export function trackBlocked(drill, bot) {
  const frames = copycatFrames(bot, drill.start);
  if (!frames) return false;
  const solids = drill.items.filter((i) => i.kind === "wall" || (i.kind === "block" && ["box", "pillar", "window"].includes(i.shape)));
  for (let i = 0; i < frames.length; i += TRACK_STRIDE * 3) {
    const x = frames[i], y = frames[i + 1], z = frames[i + 2];
    for (const s of solids) {
      const a = rad(s.turn || 0), c = Math.cos(a), sn = Math.sin(a), dx = x - s.x, dz = z - s.z;
      const lx = dx * c - dz * sn, lz = dx * sn + dz * c, wall = s.kind === "wall";
      const w = wall ? s.length : s.w, d = wall ? wallDepth(s) : s.d, h = wall ? s.height : s.h;
      const bottom = (s.y || 0) + (wall ? 0 : s.lift || 0);
      const inside = s.shape === "pillar" ? Math.hypot(lx, lz) < w / 2 : Math.abs(lx) < w / 2 && Math.abs(lz) < d / 2;
      if (inside && y < bottom + h - 0.3 && y + 1.6 > bottom) return true;
    }
  }
  return false;
}

// ---------- bot paths vs walls (bot-walls-v1, 17 Nov 2026) ----------
// Bots don't collide in the game: a route is straight lines between its points and a strafe slides its whole
// width, so a line across a wall walks through it (measured: previews/bot-walls/check.mjs, 4 bots in 3 lobby drills).
// The Studio checks every line a bot moves on by following the floor in small steps: levels(x, z) = every floor
// height there (map navigation mesh + things built in the Studio). A step finds the floor it walks on next: up to
// STEP_UP higher (stairs, ramps) or down to DROP lower (off a ledge). No such floor = a wall (the nav mesh leaves a
// gap around walls). Walls, boxes, pillars and window walls built in the Studio count too (solidAt).
// levels should also hold the tops of solid things on the map (crates, ledges: map-data topsAt), where bots are
// often placed; the nav mesh only has the main floors, and keeps a body's width away from walls already.
const STEP_UP = 0.45, DROP = 2.5, SAMPLE = 0.15, BOT_RADIUS = 0.3; // STEP_UP: the game mover's step height
function solidAt(drill, x, y, z) {
  for (const s of drill.items) {
    if (s.kind !== "wall" && !(s.kind === "block" && ["box", "pillar", "window"].includes(s.shape))) continue;
    const a = rad(s.turn || 0), c = Math.cos(a), sn = Math.sin(a), dx = x - s.x, dz = z - s.z;
    const lx = dx * c - dz * sn, lz = dx * sn + dz * c, wall = s.kind === "wall";
    const w = wall ? s.length : s.w, d = wall ? wallDepth(s) : s.d, h = wall ? s.height : s.h;
    const bottom = (s.y || 0) + (wall ? 0 : s.lift || 0);
    // grown by the bot's radius: built walls have no nav-mesh gap around them
    const r = BOT_RADIUS, inside = s.shape === "pillar" ? Math.hypot(lx, lz) < w / 2 + r : Math.abs(lx) < w / 2 + r && Math.abs(lz) < d / 2 + r;
    if (inside && y < bottom + h - 0.3 && y + 1.6 > bottom) return true;
  }
  return false;
}
// Walks the floor from a to b. Returns null when the whole line is clear, else { x, y, z, at } where it stops
// (at = metres from a). An invisible wall doesn't block here (it is meant to stop you, not to be a real wall).
export function pathBlocked(drill, levels, a, b) {
  const len = Math.hypot(b.x - a.x, b.z - a.z);
  if (!levels || len < 1e-6) return null;
  // start on the floor nearest the bot's stored height (stored heights can be a little off the real floor)
  const y0 = Number.isFinite(a.y) ? a.y : 0;
  let y = y0;
  for (const l of levels(a.x, a.z) || []) if (Math.abs(l - y0) <= 1.5 && Math.abs(l - y0) < Math.abs(y - y0) + (y === y0 ? Infinity : 0)) y = l;
  const n = Math.ceil(len / SAMPLE);
  for (let i = 1; i <= n; i++) {
    const k = i / n, x = a.x + (b.x - a.x) * k, z = a.z + (b.z - a.z) * k;
    let best = null;
    for (const l of levels(x, z) || []) if (l <= y + STEP_UP && l >= y - DROP && (best === null || Math.abs(l - y) < Math.abs(best - y))) best = l;
    if (best === null || solidAt(drill, x, best, z)) return { x, y: best ?? y, z, at: len * (i - 1) / n };
    y = best;
  }
  return null;
}
// The direction a strafer slides along (the game's: across the way it faces; toward your start unless it has a
// fixed facing).
// peek-facing-v1 (19 Nov 2026): a peeker can face a direction you pick too (peekFacing, game yaw degrees; null = faces
// you). Its own field, so an old peeker that was a strafer once (leftover facing) still faces you.
export const fixedYaw = (bot) => {
  const v = bot.move === "peek" ? bot.peekFacing : ["still", "strafe", "cross", "patrol"].includes(bot.move) ? bot.facing : null;
  return typeof v === "number" && Number.isFinite(v) ? v : null;
};
export function strafeAxis(bot, start, at = bot) {
  if (fixedYaw(bot) !== null) {
    const f = rad(fixedYaw(bot));
    return { x: -Math.cos(f), z: Math.sin(f) }; // across dirOf(facing) = (-sin, -cos)
  }
  return acrossFrom(at, start);
}
// How wide a strafe can be at spot `at` without reaching a wall: twice the free room on the tighter side,
// minus the bot's own radius on each side. { width, limited, left, right }.
// dot-bots-v2: a dot stuck on a wall slides along its face and floats, so walls never cut it or flag it.
const onWall = (bot) => isDot(bot) && !!(bot.wall && Number.isFinite(bot.wall.x));
export function strafeRoom(drill, levels, bot, start, at = bot, width = bot.width || 3) {
  if (onWall(bot)) return { width, limited: false, left: width / 2, right: width / 2 };
  const half = width / 2, u = strafeAxis(bot, start, at);
  const room = (s) => { const p = pathBlocked(drill, levels, at, { x: at.x + u.x * s * half, z: at.z + u.z * s * half }); return p ? p.at : half; };
  const left = room(-1), right = room(1), free = Math.min(left, right);
  const w = Math.max(0.4, Math.min(width, Math.floor(free * 2 * 10) / 10));
  return { width: w, limited: w < width - 0.05, left, right };
}
// Every line a bot moves on: route legs (and back to the start for a loop), each extra spot's route, a strafe's
// two halves, a peeker's A-D steps at the peek spot, and a zone's reach from its middle. [{ a, b, kind, spot }].
export function botLines(drill, bot) {
  const start = drill.start, out = [];
  const spots = botSpots(bot);
  spots.forEach((s, j) => {
    const r = bot.move === "orbit" ? orbitPlan({ ...bot, ...s }).pts : s.route;
    if (Array.isArray(r) && r.length >= 2) {
      for (let i = 0; i + 1 < r.length; i++) out.push({ a: r[i], b: r[i + 1], kind: "route", spot: j });
      if (["patrol", "orbit"].includes(bot.move) && r.length > 2) out.push({ a: r[r.length - 1], b: r[0], kind: "route", spot: j });
      if (bot.move === "peek" && bot.peekStrafe) {
        const p = r[1], u = strafeAxis(bot, start, p), h = spotPeekWidth(bot, s) / 2;
        for (const sg of [-1, 1]) out.push({ a: p, b: { x: p.x + u.x * h * sg, z: p.z + u.z * h * sg }, kind: "peek", spot: j });
      }
    }
    if (bot.move === "strafe") {
      const u = strafeAxis(dotAtSpot(bot, s), start, s), h = (bot.width || 3) / 2;
      for (const sg of [-1, 1]) out.push({ a: s, b: { x: s.x + u.x * h * sg, z: s.z + u.z * h * sg }, kind: "strafe", spot: j });
    }
    if (hasZone(bot)) { const c = zoneCenter(bot, s); for (const q of zoneCorners(bot, start, s)) out.push({ a: c, b: q, kind: "zone", spot: j }); }
  });
  return out;
}
// The lines of a bot that go through a wall, with where: [{ a, b, kind, spot, hit }].
export function botWallHits(drill, bot, levels) {
  if (!levels || bot.kind !== "bot" || bot.move === "copycat" || onWall(bot)) return [];
  const out = [];
  for (const l of botLines(drill, bot)) {
    // A strafe is limited to its free room when it is played (strafeRoom), so it only counts when even a short
    // one would hit (the bot stands right at a wall).
    const hit = pathBlocked(drill, levels, l.a, l.b);
    if (hit && !(l.kind === "strafe" && hit.at > 0.2)) out.push({ ...l, hit });
  }
  return out;
}
// Set by compile() while it runs when the Studio passes the map's floors: strafers are limited to their room.
let compileLevels = null;

// ---------- random spots and random peek timing ----------
// Bots that can't use them: a copycat replays a run recorded from one place; a bot with a
// trigger line waits for you at its own spawner.
// Every bot can have random spots: bots with a trigger line or a trade use their own dispatcher, which
// waits for the line / the kill (game patch aim-dispatch-gates in BiMsX6Xn.js); a copycat runs its
// recording from the spot it got (turned toward your start, like at its own spot).
export const canRandomSpot = (bot) => bot.kind === "bot";
// auto-trades-v1: Drill settings > Auto trades (score rounds, not waves). Bots the picker handles: those that can
// auto-trades-v2: every bot except Mirrors (they copy you live, always there) and dots. v1 left Hunters, Copycats and
// Rushers on their own timing and their old trades: on a 10-bot Fracture drill 6+ came at once (user, 2 Dec).
export const autoTradesOn = (drill) => !!drill.round.autoTrades && drill.round.goal === "score" && drill.round.order !== "waves";
export const autoTradeBot = (b) => !!b && b.kind === "bot" && !isDot(b) && b.move !== "mirror";
// The bot this one trades (shows up after you kill it), if that bot is still in the drill.
export const tradeTarget = (drill, bot) => (bot && bot.tradeOf ? drill.items.find((i) => i.kind === "bot" && i.id === bot.tradeOf && i.id !== bot.id) || null : null);
// Rings of trades where every bot waits for a kill and none is there at the start: nobody would
// ever show up. Returns each such ring once, as its bots in trade order.
export function stuckTradeRings(drill) {
  const rings = [], done = new Set();
  for (const first of drill.items) {
    if (first.kind !== "bot" || done.has(first.id)) continue;
    const path = [];
    let bot = first;
    while (bot && !done.has(bot.id) && !path.includes(bot)) { path.push(bot); bot = tradeTarget(drill, bot); }
    if (bot && path.includes(bot)) {
      const ring = path.slice(path.indexOf(bot));
      if (!ring.some((b) => b.tradeStart)) rings.push(ring);
    }
    for (const b of path) done.add(b.id);
  }
  return rings;
}
// Every place the bot can show up: its own first, then the extra spots (each with its own route).
// dot-spots-v1 (19 Nov 2026): a dot's spot keeps its own wall (face normal or null), facing and height, so random
// spots and zone points stick to walls like the dot itself.
const DOT_SPOT_KEYS = ["wall", "facing", "dotHeight"];
export const dotSpotFields = (bot, s) => (isDot(bot) && s ? Object.fromEntries(DOT_SPOT_KEYS.filter((k) => k in s).map((k) => [k, s[k]])) : {});
// The bot as it is at spot s (its height, wall and facing there).
export const dotAtSpot = (bot, s) => (isDot(bot) && s ? { ...bot, x: s.x, y: s.y, z: s.z, ...dotSpotFields(bot, s) } : bot);
export function botSpots(bot) {
  const own = { x: bot.x, y: bot.y, z: bot.z, ...(bot.route ? { route: bot.route } : {}), ...(isDot(bot) ? { wall: bot.wall || null, facing: bot.facing ?? null, dotHeight: dotHeight(bot) } : {}) };
  if (!canRandomSpot(bot) || !Array.isArray(bot.spots)) return [own];
  return [own, ...bot.spots.filter((s) => s && Number.isFinite(s.x) && Number.isFinite(s.z) && (!bot.route || (Array.isArray(s.route) && s.route.length >= 2)))];
}
// ---------- random zones ----------
export const ZONE_MOVES = new Set(["still", "strafe", "peek"]);
export const hasZone = (bot) => bot.kind === "bot" && ZONE_MOVES.has(bot.move) && !!(bot.zone && bot.zone.on) && (bot.zone.w > 0 || bot.zone.d > 0);
// The zone's middle: the peek spot for a peeker, the bot itself otherwise.
export const zoneCenter = (bot, spot = bot) => (bot.move === "peek" && spot.route ? spot.route[1] : spot);
// The zone's two directions on the map: w along `a` (across your view when turn is 0), d along `t`.
// zone.turn (degrees, -90..90) turns the zone around its middle.
export const zoneTurn = (bot) => Math.max(-90, Math.min(90, Number.isFinite(bot.zone && bot.zone.turn) ? bot.zone.turn : 0));
// dot-spots-v1: on a wall (c.wall) the zone lies on the wall: a along it, t out of it (its depth is height there).
const spotWall = (bot, c) => (isDot(bot) && c && c.wall && Number.isFinite(c.wall.x) ? c.wall : null);
export const zoneOnWall = (bot, spot = bot) => !!spotWall(bot, zoneCenter(bot, spot));
export function zoneAxes(bot, start, c) {
  const w = spotWall(bot, c);
  if (w) return { a: { x: -w.z, z: w.x }, t: { x: w.x, z: w.z } };
  const a0 = acrossFrom(c, start), t0 = { x: -a0.z, z: a0.x };
  const th = (zoneTurn(bot) * Math.PI) / 180, cs = Math.cos(th), sn = Math.sin(th);
  return { a: { x: a0.x * cs + t0.x * sn, z: a0.z * cs + t0.z * sn }, t: { x: t0.x * cs - a0.x * sn, z: t0.z * cs - a0.z * sn } };
}
// Turn (degrees) that points the zone's width toward map point p: what dragging its turn handle sets.
export function zoneTurnToward(bot, start, c, p) {
  const a0 = acrossFrom(c, start), t0 = { x: -a0.z, z: a0.x };
  const dx = p.x - c.x, dz = p.z - c.z;
  let deg = (Math.atan2(dx * t0.x + dz * t0.z, dx * a0.x + dz * a0.z) * 180) / Math.PI;
  while (deg > 90) deg -= 180;
  while (deg < -90) deg += 180;
  return Math.round(deg);
}
// The end of the zone's width, where the Studio draws its turn handle.
export function zoneTurnHandle(bot, start, spot = bot) {
  const c = zoneCenter(bot, spot), { a } = zoneAxes(bot, start, c), r = Math.max(0.6, bot.zone.w / 2) + 0.8;
  return { x: c.x + a.x * r, z: c.z + a.z * r };
}
// The zone's corners on the map, for drawing and checks.
export function zoneCorners(bot, start, spot = bot) {
  const c = zoneCenter(bot, spot), { a, t } = zoneAxes(bot, start, c);
  const hw = Math.max(0, bot.zone.w) / 2, hd = spotWall(bot, c) ? 0.05 : Math.max(0, bot.zone.d) / 2; // on a wall: a line on its face
  return [[-1, -1], [1, -1], [1, 1], [-1, 1]].map(([s, u]) => ({ x: c.x + a.x * hw * s + t.x * hd * u, z: c.z + a.z * hw * s + t.z * hd * u }));
}
// Holders and strafers with a zone and no extra spots use the game's own area spawner: a new random
// point every time they show up. Everything else with a zone gets hidden points picked here.
// (The spawner's rotation also sets a fixed-facing bot's direction, so a turned zone on such a bot
// uses hidden points instead.)
export const zoneSpawner = (bot) => hasZone(bot) && bot.move !== "peek" && !zoneOnWall(bot) && !(isDot(bot) && (bot.spots || []).length) && botSpots(bot).length === 1 && !(typeof bot.facing === "number" && zoneTurn(bot) !== 0);
// The game turns an area spawner by its rotationY; this is the zone's turn in the game's direction.
export const ZONE_TURN_SIGN = -1; // measured: the game turns areas the other way round (random-zone-check.mjs)
// Hidden points inside a zone (each Play from the Studio picks new ones; never shown in the Studio).
const ZONE_POINTS = 12;
function zoneSamples(bot, start, spot, count, floorAt, drill = null) {
  const c = zoneCenter(bot, spot), { a, t } = zoneAxes(bot, start, c);
  const out = [];
  if (spotWall(bot, c)) {
    const r = dotRadius(bot), base = Number.isFinite(c.dotHeight) ? c.dotHeight : dotHeight(bot), floor = c.y ?? 0;
    for (let tries = 0; out.length < count && tries < count * 12; tries++) {
      const sv = (Math.random() - 0.5) * bot.zone.w, h = Math.max(0.2, Math.min(DOT_MAX_HEIGHT, base + (Math.random() - 0.5) * bot.zone.d));
      const x = c.x + a.x * sv, z = c.z + a.z * sv;
      const on = drill ? dotWallSnap(drill, x - c.wall.x * (r + 0.02), z - c.wall.z * (r + 0.02), floor + h, r, 0.6) : { x, z, normal: c.wall };
      // Only the same face (a wall's end or another wall around a corner would turn it sideways).
      if (!on || on.normal.x * c.wall.x + on.normal.z * c.wall.z < 0.95) continue;
      if (out.some((p) => Math.hypot(p.x - on.x, p.z - on.z) + Math.abs(p.dotHeight - h) < 0.4) && tries < count * 8) continue;
      const f = Math.round(((Math.atan2(-on.normal.x, -on.normal.z) * 180) / Math.PI + 360) % 360);
      out.push({ x: r2(on.x), y: floor, z: r2(on.z), wall: { x: r2(on.normal.x), z: r2(on.normal.z) }, facing: f, dotHeight: r2(h) });
    }
    return out.length ? out : [{ x: c.x, y: floor, z: c.z, wall: c.wall, facing: c.facing, dotHeight: base }];
  }
  for (let tries = 0; out.length < count && tries < count * 12; tries++) {
    const s = (Math.random() - 0.5) * bot.zone.w, u = (Math.random() - 0.5) * bot.zone.d;
    const x = r2(c.x + a.x * s + t.x * u), z = r2(c.z + a.z * s + t.z * u);
    const y = floorAt ? floorAt(x, z, c.y ?? 0) : c.y ?? 0;
    if (y === null || y === undefined) continue; // off the map's floor
    // Keep points apart, so twelve picks spread over the zone.
    if (out.some((p) => Math.hypot(p.x - x, p.z - z) < 0.6) && tries < count * 8) continue;
    // A floating dot keeps its spot's height (and floats free of walls there).
    out.push({ x, y, z, ...(isDot(bot) ? { wall: null, facing: null, dotHeight: Number.isFinite(c.dotHeight) ? c.dotHeight : dotHeight(bot) } : {}) });
  }
  return out.length ? out : [{ x: c.x, y: c.y ?? 0, z: c.z, ...dotSpotFields(bot, c) }];
}
// Every place the bot can show up once zones are applied: each spot, or for a zone hidden points
// around each spot (a peeker keeps its cover; its peek spot moves).
function spotsWithZones(bot, start, floorAt, drill = null) {
  const spots = botSpots(bot);
  if (!hasZone(bot)) return spots;
  const per = Math.max(2, Math.floor(ZONE_POINTS / spots.length));
  return spots.flatMap((s) => zoneSamples(bot, start, s, per, floorAt, drill).map((p) => bot.move === "peek"
    ? { ...s, route: [s.route[0], { ...s.route[1], x: p.x, y: p.y, z: p.z }] }
    : { ...p }));
}

// A bot gets its own dispatcher (one entry per spot, picked at random, random gap) when it has
// extra spots, a random wait, or a zone the area spawner can't do; otherwise it compiles as before.
// A peeker set to strafe-or-hold at random needs one too: one actor per way, picked each time it comes out.
export const usesOwnDispatcher = (bot) => canRandomSpot(bot) && !zoneSpawner(bot) && (botSpots(bot).length > 1 || hasZone(bot) || (bot.move === "peek" && ((bot.randomWait || 0) > 0 || bot.peekStrafe === "random")) || flashWays(bot).length > 1);

// mirror-bot-v1: what stops a Mirror bot standing at height y: walls, boxes, pillars, window / door walls and ramps
// that reach from below its knees to above its feet ({ solids: [cx, cz, half x, half z, cos, sin, ...] }), and the
// arena edges on the range ({ bounds: [x0, x1, z0, z1] }). Door holes count as solid. Rooms are left out.
// rush-peek-v8: the peek line for a "wide peek once" Hunter.
// hunter-line-v1 (30 Nov 2026): the line is a segment with two ends you drag on the map (bot.hunterLine { a, b }, like a
// trigger line). Not set yet: 12 m wide, hunterPeek m in front of your start, across the way you face. The game gets
// the segment (peekA / peekB) and the side test it had before: peekDir = the line's normal pointing away from your
// start, peekDist = your start's distance to the line. It wide-peeks when it runs across the segment itself
// (tools/patch-rush-peek-segment.cjs); spawned on your side of it, seeing you within peekDist + 1 m makes it peek.
export function hunterPeekSeg(bot, drill) {
  const L = bot && bot.hunterLine, ok = (p) => p && Number.isFinite(p.x) && Number.isFinite(p.z);
  if (L && ok(L.a) && ok(L.b) && Math.hypot(L.b.x - L.a.x, L.b.z - L.a.z) > 0.3) return { a: { x: L.a.x, z: L.a.z }, b: { x: L.b.x, z: L.b.z } };
  const st = drill.start, f = rad(st.facing || 0), dx = -Math.sin(f), dz = -Math.cos(f);
  const d = Math.max(HUNTER_PEEK[0], Math.min(HUNTER_PEEK[1], Number.isFinite(bot.hunterPeek) ? bot.hunterPeek : 5));
  const c = { x: st.x + dx * d, z: st.z + dz * d }, half = 6, R = (v) => Math.round(v * 100) / 100;
  return { a: { x: R(c.x + dz * half), z: R(c.z - dx * half) }, b: { x: R(c.x - dz * half), z: R(c.z + dx * half) } };
}
function hunterPeekLine(bot, start, drill) {
  const { a, b } = hunterPeekSeg(bot, drill), r4 = (v) => Math.round(v * 1e4) / 1e4;
  const lx = b.x - a.x, lz = b.z - a.z, L = Math.hypot(lx, lz) || 1;
  let nx = -lz / L, nz = lx / L;
  if ((a.x + b.x) / 2 * nx + (a.z + b.z) / 2 * nz - (start.x * nx + start.z * nz) < 0) { nx = -nx; nz = -nz; }
  const d = Math.max(0.5, (a.x - start.x) * nx + (a.z - start.z) * nz);
  return { fight: 2, peekFrom: { x: r2(start.x), z: r2(start.z) }, peekDir: { x: r4(nx), z: r4(nz) }, peekDist: r2(d), peekA: { x: r2(a.x), z: r2(a.z) }, peekB: { x: r2(b.x), z: r2(b.z) } };
}

// hunter-marks-v1 (30 Nov 2026): what the Studio draws for a selected Hunter so you see where it will stop.
// Stand still / Swing + A-D: a ring of hunterHold m around your start (it stops / starts fighting once it sees you
// inside it). Wide peek once: the peek line, hunterPeek m in front of your start across the way you face (same line
// hunterPeekLine gives the game). Run in: nothing (it runs all the way to you).
// hunter-stop-v1 (2 Dec 2026): "Where it stops: At a spot I pick". hunterStop { x, z } = the red dot you drag on the
// map: the Hunter runs there around walls (not stopping when it sees you), then fights from there (Wide peek once:
// swings out from that spot) and does not come closer. null = stops when it sees you (as before). Not for Run in.
export function hunterStopOf(bot) {
  const s = bot && bot.move === "hunter" && !isHunter2(bot) && bot.hunterFight !== "rush" ? bot.hunterStop : null;
  return s && Number.isFinite(s.x) && Number.isFinite(s.z) ? { x: s.x, z: s.z } : null;
}
export function hunterMarks(bot, drill) {
  if (!bot || bot.move !== "hunter" || isHunter2(bot) || !drill || !drill.start) return null;
  const st = drill.start;
  if (bot.hunterFight === "rush") return null;
  if (hunterStopOf(bot)) return null; // hunter-stop-v1: the stop dot replaces the peek line / ring
  if (bot.hunterFight === "peek") {
    const p = hunterPeekLine(bot, st, drill), { a, b } = hunterPeekSeg(bot, drill);
    return { kind: "line", center: { x: (a.x + b.x) / 2, z: (a.z + b.z) / 2 }, a, b, label: `PEEK LINE · ${p.peekDist.toFixed(1)} m` };
  }
  const r = Math.max(HUNTER_HOLD[0], Math.min(HUNTER_HOLD[1], Number.isFinite(bot.hunterHold) ? bot.hunterHold : 10));
  return { kind: "ring", center: { x: st.x, z: st.z }, r, label: `${bot.hunterFight === false ? "STOPS" : "FIGHTS"} WITHIN ${r} m` };
}

// hunter-preview-v1 (30 Nov 2026): Preview moves for a Hunter. A small copy of the game's aimRushUpdate (BiMsX6Xn.js,
// rush-bot-v1 .. rush-peek-v9) with you standing still at your start: the same 0.5 m path grid (bot radius 0.45 m)
// around built boxes / walls / the arena edges / the Aim Rush maps' cover, run speed, then per "When it gets to you":
// Stand still (stops once it sees you within hunterHold, A-D hunterJiggle), Swing + A-D (A-D swings, closes to 7 m),
// Wide peek once (one wide swing past the peek line, then stands) or Run in (runs to you, leaves). Sight is a flat
// check against solids that reach eye height (no map walls on maps without Aim Rush cover, like the game's grid).
// Returns { frames: [x, z, shown, ...] at HUNTER_PREVIEW_HZ, seconds } playing each of its spots once.
export const HUNTER_PREVIEW_HZ = 20;
function obbHit(b, x, z, pad) {
  for (let q = 0; q + 5 < b.length; q += 6) {
    const c = b[q + 4], sn = b[q + 5], dx = x - b[q], dz = z - b[q + 1], lx = dx * c + dz * sn, lz = -dx * sn + dz * c;
    if (Math.abs(lx) < b[q + 2] + pad && Math.abs(lz) < b[q + 3] + pad) return true;
  }
  return false;
}
// hunter-map-walls-v1 (1 Dec 2026): on a VALORANT map a Hunter walks a grid made from the map's real floors (the
// Studio's wallLevels: nav mesh + standable tops + built tops), stored in the compiled drill (behavior.walk) and used
// by both this preview and the game (aimRushGrid / aimRushUpdate). Cells of WALK_C m around your start and the
// Hunter's spots (+ WALK_MARGIN); flood from those points over standable floor with pathBlocked's rules (step up
// <= 0.45 m, drop <= 2.5 m, no floor = wall), each cell keeps the floor height the flood reached (two storeys stay
// apart). A cell also needs floor at its 4 edge midpoints (0.25 m out: with the nav mesh's own gap that keeps the
// body off walls). Built walls / blocks still block as before. Null where it does not apply (training range, the
// Aim Rush / Aim Reflex arenas in MAP_SOLIDS, no map floors loaded): then everything runs as before.
const WALK_C = 0.5, WALK_MARGIN = 15, WALK_CAP = 160000, WALK_Q = 0.02, WALK_CLIMB = 0.6;
export const walkApplies = (drill) => !!(drill && drill.place && drill.place !== "range" && !MAP_SOLIDS[drill.place]);
export function hunterMapGrid(drill, bot, levels) {
  if (!levels || !walkApplies(drill) || !drill.start) return null;
  // Every spot of the Hunter shares one grid: the box is made from the drill's own item (a spot's copy has moved x/z).
  const own = (drill.items || []).find((i) => i.id === bot.id) || bot;
  const ok = (p) => p && Number.isFinite(p.x) && Number.isFinite(p.z);
  const pts = [drill.start, own, ...(Array.isArray(own.spots) ? own.spots : []), ...(isHunter2(own) ? [...h2pts(own.hunterDots, H2_MAX_DOTS), ...h2pts(own.hunterVias, H2_MAX_VIAS)] : [])].filter(ok);
  const C = WALK_C;
  let box = null;
  for (const m of [WALK_MARGIN, 10, 5]) {
    const x0 = Math.floor((Math.min(...pts.map((p) => p.x)) - m) / C) * C, x1 = Math.ceil((Math.max(...pts.map((p) => p.x)) + m) / C) * C;
    const z0 = Math.floor((Math.min(...pts.map((p) => p.z)) - m) / C) * C, z1 = Math.ceil((Math.max(...pts.map((p) => p.z)) + m) / C) * C;
    const w = Math.round((x1 - x0) / C), h = Math.round((z1 - z0) / C);
    if (w * h <= WALK_CAP) { box = { x0, z0, w, h }; break; }
  }
  if (!box) return null;
  const { x0, z0, w, h } = box, n = w * h;
  // Floor heights on a 0.25 m lattice (cell centres and edge midpoints), each asked once.
  const cache = new Map();
  const lv = (x, z) => {
    const ix = Math.round(x * 4), iz = Math.round(z * 4), k = ix * 1048576 + iz;
    let v = cache.get(k);
    if (v === undefined) { v = levels(ix / 4, iz / 4) || []; cache.set(k, v); }
    return v;
  };
  const pick = (list, y, up, down) => { let best = null; for (const l of list) if (l <= y + up && l >= y - down && (best === null || Math.abs(l - y) < Math.abs(best - y))) best = l; return best; };
  const cx = (k) => x0 + ((k % w) + 0.5) * C, cz = (k) => z0 + (Math.floor(k / w) + 0.5) * C;
  // hunter-walls-v2: levels.wall(a, b) (Studio map-data wall test) = a wall between two points. Fracture, Pearl and
  // Corrode have no nav mesh, so floors alone don't show walls standing on them: a cell needs WALL_GAP m (0.2: peeking hugs corners) of room around
  // it at chest height, and a step from cell to cell must not cross a wall at knee or chest height.
  const W = typeof levels.wall === "function" ? levels.wall : null, WALL_GAP = 0.2;
  const free = (k, y) => {
    const x = cx(k), z = cz(k);
    for (const [ox, oz] of [[0.25, 0], [-0.25, 0], [0, 0.25], [0, -0.25]]) if (pick(lv(x + ox, z + oz), y, STEP_UP, STEP_UP) === null) return false;
    if (W) for (const [ox, oz] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) if (W(x, y + 1.0, z, x + ox * WALL_GAP, y + 1.0, z + oz * WALL_GAP)) return false;
    return !solidAt(drill, x, y, z);
  };
  const crosses = (c, y, k, l) => !!W && (W(cx(c), y + 0.6, cz(c), cx(k), l + 0.6, cz(k)) || W(cx(c), y + 1.3, cz(c), cx(k), l + 1.3, cz(k)));
  const hgt = new Float32Array(n).fill(NaN), queue = new Int32Array(n);
  let tail = 0;
  // flood seeds: your start and the Hunter's own spawn spots (where it really stands); peek spots and ways in only widen
  // the box (hunter-walls-v2: a peek spot pressed against a wall must not become a free island it can never reach)
  const seeds = [drill.start, own, ...(Array.isArray(own.spots) ? own.spots : [])].filter(ok);
  for (const p of seeds) {
    const gx = Math.floor((p.x - x0) / C), gz = Math.floor((p.z - z0) / C);
    if (gx < 1 || gz < 1 || gx >= w - 1 || gz >= h - 1) continue;
    const k = gz * w + gx;
    if (!Number.isNaN(hgt[k])) continue;
    const list = lv(cx(k), cz(k)), y0 = Number.isFinite(p.y) ? p.y : 0;
    let y = null; for (const l of list) if (y === null || Math.abs(l - y0) < Math.abs(y - y0)) y = l;
    // A spot always gets its own cell (placed on a crate edge, say): the bot may step out of it.
    hgt[k] = y === null || Math.abs(y - y0) > 1.5 ? y0 : y; queue[tail++] = k;
  }
  let head = 0;
  while (head < tail) {
    const c = queue[head++], gx = c % w, gz = (c - gx) / w, y = hgt[c];
    for (const [ox, oz] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
      const nx = gx + ox, nz = gz + oz;
      if (nx < 1 || nz < 1 || nx >= w - 1 || nz >= h - 1) continue; // the box's own edge stays a wall
      const k = nz * w + nx;
      if (!Number.isNaN(hgt[k])) continue;
      // walk centre -> edge midpoint -> next centre, like pathBlocked
      const m = pick(lv(cx(c) + ox * C / 2, cz(c) + oz * C / 2), y, STEP_UP, DROP);
      if (m === null) continue;
      const l = pick(lv(cx(k), cz(k)), m, STEP_UP, DROP);
      if (l === null || !free(k, l) || crosses(c, y, k, l)) continue;
      hgt[k] = l; queue[tail++] = k;
    }
  }
  const block = new Uint8Array(n);
  for (let k = 0; k < n; k++) block[k] = Number.isNaN(hgt[k]) ? 1 : 0;
  return { x0, z0, c: C, w, h, block, hgt, cells: tail };
}
// Packed for the compiled drill: runs = blocked / free cells as alternating run lengths (varints, blocked first),
// ys = the free cells' heights in WALK_Q steps from `base`, as zigzag varint differences from the previous free cell
// (a 0 is followed by how many more 0s); both base64.
const b64 = (bytes) => { let s = ""; for (let i = 0; i < bytes.length; i += 8192) s += String.fromCharCode.apply(null, bytes.subarray(i, i + 8192)); return btoa(s); };
export function packWalk(g) {
  const out = [], runs = [];
  let base = Infinity; for (let k = 0; k < g.block.length; k++) if (!g.block[k]) base = Math.min(base, g.hgt[k]);
  if (!Number.isFinite(base)) base = 0;
  base = Math.round(base * 100) / 100;
  const varint = (v, to = out) => { while (v > 127) { to.push((v & 127) | 128); v = Math.floor(v / 128); } to.push(v); };
  let cur = 1, len = 0;
  for (let k = 0; k < g.block.length; k++) { const b = g.block[k] ? 1 : 0; if (b === cur) len++; else { varint(len, runs); cur = b; len = 1; } }
  varint(len, runs);
  let prev = 0, zeros = 0;
  const flush = () => { if (zeros) { varint(0); varint(zeros - 1); zeros = 0; } };
  for (let k = 0; k < g.block.length; k++) {
    if (g.block[k]) continue;
    const q = Math.round((g.hgt[k] - base) / WALK_Q), d = q - prev; prev = q;
    if (d === 0) { zeros++; continue; }
    flush(); varint(d < 0 ? -2 * d - 1 : 2 * d);
  }
  flush();
  return { x0: g.x0, z0: g.z0, c: g.c, w: g.w, h: g.h, base, q: WALK_Q, runs: b64(Uint8Array.from(runs)), ys: b64(Uint8Array.from(out)) };
}
// The same decoding as the game's aimRushWalk (BiMsX6Xn.js): { x0, z0, c, w, h, block, hgt }.
export function unpackWalk(p) {
  const raw = (s) => Uint8Array.from(atob(s), (ch) => ch.charCodeAt(0));
  const rs = raw(p.runs), ys = raw(p.ys), n = p.w * p.h, block = new Uint8Array(n), hgt = new Float32Array(n).fill(NaN);
  let i = 0, q = 0, run = 0;
  const varint = () => { let v = 0, m = 1, b; do { b = ys[i++]; v += (b & 127) * m; m *= 128; } while (b & 128); return v; };
  // runs: blocked, free, blocked, ... cell counts
  for (let r = 0, k = 0, on = 1; r < rs.length && k < n; on ^= 1) { let v = 0, m = 1, b; do { b = rs[r++]; v += (b & 127) * m; m *= 128; } while (b & 128); if (on) block.fill(1, k, Math.min(n, k + v)); k += v; }
  for (let k = 0; k < n; k++) {
    if (block[k]) continue;
    if (run > 0) run--;
    else { const v = varint(); if (v === 0) run = varint(); else q += v & 1 ? -(v + 1) / 2 : v / 2; }
    hgt[k] = p.base + q * p.q;
  }
  return { x0: p.x0, z0: p.z0, c: p.c, w: p.w, h: p.h, block, hgt };
}
// Height of the floor under (x, z) on a walk grid: blended between the 4 nearest cell centres (smooth ramps); a
// blocked neighbour or one more than WALK_CLIMB away (a ledge) counts as the cell's own height. Same as the game's.
export function walkFloor(g, x, z) {
  const C = g.c, fx = (x - g.x0) / C - 0.5, fz = (z - g.z0) / C - 0.5;
  const cl = (v, hi) => Math.max(0, Math.min(hi, v));
  const own = cl(Math.floor((z - g.z0) / C), g.h - 1) * g.w + cl(Math.floor((x - g.x0) / C), g.w - 1), y0 = g.hgt[own];
  if (Number.isNaN(y0)) return null;
  const ix = Math.floor(fx), iz = Math.floor(fz), tx = fx - ix, tz = fz - iz;
  const at = (a, b) => { const k = cl(b, g.h - 1) * g.w + cl(a, g.w - 1), y = g.hgt[k]; return Number.isNaN(y) || Math.abs(y - y0) > WALK_CLIMB ? y0 : y; };
  const a = at(ix, iz) + (at(ix + 1, iz) - at(ix, iz)) * tx, b = at(ix, iz + 1) + (at(ix + 1, iz + 1) - at(ix, iz + 1)) * tx;
  return a + (b - a) * tz;
}
function hunterGrid(drill, bot, spawns, map = null) {
  const ms = mirrorSolids(drill, bot.y || 0), solids = ms.solids || [], eye = mirrorSolids(drill, (bot.y || 0) + 1.2).solids || [];
  // hunter-map-walls-v1: the map's walk grid (built walls / blocks still added below, like the game)
  const walk = map && map.levels ? hunterMapGrid(drill, bot, map.levels) : null;
  let bd = ms.bounds;
  if (walk) bd = [walk.x0, walk.x0 + walk.w * walk.c, walk.z0, walk.z0 + walk.h * walk.c];
  if (!bd) { const xs = [drill.start.x, ...spawns.map((p) => p.x)], zs = [drill.start.z, ...spawns.map((p) => p.z)]; bd = [Math.min(-20, ...xs) - 5, Math.max(20, ...xs) + 5, Math.min(-20, ...zs) - 5, Math.max(20, ...zs) + 5]; }
  const C = 0.5, R = 0.45, w = Math.max(1, Math.ceil((bd[1] - bd[0]) / C)), h = Math.max(1, Math.ceil((bd[3] - bd[2]) / C)), block = new Uint8Array(w * h);
  for (let gz = 0; gz < h; gz++) for (let gx = 0; gx < w; gx++) {
    const x = bd[0] + (gx + 0.5) * C, z = bd[2] + (gz + 0.5) * C;
    if (walk ? walk.block[gz * w + gx] || obbHit(solids, x, z, R) : x < bd[0] + R || x > bd[1] - R || z < bd[2] + R || z > bd[3] - R || obbHit(solids, x, z, R)) block[gz * w + gx] = 1;
  }
  const hgt = walk ? walk.hgt : null;
  const cell = (x, z) => Math.max(0, Math.min(h - 1, Math.floor((z - bd[2]) / C))) * w + Math.max(0, Math.min(w - 1, Math.floor((x - bd[0]) / C)));
  const center = (k) => ({ x: bd[0] + ((k % w) + 0.5) * C, z: bd[2] + (Math.floor(k / w) + 0.5) * C });
  // Distance field to a goal (8 neighbours, no corner cutting); a blocked goal cell moves to the nearest free one.
  const fieldTo = (tx, tz) => {
  let goal = cell(tx, tz);
  if (block[goal]) {
    const cx = goal % w, cz = (goal - cx) / w; let best = -1, bb = 1e9;
    for (let oz = -6; oz <= 6; oz++) for (let ox = -6; ox <= 6; ox++) { const nx = cx + ox, nz = cz + oz; if (nx < 0 || nz < 0 || nx >= w || nz >= h || block[nz * w + nx]) continue; const d = ox * ox + oz * oz; if (d < bb) { bb = d; best = nz * w + nx; } }
    if (best >= 0) goal = best;
  }
  const dist = new Float32Array(w * h).fill(Infinity), queue = new Int32Array(w * h);
  let head = 0, tail = 0; dist[goal] = 0; queue[tail++] = goal;
  while (head < tail) {
    const c = queue[head++], cx = c % w, cz = (c - cx) / w;
    for (let oz = -1; oz <= 1; oz++) for (let ox = -1; ox <= 1; ox++) {
      if (!ox && !oz) continue; const nx = cx + ox, nz = cz + oz; if (nx < 0 || nz < 0 || nx >= w || nz >= h) continue;
      const k = nz * w + nx; if (block[k] || dist[k] !== Infinity) continue;
      if (ox && oz && (block[cz * w + nx] || block[nz * w + cx])) continue;
      if (hgt && (hgt[c] - hgt[k] > WALK_CLIMB || hgt[k] - hgt[c] > DROP)) continue; // the bot walks k -> c
      dist[k] = dist[c] + 1; queue[tail++] = k;
    }
  }
  return dist;
  };
  const dist = fieldTo(drill.start.x, drill.start.z);
  // Stuck inside a blocked cell (placed in a box or past the edge): it may step out.
  // hunter-map-walls-v1: on a walk grid a step from one cell to the next may not climb more than WALK_CLIMB or drop more than DROP.
  const stepOk = (a, b) => !block[b] && (!hgt || a === b || (hgt[b] - hgt[a] <= WALK_CLIMB && hgt[a] - hgt[b] <= DROP));
  const clear = (ax, az, bx, bz) => {
    if (!hgt) { if (block[cell(ax, az)]) return true; const n = Math.ceil(Math.hypot(bx - ax, bz - az) / (C * 0.5)); for (let k = 1; k <= n; k++) if (block[cell(ax + (bx - ax) * k / n, az + (bz - az) * k / n)]) return false; return true; }
    let p = cell(ax, az); if (block[p]) return true;
    const n = Math.ceil(Math.hypot(bx - ax, bz - az) / (C * 0.5));
    for (let k = 1; k <= n; k++) { const q = cell(ax + (bx - ax) * k / n, az + (bz - az) * k / n); if (!stepOk(p, q)) return false; p = q; }
    return true;
  };
  const floor = (x, z) => (walk ? walkFloor(walk, x, z) : null);
  const youEye = (walk ? floor(drill.start.x, drill.start.z) ?? drill.start.y ?? 0 : 0) + 1.6;
  const sees = (ax, az) => {
    const P = drill.start, n = Math.ceil(Math.hypot(P.x - ax, P.z - az) / 0.2);
    for (let k = 1; k < n; k++) if (obbHit(eye, ax + (P.x - ax) * k / n, az + (P.z - az) * k / n, 0)) return false;
    // the map's own walls, eye to eye (bot + 1.5 m, like the game's canSee)
    if (walk && map.sight) { const by = (floor(ax, az) ?? bot.y ?? 0) + 1.5; if (!map.sight(ax, by, az, P.x, youEye, P.z)) return false; }
    return true;
  };
  // Next waypoint: the farthest cell down the distance field that is in a straight clear line.
  const nextOn = (dist, x, z, fb) => {
    let k = cell(x, z), best = null;
    for (let i = 0; i < 40 && dist[k] > 0 && dist[k] !== Infinity; i++) {
      const cx = k % w, cz = (k - cx) / w; let nk = -1;
      for (let oz = -1; oz <= 1; oz++) for (let ox = -1; ox <= 1; ox++) { const nx = cx + ox, nz = cz + oz; if (nx < 0 || nz < 0 || nx >= w || nz >= h) continue; const j = nz * w + nx; if (dist[j] < dist[nk < 0 ? k : nk]) nk = j; }
      if (nk < 0) break; k = nk;
      const c = center(k); if (clear(x, z, c.x, c.z)) best = c;
    }
    return best || fb;
  };
  const next = (x, z) => nextOn(dist, x, z, { x: drill.start.x, z: drill.start.z });
  // hunter-stop-v1: the way to its stop spot
  const stop = hunterStopOf(bot), stopField = stop ? fieldTo(stop.x, stop.z) : null;
  const toStop = (x, z) => nextOn(stopField, x, z, stop), stopDist = (x, z) => (stopField ? stopField[cell(x, z)] : Infinity);
  // hunter-v2: the way to any point (fields cached per point)
  const fields = new Map();
  const pathTo = (tx, tz) => {
    const k = Math.round(tx * 100) + "," + Math.round(tz * 100);
    let f = fields.get(k); if (!f) { f = fieldTo(tx, tz); fields.set(k, f); }
    return { next: (x, z) => nextOn(f, x, z, { x: tx, z: tz }), d: (x, z) => f[cell(x, z)], blocked: !!block[cell(tx, tz)] };
  };
  const stopBlocked = stop ? !!block[cell(stop.x, stop.z)] : false; // a spot in a wall: it stops on the nearest free cell
  return { clear, sees, next, block, cell, stepOk, floor, walk, stop, toStop, stopDist, stopBlocked, pathTo };
}
// map (hunter-map-walls-v1, optional): { levels, sight } from the Studio (wallLevels + map-data sight) once the map has
// loaded; on a VALORANT map the Hunter then walks the same walk grid the game gets. Without it: as before.
// hunter-v2: preview of the new Hunter: H2_PREVIEW_RUNS appearances (cycling its spawn spots), each a new random plan
// (seed: the Creator's "Show another random run"), the same rules as the game's aimHunter2Update with you standing still
// at your start (no reactions to your aim or shots). paths: one per leg (run in -> stop -> its peek), legs: plan text.
export const H2_PREVIEW_RUNS = 4;
export function hunter2PreviewTrack(bot, drill, map = null, seed = 1) {
  const spawns = [{ x: bot.x, z: bot.z, y: bot.y }, ...((Array.isArray(bot.spots) ? bot.spots : []).map((s) => ({ x: s.x, z: s.z, y: s.y })))];
  const G = hunterGrid(drill, { ...bot, hunterStop: null }, spawns, map), P = drill.start, dt = 1 / HUNTER_PREVIEW_HZ;
  const { dots, vias, moves, after, fights, chaos } = hunter2Parts(bot);
  let sd = [...String(bot.id) + ":" + seed].reduce((a, c) => (a * 31 + c.charCodeAt(0)) >>> 0, 7);
  const rnd = () => ((sd = (sd * 1103515245 + 12345) >>> 0) / 4294967296), Rr = (a, b) => a + rnd() * (b - a), pick = (a) => a[Math.min(a.length - 1, Math.floor(rnd() * a.length))];
  const JG = 18, JV = Math.sqrt(2 * JG * DEFAULT_JUMP_HEIGHT), JT = 2 * JV / JG;
  const frames = [], paths = [], legs = [];
  let memCombo = null;
  for (let a = 0; a < H2_PREVIEW_RUNS; a++) {
    const sp = spawns[a % spawns.length], speed = botSpeed(bot) * (1 + (rnd() - 0.5) * 0.24 * chaos);
    let x = sp.x, z = sp.z, t = 0, lastDot = -1, lastMove = null, ph = "in", route = [], ri = 0, mv = "wide", af = "hold", di = -1, fs = "stand";
    let until = 0, fx = 0, fz = 0, seen = 0, blind = 0, fdur = 1, cx = 0, cz = 0, jt = -9, jn = 0, cr = 0, jl = 0, jph = 0, jx = 0, jz = 0, jsd = 1, ad = 0, adEnd = 0, adSide = 1, peeks = 0, pushT = 0;
    let leg = null, trail = [], bd, bt = 0;
    const go = (gx, gz, v) => {
      const dx = gx - x, dz = gz - z, d = Math.hypot(dx, dz), s = Math.min(d, v * dt);
      if (d > 1e-6) {
        const nx = x + dx / d * s, nz = z + dz / d * s, c0 = G.cell(x, z);
        if (G.walk) { if (G.block[c0] || G.stepOk(c0, G.cell(nx, nz))) { x = nx; z = nz; } else if (G.stepOk(c0, G.cell(nx, z))) x = nx; else if (G.stepOk(c0, G.cell(x, nz))) z = nz; }
        else if (G.block[c0] || !G.block[G.cell(nx, nz)]) { x = nx; z = nz; }
      }
      return d - s;
    };
    const newLeg = () => { leg = { pts: [{ x, z }], stopIdx: -1, stop: null }; paths.push(leg); };
    const plan = () => {
      let best = null;
      for (let k = 0; k < 10; k++) {
        let c = dots.map((_, j) => j).filter((j) => j !== lastDot); if (!c.length) c = dots.map((_, j) => j);
        const d0 = dots.length ? pick(c) : -1, v0 = vias.length ? Math.floor(rnd() * vias.length) : -1;
        let m0 = pick(moves); if (moves.length > 1 && m0 === lastMove) m0 = pick(moves.filter((m) => m !== lastMove));
        const a0 = pick(after), combo = d0 + "|" + v0 + "|" + m0 + "|" + a0;
        best = { d0, v0, m0, a0, combo }; if (combo !== memCombo) break;
      }
      memCombo = best.combo; di = best.d0; mv = best.m0; af = best.a0; lastDot = di; lastMove = mv;
      const end = di >= 0 ? { x: dots[di].x, z: dots[di].z, dot: 1 } : { you: 1 };
      route = [];
      if (best.v0 >= 0 && Math.hypot(vias[best.v0].x - x, vias[best.v0].z - z) > 1.5) route.push({ ...vias[best.v0], via: 1 });
      else if (!vias.length && chaos > 0) {
        const tx = end.you ? P.x : end.x, tz = end.you ? P.z : end.z, L = Math.hypot(tx - x, tz - z);
        if (L > 6) {
          const f = Rr(0.35, 0.65), o = (rnd() * 2 - 1) * (1 + 3 * chaos), qx = (tz - z) / L, qz = -(tx - x) / L, vx = x + (tx - x) * f + qx * o, vz = z + (tz - z) * f + qz * o;
          if (!G.block[G.cell(vx, vz)] && G.pathTo(tx, tz).d(vx, vz) < 1e9) route.push({ x: vx, z: vz, via: 1 });
        }
      }
      route.push(end); ri = 0; ph = "in"; trail = []; bd = undefined;
      legs.push(`${dots.length ? `spot ${di + 1}` : "where it sees you"} · ${(H2_MOVES.find((m) => m[0] === mv) || [0, mv])[1]} · ${(H2_AFTER.find((m) => m[0] === af) || [0, af])[1]}`);
      newLeg();
    };
    const markStop = () => { leg.pts.push({ x, z }); leg.stopIdx = leg.pts.length - 1; leg.stop = { x, z }; };
    const startFight = () => { ph = "fight"; seen = 0; blind = 0; fdur = af === "push" ? Rr(1, 2.5) : Rr(0.8, 2.2); fs = mv === "crouch" ? "crouch" : mv === "jump" ? "jump" : pick(fights); ad = 0; adEnd = t + Rr(0.35, 0.7); jn = t; };
    const startPeek = (ux, uz) => {
      peeks++;
      if (mv === "hold") { startFight(); return; }
      const px = -uz, pz = ux, len = mv === "crouch" ? Rr(1.5, 2.5) : Rr(2.5, 3.5) + chaos * Rr(-0.6, 0.8);
      const reach = (s) => { for (const f of [1, 0.8, 0.6, 0.45, 0.3]) if (G.clear(x, z, x + px * s * len * f + ux * 0.8, z + pz * s * len * f + uz * 0.8)) return len * f; return 0; };
      let side = rnd() < 0.5 ? -1 : 1; const r1 = reach(side), r2 = reach(-side); if (r2 > r1 + 0.3 || (r1 < 1 && r2 >= 1)) side = -side; const got = Math.max(r1, r2);
      if (got >= 1) { fx = x + px * side * got + ux * 0.8; fz = z + pz * side * got + uz * 0.8; } else { fx = x + ux * 1.5; fz = z + uz * 1.5; }
      ph = "swing"; until = t + 1; if (mv === "jump") jt = t;
    };
    plan();
    const early = rnd() < 0.25 * chaos;
    while (t < 16) {
      const dx = P.x - x, dz = P.z - z, far = Math.hypot(dx, dz) || 1e-6, ux = dx / far, uz = dz / far, px = -uz, pz = ux, see = G.sees(x, z);
      let fighting = false;
      if (ph === "in") {
        const tg = route[ri];
        if (!trail.length || Math.hypot(trail[trail.length - 1].x - x, trail[trail.length - 1].z - z) > 0.5) trail.push({ x, z });
        if (tg.you) { if ((see && far < 40) || far < 2.5) { markStop(); ph = "pre"; until = t; } else { const n = G.next(x, z); go(n.x, n.z, speed); } }
        else {
          const pt = G.pathTo(tg.x, tg.z), d = pt.d(x, z), ds = Math.hypot(tg.x - x, tg.z - z);
          // as near as it gets: no closer (field steps) for 1 s (hunter-walls-v2, game aimH2Stuck)
          if (bd === undefined || d < bd) { bd = d; bt = t; }
          const stuck = t - bt > 1;
          if (tg.via && (ds < 1 || !(d < 1e9) || (pt.blocked && d <= 1) || stuck)) { ri++; bd = undefined; }
          else if (!tg.via && (ds < 0.15 || !(d < 1e9) || (pt.blocked && d <= 1) || stuck)) { bd = undefined; markStop(); ph = "pre"; until = mv === "delay" ? t + Rr(0.3, 0.3 + 1.7 * (0.3 + 0.7 * chaos)) : t; if (mv === "jiggle") { jl = rnd() < 0.5 ? 1 : 2; jph = 1; jx = x; jz = z; jsd = rnd() < 0.5 ? -1 : 1; if (!G.clear(x, z, x + px * jsd * 0.6, z + pz * jsd * 0.6)) jsd = -jsd; fx = x + px * jsd * 0.6; fz = z + pz * jsd * 0.6; until = t + 0.45; } }
          else { const n = pt.next(x, z); go(n.x, n.z, speed); if (early && see && far < 25 && t > 0.5 && route[ri].dot) { markStop(); ph = "pre"; until = t; } }
        }
      } else if (ph === "pre") {
        if (jl > 0) {
          if (jph === 3) { if (t >= until) { jph = 1; fx = jx + px * jsd * 0.6; fz = jz + pz * jsd * 0.6; until = t + 0.45; } }
          else if (go(fx, fz, speed) < 0.12 || t >= until) { if (jph === 1) { jph = 2; fx = jx; fz = jz; until = t + 0.45; } else { jl--; jph = 3; until = t + Rr(0.15, 0.35); if (jl === 0) startPeek(ux, uz); } }
        } else if (t >= until) startPeek(ux, uz);
      } else if (ph === "swing") {
        if (go(fx, fz, speed) < 0.12 || t >= until) startFight();
      } else if (ph === "fight") {
        fighting = true;
        if (see) { seen += dt; blind = 0; } else blind += dt;
        if (fs === "ad") {
          if (ad === 1) { if (go(fx, fz, speed) < 0.1 || t >= adEnd) { ad = 0; adEnd = t + Rr(0.35, 0.7); } }
          else if (t >= adEnd && see) { const s2 = rnd() < 0.7 ? -adSide : adSide, L = Rr(1.2, 2.4); let tx = x + px * s2 * L, tz = z + pz * s2 * L; for (let k = 0; k < 4 && !G.clear(x, z, tx, tz); k++) { tx = x + (tx - x) * 0.6; tz = z + (tz - z) * 0.6; } adSide = s2; if (Math.hypot(tx - x, tz - z) > 0.6) { fx = tx; fz = tz; ad = 1; adEnd = t + 0.8; } else adEnd = t + 0.3; }
        }
        // preview: an appearance ends after its 2nd peek's fight (or a held angle after 2.5 s)
        if (af === "push" && seen > fdur) { ph = "push"; pushT = t; }
        else if ((af === "repeek" && seen > fdur && peeks < 2) || (blind > 4 && peeks < 2)) {
          let c = null; for (let k = trail.length - 1; k >= 0; k--) { const q = trail[k]; if (Math.hypot(q.x - x, q.z - z) < 2) continue; if (!c) c = q; if (!G.sees(q.x, q.z)) { c = q; break; } }
          ph = "back"; cx = c ? c.x : x; cz = c ? c.z : z; until = t + 3; newLeg();
        } else if (seen > Math.max(2.5, fdur) || blind > 4) break;
      } else if (ph === "back") {
        if (go(...Object.values(G.pathTo(cx, cz).next(x, z)), speed) < 0.4 || Math.hypot(cx - x, cz - z) < 0.4 || t >= until) { ph = "wait"; until = t + Rr(0.3, 0.3 + 1.2 * chaos); }
      } else if (ph === "wait") {
        if (t >= until) { const keep = leg; plan(); paths.pop(); leg = keep; }
      } else if (ph === "push") {
        fighting = true;
        if (far < 7 && see) { if (t - pushT > 2.5) break; } else { const n = G.next(x, z); go(n.x, n.z, speed); }
        if (t - pushT > 5) break;
      }
      if (fighting && fs === "jump" && t - jt >= JT && t >= jn) { jt = t; jn = t + JT + Rr(0.6, 1.6); }
      const el = t - jt, up = el < JT ? JV * el - 0.5 * JG * el * el : 0;
      cr += Math.max(-dt / 0.15, Math.min(dt / 0.15, (fighting && fs === "crouch" && ad !== 1 ? 1 : 0) - cr));
      frames.push(+x.toFixed(3), +z.toFixed(3), 1, +Math.max(0, up).toFixed(3), +cr.toFixed(2));
      if (Math.hypot(x - leg.pts[leg.pts.length - 1].x, z - leg.pts[leg.pts.length - 1].z) > 0.4) leg.pts.push({ x, z });
      t += dt;
    }
    leg.pts.push({ x, z });
    for (const l of paths) if (l.stopIdx < 0) { l.stopIdx = l.pts.length - 1; l.stop = l.stop || l.pts[l.pts.length - 1]; }
    for (let k = 0; k < HUNTER_PREVIEW_HZ * 0.8; k++) frames.push(+x.toFixed(3), +z.toFixed(3), 0, 0, 0);
  }
  // hunter-walls-v2: spots / ways in it can't stand on (in a wall, too tight, unreachable): the Creator draws them hollow
  const fits = (p) => { const r = G.pathTo(p.x, p.z); return !r.blocked && r.d(bot.x, bot.z) < 1e9; };
  return { frames, stride: 5, seconds: frames.length / 5 / HUNTER_PREVIEW_HZ, paths, legs, dotFits: dots.map(fits), viaFits: vias.map(fits) };
}
export function hunterPreviewTrack(bot, drill, map = null) {
  const spawns = [{ x: bot.x, z: bot.z, y: bot.y }, ...((Array.isArray(bot.spots) ? bot.spots : []).map((s) => ({ x: s.x, z: s.z, y: s.y })))];
  const G = hunterGrid(drill, bot, spawns, map), P = drill.start, dt = 1 / HUNTER_PREVIEW_HZ, speed = botSpeed(bot);
  const mode = bot.hunterFight === "rush" ? "rush" : bot.hunterFight === "peek" ? "peek" : bot.hunterFight === false ? "still" : "swing";
  const hold = Math.max(HUNTER_HOLD[0], Math.min(HUNTER_HOLD[1], Number.isFinite(bot.hunterHold) ? bot.hunterHold : 10));
  const jig = mode === "still" ? 0 : Math.max(HUNTER_JIGGLE[0], Math.min(HUNTER_JIGGLE[1], Number.isFinite(bot.hunterJiggle) ? bot.hunterJiggle : 0));
  const pl = mode === "peek" ? hunterPeekLine(bot, P, drill) : null;
  let seed = [...String(bot.id)].reduce((a, c) => (a * 31 + c.charCodeAt(0)) >>> 0, 7);
  const rnd = () => ((seed = (seed * 1103515245 + 12345) >>> 0) / 4294967296);
  const frames = [], paths = [];
  // rush-pose-v1: same rules as the game patch (crouch while stopped in a fight, jumps of 1.15 m, 18 m/s² here).
  const poseOf = mode === "rush" ? "stand" : ["crouch", "jump", "random"].includes(bot.hunterPose) ? bot.hunterPose : "stand";
  const JG = 18, JV = Math.sqrt(2 * JG * DEFAULT_JUMP_HEIGHT), JT = 2 * JV / JG;
  for (const sp of spawns) {
    let x = sp.x, z = sp.z, t = 0, fightT = 0, state = "run", tx = 0, tz = 0, until = 0, side = rnd() < 0.5 ? -1 : 1;
    let jigDone = false, jx = 0, jz = 0, jl = 0, jph = 0;
    let was = false, pose = "stand", jumpAt = -9, nextJump = 0, cr = 0, stop = null;
    let arrived = false, arrivedAt = 0, stopIdx = -1; // hunter-stop-v1
    const pts = [{ x, z }];
    let prevAhead = pl ? (x - pl.peekFrom.x) * pl.peekDir.x + (z - pl.peekFrom.z) * pl.peekDir.z : 0;
    const nearSide = pl ? prevAhead < pl.peekDist : false; // spawned on your side of the line
    const go = G.walk
      // hunter-map-walls-v1: like the game, a move into a blocked (or too high) cell slides along it instead
      ? (gx, gz, v) => {
        const dx = gx - x, dz = gz - z, d = Math.hypot(dx, dz), s = Math.min(d, v * dt);
        if (d > 1e-6) {
          const c0 = G.cell(x, z), nx = x + dx / d * s, nz = z + dz / d * s;
          if (G.block[c0] || G.stepOk(c0, G.cell(nx, nz))) { x = nx; z = nz; }
          else if (G.stepOk(c0, G.cell(nx, z))) x = nx;
          else if (G.stepOk(c0, G.cell(x, nz))) z = nz;
        }
        return d - s;
      }
      : (gx, gz, v) => { const dx = gx - x, dz = gz - z, d = Math.hypot(dx, dz), s = Math.min(d, v * dt); if (d > 1e-6 && (G.block[G.cell(x, z)] || !G.block[G.cell(x + dx / d * s, z + dz / d * s)])) { x += dx / d * s; z += dz / d * s; } return d - s; };
    const run = () => { const n = G.next(x, z); go(n.x, n.z, speed); };
    let lx = x, lz = z;
    while (t < 20 && fightT < 3.5) {
      const stepPrev = Math.hypot(x - lx, z - lz); // how far it moved last frame (hunter-stop-v1: stuck short of its spot)
      lx = x; lz = z;
      const dx = P.x - x, dz = P.z - z, far = Math.hypot(dx, dz) || 1e-6, see = G.sees(x, z), ux = dx / far, uz = dz / far, px = -uz, pz = ux;
      // hunter-stop-v1: runs to its stop spot first (ignores you on the way); there it starts its fight
      let going = false, kick = false;
      if (G.stop && !arrived) { const ds = Math.hypot(G.stop.x - x, G.stop.z - z);
        // there: on the dot, or as near as it gets (spot in a wall / no longer moving)
        if (ds < 0.15 || (G.stopBlocked && G.stopDist(x, z) <= 1) || (ds < 0.6 && t > 0 && stepPrev < 0.01)) { arrived = true; arrivedAt = t; kick = true; stop = { x, z }; pts.push({ x, z }); stopIdx = pts.length - 1; } else going = true; }
      if (going) { const n = G.toStop(x, z); go(n.x, n.z, speed); }
      else if (mode === "rush") { if (far < 1.3) break; run(); }
      else if (mode === "peek") {
        const ahead = (x - pl.peekFrom.x) * pl.peekDir.x + (z - pl.peekFrom.z) * pl.peekDir.z;
        const lx = pl.peekB.x - pl.peekA.x, lz = pl.peekB.z - pl.peekA.z, LL = Math.hypot(lx, lz) || 1, along = ((x - pl.peekA.x) * lx + (z - pl.peekA.z) * lz) / LL;
        const across = prevAhead >= pl.peekDist && ahead < pl.peekDist && along >= -0.5 && along <= LL + 0.5; prevAhead = ahead;
        let go2wide = G.stop ? kick : (state === "run" || state === "react") && (across || (nearSide && see && far < pl.peekDist + 1));
        // hunter-jiggle-v1: 1-2 quick shoulder peeks first (Jiggle first, or a coin flip on Random), then the wide swing.
        if (go2wide && !jigDone && (bot.hunterJiggle2 === "jiggle" || bot.hunterJiggle2 === "random")) {
          jigDone = true;
          const cnt = bot.hunterJiggle2 === "random" && rnd() < 0.5 ? 0 : rnd() < 0.5 ? 1 : 2;
          if (cnt > 0 && !G.clear(x, z, x + px * side * 0.6, z + pz * side * 0.6)) side = -side;
          if (cnt > 0 && G.clear(x, z, x + px * side * 0.6, z + pz * side * 0.6)) { state = "jig"; jx = x; jz = z; jl = cnt; jph = 1; tx = x + px * side * 0.6; tz = z + pz * side * 0.6; until = t + 0.45; go2wide = false; }
        }
        if (state === "jig") {
          if (jph === 3) { if (t >= until) { if (jl > 0) { jph = 1; tx = jx + px * side * 0.6; tz = jz + pz * side * 0.6; until = t + 0.45; } else { state = "run"; go2wide = true; } } }
          else if (go(tx, tz, speed) < 0.12 || t >= until) { if (jph === 1) { jph = 2; tx = jx; tz = jz; until = t + 0.45; } else { jl--; jph = 3; until = t + 0.15 + rnd() * 0.2; } }
        }
        if (go2wide) {
          // One wide swing: the longer clear side, 2.5-3.5 m across your view and 0.8 m in.
          const len = 2.5 + rnd(), reach = (sd) => { for (const f of [1, 0.8, 0.6, 0.45, 0.3]) { const ax = x + px * sd * len * f + ux * 0.8, az = z + pz * sd * len * f + uz * 0.8; if (G.clear(x, z, ax, az)) return len * f; } return 0; };
          const r1 = reach(side), r2 = reach(-side); if (r2 > r1 + 0.3) side = -side; const got = Math.max(r1, r2);
          tx = got >= 1 ? x + px * side * got + ux * 0.8 : x + ux * 1.5; tz = got >= 1 ? z + pz * side * got + uz * 0.8 : z + uz * 1.5; state = "swing"; until = t + 1;
        } else if (state === "run" && see) { state = "react"; until = t + 0.5; }
        if (state === "react" && t >= until) state = "stand";
        if (state === "swing") { if (go(tx, tz, speed) < 0.12 || t >= until) state = "stand"; }
        else if (state === "stand") { if (see) fightT += dt; else if (!G.stop) state = "run"; }
        if ((state === "run" || state === "react") && !G.stop) run();
      } else {
        const fight = see && far < hold && far > 0.5;
        if (far < 2.5) fightT += dt;
        else if (!fight) { state = "run"; if (!G.stop) run(); }
        else if (mode === "still") {
          fightT += dt;
          if (jig > 0) { if (state !== "jig" || t >= until) { if (state === "jig") side = -side; state = "jig"; until = t + jig / speed + 0.25; tx = x + px * side * jig; tz = z + pz * side * jig; } go(tx, tz, speed); }
          else state = "hold";
        } else {
          // Swing + A-D: 2.2-3.5 m swings / 1.2-2.4 m A-D steps across your view, closing to about 7 m; stands to shoot between.
          fightT += dt;
          if (state !== "ad" && state !== "shoot") { state = "shoot"; until = t + 0.35 + rnd() * 0.35; }
          if (state === "shoot" && t >= until) { side = -side; const len = fightT < 0.5 ? 2.2 + rnd() * 1.3 : 1.2 + rnd() * 1.2, fwd = G.stop ? 0 : far > 7 ? Math.min(1.5, far - 7) : 0; tx = x + px * side * len + ux * fwd; tz = z + pz * side * len + uz * fwd; state = "ad"; until = t + len / speed + 0.3; }
          if (state === "ad" && (go(tx, tz, speed) < 0.1 || t >= until)) { state = "shoot"; until = t + 0.35 + rnd() * 0.35; }
        }
      }
      // Fighting (like the game's fight / hold): peek swing or stand, or seeing you inside the fight range.
      const fighting = !going && (mode === "peek" ? state === "swing" || state === "stand" /* rush-pose-v2: not during the jiggles */ : mode !== "rush" && ((see && far < hold && far > 0.5) || far < 2.5));
      if (arrived && !fighting && fightT === 0 && t - arrivedAt > 3) break; // hunter-stop-v1: at its spot, never saw you
      const moving = Math.hypot(x - lx, z - lz) > 0.01;
      if (fighting && !stop) { stop = { x, z }; pts.push({ x, z }); stopIdx = pts.length - 1; }
      if (fighting && !was) { pose = poseOf === "random" ? (rnd() < 0.5 ? "crouch" : "jump") : poseOf; if (pose === "jump") { jumpAt = t; nextJump = t + JT + 0.6 + rnd(); } }
      was = fighting || (pose === "jump" && t - jumpAt < JT);
      if (fighting && pose === "jump" && t >= nextJump) { jumpAt = t; nextJump = t + JT + 0.6 + rnd(); }
      const el = t - jumpAt, up = pose === "jump" && el < JT ? JV * el - 0.5 * JG * el * el : 0;
      cr += Math.max(-dt / 0.15, Math.min(dt / 0.15, (pose === "crouch" && fighting && !moving ? 1 : 0) - cr));
      frames.push(+x.toFixed(3), +z.toFixed(3), 1, +Math.max(0, up).toFixed(3), +cr.toFixed(2));
      if (Math.hypot(x - pts[pts.length - 1].x, z - pts[pts.length - 1].z) > 0.4) pts.push({ x, z });
      t += dt;
    }
    pts.push({ x, z });
    // stopIdx: pts[stopIdx] is where it stops; after it, its fight moves (the wide swing) (hunter-stop-v1: drawn as an arrow)
    paths.push({ pts, stop: stop || (mode === "rush" ? null : { x, z }), stopIdx: stopIdx >= 0 ? stopIdx : pts.length - 1 });
    // Gone for a moment (killed / left) before the next spot.
    for (let i = 0; i < HUNTER_PREVIEW_HZ * 0.8; i++) frames.push(+x.toFixed(3), +z.toFixed(3), 0, 0, 0);
  }
  return { frames, stride: 5, seconds: frames.length / 5 / HUNTER_PREVIEW_HZ, paths };
}

export function mirrorSolids(drill, y = 0) {
  const solids = [], R = (v) => Math.round(v * 1000) / 1000;
  for (const it of drill.items) {
    let w, d, bottom, top;
    if (it.kind === "wall") { w = it.length; d = wallDepth(it); bottom = it.y || 0; top = bottom + it.height; }
    else if (it.kind === "block" && ["box", "pillar", "window", "door", "ramp", "stairs"].includes(it.shape)) {
      w = it.w; d = it.shape === "pillar" ? it.w : it.d; bottom = (it.y || 0) + (it.lift || 0); top = bottom + it.h;
    } else continue;
    if (!(w > 0 && d > 0) || bottom > y + 1.4 || top < y + 0.35) continue;
    const a = rad(it.turn || 0);
    solids.push(R(it.x), R(it.z), R(w / 2), R(d / 2), R(Math.cos(a)), R(-Math.sin(a)));
  }
  const map = MAP_SOLIDS[drill.place];
  if (map) solids.push(...map.solids);
  const out = solids.length ? { solids } : {};
  if (drill.place === "range") { const r = arenaRect(drill); out.bounds = [r.x0, r.x1, r.z0, r.z1]; }
  else if (map) out.bounds = map.bounds.slice();
  // rush-bot-v1: one path grid per map + solids in the game (Hunter bots).
  let hash = 0; for (const ch of JSON.stringify([drill.place, out.solids || [], out.bounds || []])) hash = (hash * 31 + ch.charCodeAt(0)) | 0;
  out.gridKey = `${drill.place}:${(hash >>> 0).toString(36)}`;
  return out;
}

// hunter-map-walls-v1: a Hunter's solids + bounds, and on a VALORANT map (map floors passed to compile) its walk grid.
// The grid's hash goes into gridKey, so two different grids are never shared by the game's cache (AIM_RUSH_GRIDS).
const walkMemo = { levels: null, byId: null };
function hunterSolids(drill, bot) {
  const out = mirrorSolids(drill, bot.y || 0);
  if (!compileLevels || !walkApplies(drill)) return out;
  // one grid per Hunter per compile: its spots' copies share it
  if (walkMemo.levels !== compileLevels) { walkMemo.levels = compileLevels; walkMemo.byId = new Map(); }
  let walk = walkMemo.byId.get(bot.id);
  if (walk === undefined) { const g = hunterMapGrid(drill, bot, compileLevels); walk = g ? packWalk(g) : null; walkMemo.byId.set(bot.id, walk); }
  if (!walk) return out;
  let hash = 0; for (const ch of walk.runs + walk.ys + [walk.x0, walk.z0, walk.w, walk.h, walk.base].join()) hash = (hash * 31 + ch.charCodeAt(0)) | 0;
  return { ...out, walk, gridKey: `${out.gridKey}:w${(hash >>> 0).toString(36)}` };
}

function botTemplate(bot, drill, id, name, start, once) {
  // Random strafe-or-hold where the game can't pick each time (a trigger line or a trade): picked once per Play.
  if (bot.move === "peek" && bot.peekStrafe === "random") bot = { ...bot, peekStrafe: Math.random() < 0.5 };
  if (flashChance(bot) < 100) bot = withFlashWay(bot, Math.random() * 100 < flashChance(bot)); // flash-chance-v1
  const clear = drill.round.goal === "clear";
  const back = bot.back && !clear;
  const speed = botSpeed(bot);
  const behaviors = [];
  const live = bot.move === "mirror" || bot.move === "hunter";
  const run = bot.move === "copycat" ? copycatFrames(bot, start) : live ? [r2(bot.x), r2(bot.y || 0), r2(bot.z), 0, 0, 0] : null;
  const runSmokes = run && !live ? copycatSmokes(bot, start) : null;
  const runMoves = run && !live ? copycatMoves(bot, start) : null; // copycat-record-ms-v1
  const runRaze = run && !live ? copycatRaze(bot, start) : null; // copycat-raze-arms-v1
  if (bot.jump === true && bot.move !== "copycat" && !live) {
    const bounded = (v, fallback, min, max) => Math.max(min, Math.min(max, Number.isFinite(v) ? v : fallback));
    const min = r2(bounded(bot.jumpMin, 1.5, 0.5, 10));
    const max = r2(bounded(bot.jumpMax, 3, 0.5, 10));
    behaviors.push({ kind: "jump", interval: [Math.min(min, max), Math.max(min, max)], height: r2(bounded(bot.jumpHeight, DEFAULT_JUMP_HEIGHT, 0.2, 2)), playerGravity: true });
  }
  if (bot.move === "strafe") {
    // bot-walls-v1: never wider than the room between walls at this spot.
    const room = compileLevels ? strafeRoom(drill, compileLevels, bot, start) : null;
    behaviors.push({ kind: "strafe", ...strafeSettings(room && room.limited ? { ...bot, width: room.width } : bot), counterStrafe: true,
      ...(fixedYaw(bot) === null && !onWall(bot) ? { facePlayer: true } : {}) });
  }
  const mine = bot.fireWhen !== "sees";
  if (live && isHunter2(bot)) {
    // hunter-v2: the new Hunter (game aimHunter2Update)
    const p2 = hunter2Parts(bot), R2 = (p) => ({ x: r2(p.x), z: r2(p.z) });
    behaviors.push({
      kind: "replay", live: 2, hv: 2, hid: String(bot.id), hz: TRACK_HZ, frames: run, playback: "once", speed: 1, randomStart: false,
      fireWhen: "sees", hold: "stop", runSpeed: botSpeed(bot), holdRange: 40, closeRange: 2.5,
      dots: p2.dots.map(R2), vias: p2.vias.map(R2), moves: p2.moves, after: p2.after, fights: p2.fights, chaos: r2(p2.chaos), jumpHeight: DEFAULT_JUMP_HEIGHT,
      ...(bot.hunterAdCustom ? { adTurn: adTurnRange(bot).map(r2), adPause: adPauseRange(bot).map(r2) } : {}), // ad-custom-v1
      ...hunterSolids(drill, bot),
    });
  } else if (live && bot.move === "hunter") {
    const clamp = (v, [lo, hi], d) => Math.max(lo, Math.min(hi, Number.isFinite(v) ? v : d));
    behaviors.push({
      kind: "replay", live: 2, hz: TRACK_HZ, frames: run, playback: "once", speed: 1, randomStart: false,
      fireWhen: "sees", hold: "stop", runSpeed: botSpeed(bot), holdRange: r2(clamp(bot.hunterHold, HUNTER_HOLD, 10)),
      jiggle: bot.hunterFight === false ? 0 : r2(clamp(bot.hunterJiggle, HUNTER_JIGGLE, 0)), /* hunter-still-v1: Stand still = no A-D */ closeRange: bot.hunterFight === "rush" ? 0.9 : 2.5,
      // rush-fight-v4: wide swing, counter-strafe + shoot, A-D while it sees you (game aimRushUpdate)
      ...(bot.hunterFight === "rush" ? { fight: 3, leakRange: 1.3 } /* rush-runin-v1: runs all the way in; reaching you sends it back */ : bot.hunterFight === "peek" ? { ...hunterPeekLine(bot, start, drill), ...(bot.hunterJiggle2 === "jiggle" || bot.hunterJiggle2 === "random" ? { jigglePeek: bot.hunterJiggle2 } : {}) } : bot.hunterFight !== false ? { fight: 1 } : {}),
      ...(bot.hunterFight !== "rush" && ["crouch", "jump", "random"].includes(bot.hunterPose) ? { pose: bot.hunterPose, jumpHeight: DEFAULT_JUMP_HEIGHT } : {}), // rush-pose-v1
      ...(hunterStopOf(bot) ? { stopAt: { x: r2(hunterStopOf(bot).x), z: r2(hunterStopOf(bot).z) } } : {}), // hunter-stop-v1 (game patch tools/patch-hunter-stop.cjs)
      ...hunterSolids(drill, bot),
    });
  } else if (live) {
    const { toward } = trackAxes(bot, start), clamp = (v, [lo, hi], d) => Math.max(lo, Math.min(hi, Number.isFinite(v) ? v : d));
    behaviors.push({
      kind: "replay", live: 1, hz: TRACK_HZ, frames: run, playback: "once", speed: 1, randomStart: false,
      fireWhen: "sees", hold: "move", tx: r2(toward.x), tz: r2(toward.z),
      side: bot.mirrorSide === "flip" ? -1 : 1, depth: bot.mirrorDepth === "away" ? 1 : -1,
      lag: r2(clamp(bot.mirrorDelay, MIRROR_DELAY, 0)), reach: r2(clamp(bot.mirrorReach, MIRROR_REACH, 1)), maxSpeed: MIRROR_MAX_SPEED,
      ...mirrorSolids(drill, bot.y || 0),
    });
  } else if (run) {
    behaviors.push({
      kind: "replay", hz: bot.track.hz, frames: run, playback: bot.playback || "loop",
      speed: r2(Math.max(0.75, Math.min(1.25, bot.replaySpeed || 1))), randomStart: bot.randomStart === true,
      fireWhen: mine ? "mine" : "sees", hold: mine ? "move" : "stop",
      ...(runSmokes ? { smokes: runSmokes } : {}),
      ...(runRaze ? { rz: runRaze } : {}), // copycat-raze-arms-v1: game aimReplayRaze / copycat-raze.mjs
      ...(runMoves ? { moves: runMoves, agent: cutTrack(bot.track).agent || "" } : {}), // game aimReplayMoves (copycat-record-ms-v1)
    });
  }
  const p = plan(bot, start, once);
  if (p) {
    const waypoints = p.pts.map((q) => pos(q.x, q.y, q.z));
    const pauses = p.pts.map((q, i) => ({ at: i, wait: r2(q.wait || 0) })).filter((q) => q.wait > 0);
    if (p.loop) {
      // Loops forever: walks back to the first point instead of disappearing.
      behaviors.push({ kind: "path", waypoints, loop: true, speed, counterStrafe: true,
        ...(p.arc ? { arc: p.arc } : {}),
        ...(p.facePlayer ? { facePlayer: true } : {}),
        ...(p.facePlayerStrafe ? { facePlayerStrafe: p.facePlayerStrafe } : {}),
        ...(p.peekCombat ? { peekCombat: p.peekCombat } : {}), ...(pauses.length ? { pauses } : {}) });
    } else {
      // Disappears at the last point and comes again from the first.
      const cross = {
        kind: "cross", waypoints, speed, respawn: back,
        ...(p.facePlayer ? { facePlayer: true } : {}),
        ...(p.facePlayerStrafe ? { facePlayerStrafe: p.facePlayerStrafe } : {}),
        ...(p.peekCombat ? { peekCombat: p.peekCombat } : {}),
        interval: [r2(p.hidden), r2(p.hidden + (bot.move === "peek" ? 0.5 : 1))], killImmediate: false, counterStrafe: true,
        // After a kill it waits its own "back after" time, not the cover wait (interval is for hiding between peeks).
        ...(back ? { killDelay: [r2(bot.backAfter ?? 1.5), r2((bot.backAfter ?? 1.5) + (bot.holdSync ? 0 : backSpread(bot.backAfter ?? 1.5)))] } : {}),
      };
      if (pauses.length) cross.pauses = pauses;
      if (p.flashAt > 0) {
        const f = bot.flash;
        const t = flashTarget(bot, start);
        const from = p.pts[p.flashAt];
        const stop = { at: p.flashAt, target: pos(t.x, from.y + (f.height ?? 2.2), t.z), wait: r2(f.wait ?? 1) };
        if (f.agent === "kayo" && f.throw === "under") stop.throw = "under"; // kayo-sim-v1
        if (f.agent && f.agent !== "phoenix") stop.agent = f.agent;
        // Yoru bounces off a real surface: without a normal the game assumes a floor at the star (mid-air bounce).
        if (f.agent === "yoru") {
          const yb = yoruBounce(f, from, t, from.y ?? 0);
          stop.target = pos(yb.target.x, yb.target.y, yb.target.z);
          stop.normal = { x: r2(yb.normal.x), y: r2(yb.normal.y), z: r2(yb.normal.z) };
        }
        const curves = (FLASH_AGENTS.find((a) => a[0] === (f.agent || "phoenix")) || [])[3];
        if (curves) stop.curve = curves.some((c) => c[0] === f.curve) ? f.curve : curves[0][0];
        cross.flashStops = [stop];
      }
      behaviors.push(cross);
    }
  }
  const s = isDot(bot) ? null : shooter(bot.shoots);
  // A copycat that fires when you fired keeps running its route while it shoots.
  if (s && run && mine && bot.move !== "hunter") s.engage = "move";
  if (s) behaviors.push(s);
  // Bots that disappear come back through their route; everyone else needs a respawn rule.
  if (!p || p.loop) {
    // Relocate moving bots through their original spawner so home and movement
    // state reset instead of continuing from the position where they died.
    behaviors.push(back ? { kind: "respawn", delay: [r2(bot.backAfter), r2(bot.backAfter + (bot.holdSync ? 0 : backSpread(bot.backAfter)))], mode: bot.move === 'strafe' || bot.move === 'peek' || bot.move === 'copycat' || bot.move === 'orbit' || live || zoneSpawner(bot) || bot.bait /* baiter-v2 */ ? 'reSpawner' : 'inPlace' } : { kind: "respawn", delay: [0.4, 0.9], mode: "never" });
  }
  // leave-after-v1 (2 Dec 2026): not killed within leaveAfter s of showing up -> it leaves (game: tools/patch-leave-after.cjs).
  const leave = Number.isFinite(bot.leaveAfter) && bot.leaveAfter > 0 ? { leaveAfter: r2(Math.min(30, bot.leaveAfter)) } : {};
  const actor = { id, name, body: humanoid(bot), color: "#ff4655", behaviors, ...leave, health: Number.isFinite(bot.hp) && bot.hp > 0 ? Math.min(1000, Math.round(bot.hp)) : 150, ...(bot.hitSlow === true ? { hitSlow: true } : {}) };
  if (bot.bait) { const bct = compileCrosshair(bot.crosshairTrigger, drill); if (bct) actor.crosshairTrigger = bct; } // bait-peeker-v1: every way it shows up
  if (isDot(bot)) {
    const r = dotRadius(bot);
    Object.assign(actor, { body: { shape: "sphere", headSize: r, radius: r }, color: dotColor(drill, bot), studioTargetContrast: true, health: Number.isFinite(bot.dotHp) && bot.dotHp > 1 ? Math.min(1000, Math.round(bot.dotHp)) : 1, dotBody: true /* dot-body-hp-v1: every hit counts as a body shot (game patch tools/patch-dot-body.cjs) */, __dotLift: r2(dotHeight(bot)) });
    return actor;
  }
  if (bot.crouchRandom === true) {
    const range = (a, b, first, last) => {
      const bounded = (v, fallback) => r2(Math.max(0.3, Math.min(10, Number.isFinite(v) ? v : fallback)));
      const lo = bounded(a, first), hi = bounded(b, last);
      return [Math.min(lo, hi), Math.max(lo, hi)];
    };
    actor.studioCrouch = { duration: range(bot.crouchMin, bot.crouchMax, 0.5, 1.2), interval: range(bot.crouchGapMin, bot.crouchGapMax, 2, 4), still: bot.crouchStill !== false };
  }
  return actor;
}

// dot-bots-v1: raise every dot bot by its height: route points, copycat frames, its spawners (no ground snap, which
// would pull it back down) and the dispatcher spots it is sent to.
function liftDots(doc) {
  const lift = new Map();
  for (const a of doc.actors || []) if (a.__dotLift) { lift.set(a.id, a.__dotLift); delete a.__dotLift; }
  if (!lift.size) return;
  const up = (p, h) => { if (p && Number.isFinite(p.y)) p.y = r2(p.y + h); };
  for (const a of doc.actors) {
    const h = lift.get(a.id);
    if (!h) continue;
    for (const b of a.behaviors) {
      if (Array.isArray(b.waypoints)) b.waypoints.forEach((p) => up(p, h));
      if (b.kind === "replay" && Array.isArray(b.frames)) for (let i = 1; i < b.frames.length; i += TRACK_STRIDE) b.frames[i] = r2(b.frames[i] + h);
    }
  }
  for (const s of doc.spawners || []) {
    const h = lift.get(s.actorTemplateId);
    if (!h) continue;
    // A snapped spawner sits 0.3 m above the floor so the game can drop the bot onto it.
    up(s.position, s.groundSnap ? h - 0.3 : h);
    s.groundSnap = false;
  }
  for (const d of doc.dispatchers || []) for (const r of d.routes || []) { const h = lift.get(r.templateId); if (h) up(r.at, h); }
}

function targetTemplate(zone, drill, id) {
  const clear = drill.round.goal === "clear";
  const behaviors = [];
  if (zone.motion === "drift") behaviors.push({ kind: "sway", amplitude: { x: 0.5, y: 0.2 }, frequency: 0.35, unit: "hz" });
  if (zone.motion === "fast") behaviors.push({ kind: "sway", amplitude: { x: 1.2, y: 0.35 }, frequency: 0.8, unit: "hz" });
  if (zone.vanish > 0) behaviors.push({ kind: "decay", lifetime: r2(zone.vanish), growTime: 0.08, minScale: 0.55 });
  behaviors.push(clear ? { kind: "respawn", delay: [0.4, 0.9], mode: "never" } : { kind: "respawn", delay: [0.05, 0.15], mode: "reSpawner" });
  const radius = TARGET_SIZES[zone.size] || TARGET_SIZES.medium;
  // zone-hp-v1 (16 Dec 2026): HP like a dot (every hit = body shot); 1 = one hit, the old behaviour.
  const hp = Number.isFinite(zone.dotHp) && zone.dotHp > 1 ? { health: Math.min(1000, Math.round(zone.dotHp)), dotBody: true } : {};
  return { id, name: itemName(drill, zone), body: { shape: "sphere", headSize: radius, radius }, color: targetColor(drill), studioTargetContrast: true, ...hp, behaviors };
}

// floorAt(x, z, nearY) -> floor height or null, or no floorAt to use the heights stored on
// the items. Only used on maps (the range floor is y = 0).
// levels (bot-walls-v1, optional): every floor height at a point, from the Studio with the map loaded; strafers are
// then limited to the free room between walls (strafeRoom).
export function compile(drill, floorAt, levels = null) {
  compileLevels = levels;
  try { return compileDrill(drill, floorAt); } finally { compileLevels = null; }
}
function compileDrill(drill, floorAt) {
  drill = holdSyncDrill(drill); // hold-dot-pairs-v1
  const onMap = drill.place !== "range";
  // Floors include the tops of structures, so bots and you can stand on built floors.
  const ground = (x, z, y) => (floorAt ? floorAt(x, z, y) ?? y ?? 0 : y ?? 0);
  const start = { x: drill.start.x, y: ground(drill.start.x, drill.start.z, drill.start.y), z: drill.start.z };
  const round = drill.round;
  const doc = {
    schemaVersion: 2,
    meta: { id: `studio-${drill.code || "new"}`, name: drill.name || "My drill", seed: 1 + Math.floor(Math.random() * 2e9), createdAt: 0 },
    environment: onMap
      ? { skyColor: "#111820", fogNear: 14, fogFar: 33, ambientIntensity: 2, keyLightIntensity: 3, fogEnabled: false, map: drill.place }
      : {
        skyColor: arenaColor(drill, "sky"), fogNear: 30, fogFar: 90, ambientIntensity: 1, keyLightIntensity: 1, lightingVersion: 2, fogEnabled: false,
        studioArenaSize: arenaSpan(drill), // studio-arena-rect: view distance reaches the farthest edge
      },
    blocks: onMap ? [] : arenaBlocks(drill),
    playerSpawn: { position: pos(start.x, start.y, start.z), yaw: r2(rad(drill.start.facing || 0)) },
    // Extra places you can start (Your start > Random starts): each round the game picks one of these
    // or your main start (game patch aim-random-start in OkAdunfX.js).
    ...(Array.isArray(drill.start.spots) && drill.start.spots.length ? { playerSpawns: drill.start.spots.map((s) => ({ position: pos(s.x, ground(s.x, s.z, s.y), s.z), yaw: r2(rad(s.facing ?? drill.start.facing ?? 0)) })) } : {}),
    spawners: [],
    actors: [],
    rules: {
      duration: Math.max(5, Math.min(1800, round.time || 60)), // studio-30min: up to 30 min
      scoring: round.goal === "track" ? "tracking" : "clicking",
      weapon: round.weapon || "vandal",
      playerMovable: !!round.move,
      // hold: the gun fires for as long as you hold the button (full auto, sprays);
      // single: one shot per click.
      fireMode: round.goal === "track" || round.auto !== false ? "hold" : "single",
    },
  };
  // track-nogun-v1 (16 Dec 2026): Tracking "No gun" = BOT TRACKING style (no gun, hands, recoil or
  // abilities; hold fire to track). trackDamage = HP per second the bot loses while you hold on it
  // (0 = can't die, the old way).
  const noGun = round.goal === "track" && round.noGun === true;
  const trackDamage = noGun && Number.isFinite(round.trackDamage) && round.trackDamage > 0 ? Math.min(1000, Math.round(round.trackDamage)) : 0;
  if (noGun) doc.rules.trackNoFire = true;
  // drill-locks-v1 (16 Dec 2026): the maker can lock the gun (no buy menu, no gun picked in the lobby) and the agent,
  // so a published drill's leaderboard compares the same gun and agent.
  if (round.lockGun === true) doc.rules.buyMenu = false;
  if (LOCK_AGENTS.includes(round.lockAgent)) doc.rules.lockAgent = round.lockAgent;
  if (round.lockAgent === "none") doc.rules.abilities = false;
  if (trackDamage) doc.rules.trackDamage = trackDamage;
  if (round.goal === "track" && !trackDamage) doc.rules.targetsInvincible = true;
  if (round.goal === "track" && round.headZones === true) doc.rules.trackingZones = true; // duel-strafe-v1
  if (round.die) doc.rules.playerDeath = "endRound";
  if (round.heal) {
    doc.rules.healOnKill = true; // studio-heal-on-kill
    // studio-heal-amount-v1: HP given back per kill (game patch in BiMsX6Xn.js T5). 100 / unset = full HP.
    const hp = Math.round(Number(round.healHp));
    if (hp > 0 && hp < 100) doc.rules.healAmount = hp;
  }
  // refill-split-v1: shield refill on a kill, its own switch + amount (game: tools/patch-refill-split.cjs). A drill saved
  // before the split has no round.shield: the old single switch meant HP and shield, so it follows round.heal.
  const shield = round.shield ?? !!round.heal;
  if (shield || round.heal) doc.rules.shieldOnKill = !!shield;
  if (shield) {
    const sa = Math.round(Number(round.shieldAmt));
    if (sa > 0 && sa < 50) doc.rules.shieldAmount = sa;
  }
  if (round.ammo) doc.rules.limitedAmmo = true;
  // studio-move-dodge-v1: "Bot aim when you move" (game: CnrSARj_.js __aimMoveDodge). Unset = Realistic, all on.
  if (round.dodge === "basic") doc.rules.moveDodge = false;
  else if (round.dodgeAdad === false) doc.rules.moveDodgeAdad = false; // A-D reward and Dash protection off
  else {
    // studio-adad-controls-v1: only values that differ from the game's defaults are written.
    const num = (v) => (typeof v === "number" && isFinite(v) ? v : null);
    if (num(round.adadMiss) !== null && round.adadMiss !== 50) doc.rules.adadMiss = Math.max(0, Math.min(1, round.adadMiss / 100));
    if (num(round.adadWin)) doc.rules.adadWindow = Math.max(0.01, Math.min(0.5, round.adadWin));
    if (num(round.adadGap) !== null && round.adadGap !== 0.15) doc.rules.adadGap = Math.max(0.05, Math.min(0.4, round.adadGap));
    if (round.adadHeads) doc.rules.adadHeads = true;
    if (num(round.dashHits) !== null && round.dashHits !== 1) doc.rules.dashMaxHits = Math.max(0, Math.min(4, Math.round(round.dashHits)));
    if (num(round.dashLand) !== null && round.dashLand !== 50) doc.rules.dashLand = Math.max(0, Math.min(1, round.dashLand / 100));
    if (round.dodgeDash === false) doc.rules.moveDodgeDash = false; // drills saved with the old separate Dash switch
  }
  if (round.goal === "clear") {
    const count = drill.items.reduce((n, i) => n + (i.kind === "bot" ? 1 : i.kind === "targets" ? i.count : 0), 0);
    doc.rules.moment = { parSeconds: Math.max(1, Math.round(round.par || Math.max(3, count * 2.5))) };
  }

  // studio-waves-v1: "Bots show up: In waves". Bots in a wave plan are sent by the game's wave controller
  // (CnrSARj_.js, tools/patch-studio-waves.cjs); the other bots are there from the round start, like "All at once".
  const plans = wavePlans(drill);
  const waveBots = new Set(plans.flatMap((p) => p.bots.map((b) => b.bot)));
  const oneByOne = round.order !== "together" && round.order !== "waves" && round.goal !== "track";
  const routes = [];
  const ownDispatchers = [];
  let turnBots = 0; // bots taking turns (one with random spots has several routes but counts once)
  // Each item's number n (its actor is actor-n), so a trade can name the bot it waits for.
  const itemIndex = new Map(drill.items.map((it, i) => [it.id, i + 1]));
  let n = 0;
  for (const item of drill.items) {
    n += 1;
    if (item.kind === "wall") {
      const y = ground(item.x, item.z, item.y);
      doc.blocks.push({
        id: `wall-${n}`, shape: "box", position: pos(item.x, y + item.height / 2, item.z), rotationY: r2(rad(item.turn || 0)),
        size: pos(Math.max(0.05, item.length), Math.max(0.05, item.height), wallDepth(item)), color: "#59606b", collidable: true,
        // iso-duel-v1: a wall that leaves the round after dropAt seconds (Kill Contract covers; CnrSARj_ rules.isoDuel).
        ...(item.dropAt > 0 ? { dropAt: r2(item.dropAt) } : {}),
        // The game's "air wall": solid to walk into, but see-through and bullets pass.
        ...(item.invisible ? { bulletCollidable: false, transparent: true } : surfaceFor(drill, item)),
      });
    } else if (item.kind === "block" && item.shape === "holddot") {
      // studio-hold-dot-v1: the game draws the dot itself (app/site/local/hold-dot*.mjs); the first one counts.
      if (!doc.rules.holdDot) doc.rules.holdDot = { x: r2(item.x), y: r2(ground(item.x, item.z, item.y) + markWallHeight(item)), z: r2(item.z), deg: holdDeg(item), ready: holdReady(item), keep: item.holdKeep === true, wait: holdWait(item), every: item.holdEvery === true || holdPair(drill)?.dot === item, lead: holdPair(drill)?.dot === item ? Math.max(0, r2(holdLead(item) - 0.05)) : 0, /* the game spawns 0.05 s after the clock goes on */ green: holdGreen(item) };
    } else if (isMark(item)) {
      doc.blocks.push(...markBlocks(item, `block-${n}`, ground(item.x, item.z, item.y))); // floor-marks-v1
    } else if (item.kind === "block") {
      doc.blocks.push({ ...gameBlock(item, `block-${n}`, ground(item.x, item.z, item.y)), ...(item.invisible ? { bulletCollidable: false, transparent: true } : surfaceFor(drill, item, item.shape === "floor")) });
    } else if (item.kind === "smoke") {
      // A raised smoke is just placed higher; a set life replaces the agent's (game patch aim-smoke-life in CnrSARj_.js).
      const lift = Math.max(0, Math.min(30, item.height || 0)), life = Math.max(0, Math.min(1800, item.life || 0)); // studio-30min
      (doc.props ||= []).push({ kind: "smoke", id: `smoke-${n}`, position: pos(item.x, ground(item.x, item.z, item.y) + lift, item.z), agent: SMOKE_AGENTS.some(([k]) => k === item.agent) ? item.agent : "omen", at: Math.max(0, item.at || 0), ...(life > 0 ? { life: r2(life) } : {}) });
    } else if (item.kind === "targets") {
      const id = `actor-${n}`;
      doc.actors.push(targetTemplate(item, drill, id));
      const y = ground(item.x, item.z, item.y) + (item.lift ?? 1.6);
      const facing = yawTo(item, start);
      doc.spawners.push({
        id: `spawner-${n}`, name: itemName(drill, item), kind: "area", actorTemplateId: id, position: pos(item.x, y, item.z),
        size: pos(Math.max(0, item.width), Math.max(0, item.height), 0), rotationY: r2(facing), faceTarget: true,
        maxAlive: Math.max(1, Math.round(item.count)), spawnDelay: [0.05, 0.2], minAngularGap: 2, minAngularGapFromPrevious: 4,
      });
    } else if (item.kind === "bot") {
      const id = `actor-${n}`;
      const bot = withFloors(item, ground);
      if (waveBots.has(item.id)) {
        // waves-trades-v1: a wave bot can trade a bot of its group (comes tradeMin-tradeMax s after that kill).
        const tt = tradeTarget(drill, item), tk = tt ? itemIndex.get(tt.id) : undefined;
        const tlo = Math.max(0, Math.min(5, item.tradeMin ?? 0.3)), thi = Math.max(tlo, Math.min(5, item.tradeMax ?? 1));
        const wt = tk === undefined ? null : { afterKill: [`actor-${tk}`, ...Array.from({ length: 63 }, (_, v) => `actor-${tk}-spot${v + 2}`)], delay: [r2(tlo), r2(thi)], partner: `dispatcher-${tk}` };
        ownDispatchers.push(waveDispatcher(item, n, drill, start, ground, floorAt, wt));
        continue;
      }
      // auto-trades-v1 (2 Dec 2026): "Auto trades" on: the game picks who comes after each kill (1-3 bots,
      // the ones that can see you, off your crosshair, not the same order twice) and when (CnrSARj_.js,
      // tools/patch-auto-trades.cjs). Each such bot gets a dispatcher that only the game's picker opens
      // (afterKill [] = never by itself); its own trade / trigger settings are not used then.
      if (autoTradesOn(drill) && autoTradeBot(item)) {
        const o = randomSpotDispatcher(item, n, drill, start, ground, floorAt, { afterKill: [], delay: [0, 0], first: {} });
        const pts = [bot, ...(bot.route || []), ...botSpots(item).slice(1)].slice(0, 6).map((p) => pos(p.x, ground(p.x, p.z, p.y) + 1.5, p.z));
        Object.assign(o.dispatcher, { auto: true, autoPts: pts });
        ownDispatchers.push(o);
        continue;
      }
      // Rushers walking a loop can't take turns; they start with the round.
      // Copycats run their recording from the round start too.
      // A bot with a trigger line waits for you, not for its turn.
      const trades = tradeTarget(drill, item);
      if (trades) {
        // A trade: waits for you to kill the other bot (any of its actors), then swings once,
        // tradeMin-tradeMax s later. It doesn't come back by itself; the next kill brings it again.
        const tb = { ...bot, back: false, trigger: null };
        const tTpl = botTemplate(tb, drill, id, itemName(drill, item), start, true);
        doc.actors.push(tTpl);
        const tFirst = tb.route ? tb.route[0] : tb;
        const tFixed = fixedYaw(tb) !== null;
        const tFacing = (tFixed ? rad(fixedYaw(tb)) : yawTo(tFirst, start)) + Math.PI;
        const k = itemIndex.get(trades.id);
        const lo = Math.max(0, Math.min(5, item.tradeMin ?? 0.3)), hi = Math.max(lo, Math.min(5, item.tradeMax ?? 1));
        // studio-trade-kill (BiMsX6Xn.js): every actor id the traded bot can have.
        const afterKill = [`actor-${k}`, ...Array.from({ length: 63 }, (_, v) => `actor-${k}-spot${v + 2}`)];
        // "Also there at the start": its first appearance doesn't wait for a kill (afterKillFirst).
        // With a start window it comes a random time into the round (the game picks it each round).
        const sLo = Math.max(0, Math.min(15, item.tradeStartMin ?? 0)), sHi = Math.max(sLo, Math.min(15, item.tradeStartMax ?? 0));
        const first = item.tradeStart ? { afterKillFirst: sHi > 0 ? [r2(sLo), r2(sHi)] : true } : {};
        if (usesOwnDispatcher(item)) {
          // Random spots (or a random strafe-or-hold peek): each trade swings from a random spot.
          doc.actors.pop();
          ownDispatchers.push(randomSpotDispatcher(item, n, drill, start, ground, floorAt, { afterKill, delay: [r2(lo), r2(hi)], first }));
          continue;
        }
        doc.spawners.push({
          id: `spawner-${n}`, name: itemName(drill, item), kind: "area", actorTemplateId: id, position: pos(tFirst.x, tFirst.y + 0.3, tFirst.z),
          size: pos(0, 0, 0), rotationY: r2(tFacing), faceTarget: !tFixed, groundSnap: true, maxAlive: 1,
          spawnDelay: [r2(lo), r2(hi)],
          afterKill, ...first,
          ...(zoneSpawner(item) ? { size: pos(Math.max(0, item.zone.w), 0, Math.max(0, item.zone.d)), rotationY: r2(tFacing + ZONE_TURN_SIGN * rad(zoneTurn(item))) } : {}),
        });
        continue;
      }
      const hasCrosshair = !!(bot.crosshairTrigger && bot.crosshairTrigger.target);
      const turnTaker = oneByOne && !bot.trigger && !hasCrosshair && !(bot.move === "patrol" && !(bot.flash && bot.flash.on)) && bot.move !== "copycat" && bot.move !== "mirror" && bot.move !== "hunter" && bot.move !== "orbit";
      if (!turnTaker && usesOwnDispatcher(item)) {
        ownDispatchers.push(randomSpotDispatcher(item, n, drill, start, ground, floorAt));
        continue;
      }
      const randomPeek = item.move === "peek" && item.peekStrafe === "random";
      if (turnTaker && (botSpots(item).length > 1 || hasZone(item) || randomPeek || flashWays(item).length > 1)) {
        // Taking turns: each of its spots is another way its turn can go; the round still counts it once.
        // Keep all zone points as variants of the same turn. Picking one here would
        // fix the peek position for the entire round, including every respawn.
        const spots = [], spotGroups = [];
        botSpots(item).forEach((s, group) => {
          let variants = [s];
          if (hasZone(item)) {
            variants = spotsWithZones({ ...item, spots: [], x: s.x, y: s.y, z: s.z, ...(s.route ? { route: s.route } : {}), ...dotSpotFields(item, s) }, start, floorAt, drill);
            if (round.goal === "clear") variants = [variants[Math.floor(Math.random() * variants.length)]];
          }
          for (const variant of variants) { spots.push(variant); spotGroups.push(group); }
        });
        // A random strafe-or-hold peeker: both ways of each spot share a route group, so the turn
        // counts once and the game picks strafe or hold when its turn comes (aim-dispatch-group).
        const modes = item.move === "peek" ? peekModes(item) : [item.peekStrafe];
        const fw = flashWays(item); // flash-chance-v1
        const ways = spots.flatMap((s, g) => modes.flatMap((mode) => fw.map((fon) => ({ s, g, mode, fon }))));
        const made = new Map(); // flash-chance-slider-v1: repeated ways reuse their bot version
        const pick = ways.map(({ s, g, mode, fon }, v) => {
          const key = `${g}|${mode}|${fon}`;
          if (made.has(key)) return { ...made.get(key) };
          const sb = withFlashWay(withFloors({ ...item, x: s.x, y: s.y, z: s.z, ...(s.route ? { route: s.route } : {}), ...(Number.isFinite(s.peekWidth) ? { peekWidth: s.peekWidth } : {}), ...dotSpotFields(item, s), peekStrafe: mode }, ground), fon);
          const tid = v ? `${id}-spot${v + 1}` : id;
          const t = botTemplate(sb, drill, tid, itemName(drill, item), start, true);
          doc.actors.push(t);
          const fixedV = fixedYaw(sb) !== null;
          const route = { templateId: tid, streak: [1, 1] };
          if (hasZone(item) || modes.length * fw.length > 1) route.group = `${id}:${spotGroups[g]}`;
          if (sb.move === "still" || sb.move === "strafe") Object.assign(route, { at: pos(sb.x, sb.y, sb.z), rotationY: r2((fixedV ? rad(sb.facing) : yawTo(sb, start)) + Math.PI) });
          else if (fixedV) route.rotationY = r2(rad(fixedYaw(sb)) + Math.PI); // peek-facing-v1: a peeker's own direction
          if (fixedV) route.fixed = true;
          if (sb.move === "still") route.point = true;
          made.set(key, route);
          return route;
        });
        if (round.goal === "clear") {
          // Every bot must show up exactly once, so its spot is picked here (a new pick each time
          // the drill is compiled, i.e. each Play from the Studio). The other actors stay unused.
          routes.push(pick[Math.floor(Math.random() * pick.length)]);
        } else routes.push(...pick); // score rounds: each spot is one more turn it can take
        turnBots += 1;
        continue;
      }
      const tpl = botTemplate(bot, drill, id, itemName(drill, item), start, turnTaker);
      let spawnerCrosshair = null;
      if (hasCrosshair && !bot.bait) { // bait-peeker-v1: a Bait peeker's trigger is set in botTemplate
        const ct = bot.crosshairTrigger;
        const compiledCt = compileCrosshair(ct, drill);
        if (compiledCt) {
          if ((ct.mode || "hold") === "hold") tpl.crosshairTrigger = compiledCt;
          else spawnerCrosshair = compiledCt;
        }
      }
      doc.actors.push(tpl);
      const run = tpl.behaviors.find((b) => b.kind === "replay");
      const first = run ? { x: run.frames[0], y: run.frames[1] - 0.3, z: run.frames[2] } : bot.route ? bot.route[0] : bot;
      // Faces you (and keeps turning to you), or a fixed direction set in the Studio.
      const fixed = fixedYaw(bot) !== null;
      // Studio/player markers face local -Z; native humanoids face local +Z.
      const facing = (fixed ? rad(fixedYaw(bot)) : yawTo(first, start)) + Math.PI;
      if (turnTaker) {
        const route = { templateId: id, streak: [1, 1] };
        if (bot.move === "still" || bot.move === "strafe") Object.assign(route, { at: pos(bot.x, bot.y, bot.z), rotationY: r2(facing) });
        else if (fixed) route.rotationY = r2(facing); // peek-facing-v1: a peeker's own direction
        if (fixed) route.fixed = true; // marker for the dispatcher below, removed there
        if (bot.move === "still") route.point = true;
        routes.push(route);
        turnBots += 1;
      } else {
        // A little above the floor: the game drops the bot onto whatever is there (a box, a step).
        doc.spawners.push({
          id: `spawner-${n}`, name: itemName(drill, item), kind: "area", actorTemplateId: id, position: pos(first.x, first.y + 0.3, first.z),
          // A copycat's height comes from its recording (jumps, stairs), not from the floor.
          size: pos(0, 0, 0), rotationY: r2(facing), faceTarget: !fixed, groundSnap: !run, maxAlive: 1,
          // A zone: a random point in a w x d area (local x across your view, z toward you) each time,
          // at least 3 degrees (from your start) away from the last one.
          ...(zoneSpawner(item) ? { size: pos(Math.max(0, item.zone.w), 0, Math.max(0, item.zone.d)), minAngularGapFromPrevious: 3, rotationY: r2(facing + ZONE_TURN_SIGN * rad(zoneTurn(item))) } : {}),
          spawnDelay: [r2(Math.max(0.05, item.delay || 0)), r2(Math.max(0.05, item.delay || 0))],
          // The game patch (studio-trigger-line in BiMsX6Xn.js) holds the spawn until you cross a-b.
          ...(bot.trigger ? { trigger: { a: { x: r2(bot.trigger.a.x), z: r2(bot.trigger.a.z) }, b: { x: r2(bot.trigger.b.x), z: r2(bot.trigger.b.z) } } } : {}),
          ...(spawnerCrosshair ? { crosshairTrigger: spawnerCrosshair } : {}),
        });
      }
    }
  }
  if (routes.length) {
    const clear = round.goal === "clear";
    doc.dispatchers = [{
      id: "dispatcher-1", name: "One at a time", routes,
      order: round.order === "inOrder" ? "sequence" : "shuffle",
      // turns-repeat-v1 (21 Nov 2026): random turns can bring the bot you just killed again (game patch
      // aim-turns-repeat in BiMsX6Xn.js); before, 2 bots always alternated.
      ...(round.order === "inOrder" ? {} : { repeat: true }),
      maxAlive: Math.max(1, Math.min(turnBots, Math.round(round.atOnce || 1))),
      // turns-pause-zero-v1 (20 Nov 2026): Pause 0 = the next one right away (no +0.5 s random extra), like a bot's own
      // "Comes back after" 0. Bots taking turns use this pause, not their own Comes back after.
      interval: [r2(round.gap ?? 1), r2((round.gap ?? 1) + ((round.gap ?? 1) > 0 ? 0.5 : 0))],
      // One setting for all bots that take turns: they face you unless one has a fixed direction.
      faceTarget: !routes.some((r) => r.fixed),
      ...(clear ? { total: turnBots } : {}),
    }];
    for (const r of routes) delete r.fixed;
  }
  if (ownDispatchers.some((o) => o.dispatcher.auto)) doc.rules.autoTrades = { p: ["easy", "hard"].includes(round.autoPressure) ? round.autoPressure : "normal" };
  if (ownDispatchers.length) {
    doc.dispatchers = [...(doc.dispatchers || []), ...ownDispatchers.map((o) => o.dispatcher)];
    for (const o of ownDispatchers) doc.actors.push(...o.actors);
  }
  if (plans.length) {
    const w = round.waves || {};
    const num = (v, lo, hi, dflt) => (typeof v === "number" && isFinite(v) ? Math.max(lo, Math.min(hi, v)) : dflt);
    // waves-groups-v1: every group is one step, played in order (the game's "sequence"). Each step carries its own
    // pause before it (gap: between waves for a wave's first group, else between groups) and whether HP / magazine
    // refill when it starts (refill: only a wave's first group). The game reads gap / refill (CnrSARj_.js, v2 patch).
    const pause = r2(num(w.pause ?? w.gap, 0, 30, 2)), groupPause = r2(num(w.groupPause, 0, 30, 0.5));
    doc.waves = {
      order: "sequence",
      first: r2(num(w.first, 0, 30, 1)),
      gap: [pause, pause],
      limit: 0,
      count: w.repeat ? 0 : plans.length, // 0 = start again from wave A until the round ends
      // waves-end-v1: "Round ends": the round is done when the last wave is cleared, even with bots in no wave
      ...(w.repeat ? {} : { endRound: true }),
      hp: w.hp !== false,
      // wave-hp-amount-v1: "Refill HP" amount at each new wave (10-99 = +that much HP up to 100; unset = full + armor)
      ...(w.hp !== false && Number.isFinite(w.hpAmount) && w.hpAmount >= 10 && w.hpAmount < 100 ? { hpAmount: Math.round(w.hpAmount) } : {}),
      ammo: w.ammo !== false,
      // wave-hud-v1: where each step is, for the HUD's wave counter (1-based; only waves / groups that have bots):
      // w of total waves, g of gs groups in that wave, pl of pls plays.
      total: new Set(plans.map((q) => q.wave)).size,
      plans: plans.map((p) => ({
        name: p.name,
        w: [...new Set(plans.map((q) => q.wave))].indexOf(p.wave) + 1,
        g: plans.filter((q) => q.wave === p.wave && q.play === p.play).indexOf(p) + 1,
        gs: plans.filter((q) => q.wave === p.wave && q.play === p.play).length,
        pl: (p.play || 0) + 1,
        pls: wavePlays(waveList(drill)[p.wave]),
        weight: 1,
        gap: p.newWave ? pause : groupPause,
        refill: p.newWave,
        // free: a trading bot whose target isn't in this group comes with the group (no kill to wait for).
        // first / n (waves-trade-start-v1): comes when the group starts; how many times in all (trades count down).
        bots: p.bots.map((b) => {
          const c = waveComing(drill, b.bot, p.bots), free = !!waveTradeMissing(drill, b.bot, p.bots);
          const trading = !free && !!tradeTarget(drill, drill.items.find((i) => i.id === b.bot));
          // first only matters for a trading bot (its kill gate opens at the group start); others always come then.
          return { d: `dispatcher-${itemIndex.get(b.bot)}`, at: r2(num(b.at, 0, 30, 0)), ...(free ? { free: true } : {}), ...(trading && c.first ? { first: true } : {}), ...(c.n > 1 ? { n: c.n } : {}) };
        }),
      })),
    };
  }
  // Lobby category: Scenarios (timed clears), Fundamentals (range), Angle holding (bots
  // that shoot back on a map) or Pre-aim.
  liftDots(doc);
  const type = round.goal === "clear" ? "moment" : !onMap ? "basic" : drill.items.some((i) => i.kind === "bot" && !isDot(i) && i.shoots !== "off") ? "hold" : "aim";
  return { doc, type };
}


// One bot with random spots and/or a random wait: one actor per spot, and a dispatcher that sends
// one at a time, a random spot each time (never the same twice in a row), after a random gap.
// A peeker does one peek per appearance and hides; the gap is its time behind cover.
// trade: { afterKill, delay } for a bot that trades: one appearance per kill of that bot, never by itself.
// A trigger line: nothing shows up until you cross it (then its Shows-up delay, then as usual).
function randomSpotDispatcher(item, n, drill, start, ground, floorAt, trade = null) {
  const clear = drill.round.goal === "clear";
  const name = itemName(drill, item);
  const trigger = !trade && item.trigger;
  if (trade) item = { ...item, back: false, trigger: null };
  const actors = [], routes = [];
  // A peeker that strafes or holds at random: two actors per spot (strafes / holds) in one route group, so
  // the game picks the spot as before (never the same twice in a row), then strafe or hold 50/50.
  const modes = item.move === "peek" ? peekModes(item) : [item.peekStrafe];
  let v = 0;
  const fw = flashWays(item); // flash-chance-v1: with / without flash versions in the spot's group
  const made = new Map(); // flash-chance-slider-v1: repeated ways reuse their bot version
  spotsWithZones(item, start, floorAt, drill).forEach((s, g) => modes.forEach((mode) => fw.forEach((fon) => {
    const key = `${g}|${mode}|${fon}`;
    if (made.has(key)) { routes.push({ ...made.get(key) }); return; }
    const bot = withFlashWay(withFloors({ ...item, x: s.x, y: s.y, z: s.z, ...(s.route ? { route: s.route } : {}), ...(Number.isFinite(s.peekWidth) ? { peekWidth: s.peekWidth } : {}), ...dotSpotFields(item, s), peekStrafe: mode }, ground), fon);
    const id = `actor-${n}${v ? `-spot${v + 1}` : ""}`;
    v += 1;
    actors.push(botTemplate(bot, drill, id, name, start, true));
    const route = { templateId: id, streak: [1, 1] };
    if (modes.length * fw.length > 1) route.group = g;
    if (bot.move === "still" || bot.move === "strafe") {
      const fixed = typeof bot.facing === "number";
      Object.assign(route, { at: pos(bot.x, bot.y, bot.z), rotationY: r2((fixed ? rad(bot.facing) : yawTo(bot, start)) + Math.PI) });
    } else if (fixedYaw(bot) !== null) route.rotationY = r2(rad(fixedYaw(bot)) + Math.PI); // peek-facing-v1
    if (bot.move === "still") route.point = true;
    // A copycat starts at the first frame of its run from this spot.
    const run = bot.move === "copycat" || bot.move === "mirror" || bot.move === "hunter" ? actors[actors.length - 1].behaviors.find((b) => b.kind === "replay") : null;
    // The game only sends routes it knows (cross, strafe or point); the replay then moves it.
    if (run) Object.assign(route, { at: pos(run.frames[0], run.frames[1], run.frames[2]), point: true });
    // rusher-spots-v1 (6 Dec 2026): a Rusher's "path" route is none of those, so a Rusher with random spots
    // never showed up (user: "rusher doesn't show"). Send it as a point at its route's first point; the path moves it.
    const walk = ["patrol", "orbit"].includes(bot.move) ? actors[actors.length - 1].behaviors.find((b) => b.kind === "path") : null;
    if (walk && walk.waypoints && walk.waypoints.length) { const w0 = walk.waypoints[0]; Object.assign(route, { at: pos(w0.x, w0.y, w0.z), point: true }); }
    made.set(key, route);
    routes.push(route);
  })));
  const peek = item.move === "peek";
  const lo = peek ? Math.max(0.2, item.coverWait ?? 1) : Math.max(0, item.backAfter ?? 1.5);
  const extra = peek ? Math.max(0, Math.min(10, item.randomWait || 0)) : item.holdSync ? 0 : backSpread(lo);
  const dispatcher = {
    id: `dispatcher-${n}`, name, routes,
    order: new Set(routes.map((r, i) => r.group ?? `r${i}`)).size > 1 ? "random" : "sequence",
    maxAlive: 1,
    interval: [r2(lo), r2(lo + extra)],
    faceTarget: fixedYaw(item) === null,
  };
  // A peeker's gap above is its time behind cover; after a kill it waits its own "back after" instead
  // (game patch aim-dispatch-kill-wait in BiMsX6Xn.js).
  if (peek && item.back !== false && !clear) {
    const back = Math.max(0, item.backAfter ?? 1.5);
    dispatcher.killDelay = [r2(back), r2(back + (item.holdSync ? 0 : backSpread(back)))];
  }
  if (trade) {
    // studio trades (aim-dispatch-gates): the kill of the traded bot brings it, delay later, once per kill.
    Object.assign(dispatcher, { afterKill: trade.afterKill, spawnDelay: trade.delay, ...(trade.first || {}) });
    return { dispatcher, actors };
  }
  // A copycat runs from the round start (after its Shows-up delay), like one without spots;
  // after that its gap is Comes back after (aim-dispatch-gates, firstDelay).
  if (item.move === "copycat" && !trigger) {
    const d = r2(Math.max(0.05, item.delay || 0));
    dispatcher.firstDelay = [d, d];
  }
  if (trigger) {
    // Waits for you to cross the line (aim-dispatch-gates), then shows up after its delay.
    const d = r2(Math.max(0.05, item.delay || 0));
    Object.assign(dispatcher, { trigger: { a: { x: r2(trigger.a.x), z: r2(trigger.a.z) }, b: { x: r2(trigger.b.x), z: r2(trigger.b.z) } }, spawnDelay: [d, d] });
  }
  // Shows up once: "Clear them all", or a bot set not to come back after it dies.
  if (clear || item.back === false) dispatcher.total = 1;
  return { dispatcher, actors };
}

// ---------- waves (studio-waves-v1, reworked as waves-groups-v1) ----------
// waves-groups-v1 (17 Nov 2026, user: "Wave A: 4 bots come, kill them, then 2 more; then wave B..."):
// round.order "waves" + round.waves = { waves: [{ id, name, groups: [{ id, bots: [{ bot: <item id>, at: s }] }] }],
//   first: s, pause: s (between waves), groupPause: s (between groups), hp: bool, ammo: bool, repeat: bool }
// Waves always play A, B, C... in order. In a wave, group 1 comes at the wave start; each next group comes once
// every bot of the group before is dead. After the last wave: the round is done, or (repeat) wave A again.
// Old drills (studio-waves-v1: round.waves.plans) read as one wave per plan, one group each.
export const waveName = (w, i) => (w.name && w.name.trim()) || `Wave ${String.fromCharCode(65 + (i % 26))}`;
export function waveList(drill) {
  const r = drill.round, w = r.waves;
  if (!w) return [];
  if (Array.isArray(w.waves)) return w.waves;
  if (Array.isArray(w.plans)) return w.plans.map((p) => ({ id: p.id, name: p.name || "", groups: [{ id: `${p.id}-g1`, bots: p.bots || [] }] }));
  return [];
}
// The steps as the game plays them, one per group that has a bot: { wave, group, name, bots, gap, refill }.
// Only bots that still exist, each once per group.
export function wavePlans(drill) {
  const r = drill.round;
  if (r.order !== "waves" || r.goal === "track") return [];
  const isBot = new Set(drill.items.filter((i) => i.kind === "bot").map((i) => i.id));
  const out = [];
  // wave-plays-v1: a wave with "Plays N×" (wv.plays, 1-5) is played N times in a row, each time like a new wave
  // (pause between waves, refills), before the next wave.
  waveList(drill).forEach((wv, wi) => {
    const plays = wavePlays(wv);
    for (let play = 0; play < plays; play++) {
      let first = true;
      (wv.groups || []).forEach((g, gi) => {
        const seen = new Set();
        const bots = (g.bots || []).filter((b) => b && isBot.has(b.bot) && !seen.has(b.bot) && seen.add(b.bot));
        if (!bots.length) return;
        out.push({ wave: wi, group: gi, play, name: `${waveName(wv, wi)}${plays > 1 ? ` (play ${play + 1}/${plays})` : ""} · group ${gi + 1}`, bots, newWave: first });
        first = false;
      });
    }
  });
  return out;
}
export const wavePlays = (wv) => Math.max(1, Math.min(5, Math.round(wv && wv.plays || 1)));
// Step names as the Studio shows them.
export const planName = (p) => p.name;
// The bots that are in at least one wave plan.
export const inWaves = (drill) => new Set(wavePlans(drill).flatMap((p) => p.bots.map((b) => b.bot)));

// A bot in a wave: shows up once per wave its plan is in (from one of its spots at random), never by itself.
// Built like a bot with random spots; the game's wave controller decides when it may come (dispatcher.wave).
// waves-trades-v1: with trade = { afterKill, delay } it only comes after you kill that bot (in its group: the game
// counts kills from the group's start, CnrSARj_.js patch-studio-waves-v3.cjs).
function waveDispatcher(item, n, drill, start, ground, floorAt, trade = null) {
  const o = randomSpotDispatcher({ ...item, back: false, trigger: null, tradeOf: null, randomWait: 0, waveOnce: true }, n, drill, start, ground, floorAt);
  const d = o.dispatcher;
  for (const k of ["total", "killDelay", "firstDelay", "trigger", "spawnDelay", "afterKill", "afterKillFirst"]) delete d[k];
  d.interval = [0, 0];
  d.wave = true;
  // tradeD (waves-trade-start-v1): the partner's dispatcher, so the game can stop waiting once it can't come again.
  if (trade) Object.assign(d, { afterKill: trade.afterKill, spawnDelay: trade.delay, tradeD: trade.partner });
  return o;
}
// waves-trade-start-v1: how a wave bot comes in one group. { first: comes when the group starts, n: appearances in all }.
// No trade (or its partner isn't in the group): once, with the group. A trade: "Also there when its group starts"
// (tradeStart) adds that first appearance; then up to waveTrades (1-5) appearances as a trade.
export function waveComing(drill, botId, groupBots) {
  const it = drill.items.find((i) => i.id === botId);
  if (!it || !tradeTarget(drill, it) || waveTradeMissing(drill, botId, groupBots)) return { first: true, n: 1 };
  // wave-plays-v1: once as a trade per group (the per-bot count is gone; repeat a whole wave with Plays N× instead).
  return { first: !!it.tradeStart, n: (it.tradeStart ? 1 : 0) + 1 };
}
// The bot a wave bot trades, if that bot is in no group with it there (then it comes with the group instead).
export function waveTradeMissing(drill, botId, groupBots) {
  const it = drill.items.find((i) => i.id === botId), tt = tradeTarget(drill, it);
  if (!tt) return null;
  // waves-unstick-v1: a partner outside the group counts as missing too, also one that is in no wave (there all round):
  // once it was dead for good, the group waited forever (waves-fuzz.mjs). Such a bot now comes with its group.
  return groupBots.some((x) => x.bot === tt.id) ? null : tt;
}

function withFloors(bot, ground) {
  const b = { ...bot, y: ground(bot.x, bot.z, bot.y) };
  if (bot.route) b.route = bot.route.map((p) => ({ ...p, y: ground(p.x, p.z, p.y) }));
  return b;
}

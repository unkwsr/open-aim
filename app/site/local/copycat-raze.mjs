// copycat-raze-arms-v1 (2 Dec 2026): Raze copycats use their kit like you did (handoff.md CM-D).
// The run's Raze events (behavior n.rz, flat [seconds, kind, a..f] x 8, world space, app/studio/drill.js copycatRaze):
//   1 satchel thrown (from, velocity)  2 stuck (at, normal)  3 blast (at, armed)  4 launcher out (quick)
//   5 rocket fired (from, direction)  6 rocket blast (at)  7 launcher put away.
// ccRazeBody (sim, BiMsX6Xn aimReplayPlace, every tick): while her hands are on the kit the copycat's body is the COUNTER RAZE
// ULT bot's layered body (raze-intercept.mjs bodyState: LowerBody run / jump by movement against her facing, UpperBody
// grenade throw / launcher equip / idle / fire, FullBody jump fire), through actor.razeMotion 'raze-live' like that bot, so
// the drawn body and the hitboxes (pose-sampler.mjs) agree. actor.ccRzHide: launcher out (the renderer hides her gun).
// ccRazeRockets (sim, CnrSARj_ step): her rockets as real projectiles at you, like the COUNTER RAZE ULT rocket.
import { rocketSpeed } from './raze-intercept.mjs';
import { razeTuning as RT } from './raze-intercept/tuning.mjs';
const THROW = .735, EQUIP = 2, FIRE = 1.3, DT = 1 / 128;
// copycat-jett-arms-v1: Jett Blade Storm / Cloudburst (montage lengths from exports/auto/copycat-jett-arms).
const J_EQUIP = 1.66667, J_ATK = 1.3, J_FAN = 1, J_SMOKE = .5;
const clamp = (x, a, b) => Math.max(a, Math.min(b, x)), ease = (x, to, rate, dt) => x + (to - x) * Math.min(1, rate * dt);

// Parsed once per behavior (not enumerable: never sent / cloned with the doc).
function parse(n) {
  let E = n.__rzp; if (E) return E;
  const R = Array.isArray(n.rz) ? n.rz : [], acts = [], fires = [], knives = []; let nThrow = 0;
  for (let i = 0; i + 8 <= R.length; i += 8) {
    const t = R[i], k = R[i + 1];
    if (k === 1) acts.push([t, 'throw']); else if (k === 4) acts.push([t, R[i + 2] ? 'back' : 'equip']); else if (k === 7) acts.push([t, 'away']);
    else if (k === 8) acts.push([t, 'jEquip']); else if (k === 11) acts.push([t, 'jAway']); else if (k === 12) acts.push([t, 'jSmoke']);
    else if (k === 9) { const fan = R[i + 6] === 1; acts.push([t, fan ? 'jFan' : nThrow++ % 2 ? 'jAtk2' : 'jAtk1']); knives.push({ t, dir: { x: R[i + 2], y: R[i + 3], z: R[i + 4] }, count: Math.max(1, Math.min(5, R[i + 5] | 0)), fan }); }
    else if (k === 5) { acts.push([t, 'fire']); fires.push({ t, from: { x: R[i + 2], y: R[i + 3], z: R[i + 4] }, dir: { x: R[i + 5], y: R[i + 6], z: R[i + 7] } }); }
  }
  acts.sort((a, b) => a[0] - b[0]);
  E = { acts, fires, knives }; Object.defineProperty(n, '__rzp', { value: E, enumerable: false }); return E;
}
// Hands on the kit at time t? launcher: out (model shown), busy: Raze body needed, fireT: last shot.
function handsAt(acts, t) {
  let launcher = false, throwT = -1e9, fireT = -1e9, equipT = -1e9, knives = false, smokeT = -1e9;
  for (const [x, k] of acts) { if (x > t) break;
    if (k === 'jEquip') knives = true; else if (k === 'jAway') knives = false; else if (k === 'jSmoke') smokeT = x;
    if (k === 'throw') { throwT = x; launcher = false; } else if (k === 'equip' || k === 'back') { launcher = true; equipT = x; } else if (k === 'away') launcher = false; else if (k === 'fire') { fireT = x; } }
  const ft = t - fireT; if (ft >= 0 && ft >= .7) { if (fireT > equipT) launcher = false; }
  const busy = launcher || t - throwT < THROW || ft >= 0 && ft < FIRE || knives || t - smokeT < J_SMOKE;
  return { launcher: launcher || ft >= 0 && ft < .7, busy, fireT, throwT, knives };
}
export function ccRazeBody(n, e, s, t, vx, vz) {
  const { acts, fires, knives } = parse(n);
  let k = 0; for (const f of fires) if (f.t <= t + 1e-6) k++;
  let kn = 0; for (const f of knives) if (f.t <= t + 1e-6) kn++;
  s.rzFires = k; s.jKnives = kn;
  s.rzT = t; s.rzEv = n.rz;
  s.rzSmk = n.smokes; // copycat-smoke-trail-v1: landing spots of her Cloudbursts ([t, x, y, z] flat) for the flight drawn by copycat-raze-display.mjs
  const h = handsAt(acts, t), a = e.__ccRzA ??= { air: 0, airT: 0, run: 0, gait: 0, f: 0, r: 0, was: true, old: 0, mixed: 1, N: 1, E: 0, S: 0, W: 0, jf: null };
  // Lower body clocks run every tick (cheap), so the body is warm when the kit comes out.
  const air = s.air === 1, dt = DT;
  if (air && !a.was && a.air > .02) { a.old = a.airT; a.mixed = 0; } else if (a.mixed < 1) { a.mixed = Math.min(1, a.mixed + dt / .14); a.old += dt; }
  if (air && !a.was) a.airT = 0; a.was = air; a.airT += dt; a.air = ease(a.air, air ? 1 : 0, 12, dt);
  const yaw = e.facingYaw ?? 0, c = Math.cos(yaw), sn = Math.sin(yaw), fwd = vx * sn + vz * c, right = vx * -c + vz * sn, speed = Math.hypot(fwd, right);
  a.f = ease(a.f, fwd, 14, dt); a.r = ease(a.r, right, 14, dt); a.run = ease(a.run, air ? a.run : Math.min(1, speed / 2), 12, dt); a.gait += dt * Math.min(1.6, Math.max(.3, speed / 5.85));
  if (!h.busy) { if (e.razeMotion) { delete e.razeMotion; delete e.razeAnim; delete e.razeTime; } if (e.ccRzHide) e.ccRzHide = 0; a.jf = null; return; }
  const dir = (f, r, max) => { let N = Math.max(0, f) / max, S = Math.max(0, -f) / max, E = Math.max(0, r) / max, W = Math.max(0, -r) / max; const sum = N + S + E + W; if (sum > 1) { N /= sum; S /= sum; E /= sum; W /= sum; } return { N, S, E, W, left: Math.max(0, 1 - N - S - E - W) }; };
  const l = [], ground = 1 - a.air;
  if (ground > .002) { const m = Math.hypot(a.f, a.r); if (m > .4) { const d = dir(a.f, a.r, m), sum = d.N + d.S + d.E + d.W; for (const q of 'NESW') a[q] = ease(a[q], d[q] / sum, 10, dt); } l.push(['l.idle', t, ground * (1 - a.run)]); for (const q of 'NESW') l.push(['l.run' + q, a.gait, ground * a.run * a[q]]); }
  if (a.air > .002) { const d = dir(a.f, a.r, 7.2); for (const [jt, w] of a.mixed < 1 ? [[a.old + .05, 1 - a.mixed], [a.airT + .05, a.mixed]] : [[a.airT + .05, 1]]) { l.push(['l.jump', jt, a.air * w * d.left]); for (const q of 'NESW') if (d[q] > 0) l.push(['l.jump' + q, jt, a.air * w * d[q]]); } }
  // Upper body: the last thing she did over the one before (blend times from raze-intercept.mjs bodyState).
  let from = ['u.rest', 0], to = ['u.rest', 0], at = 0, blend = .15;
  const JLEN = { jAtk1: J_ATK, jAtk2: J_ATK, jFan: J_FAN, jSmoke: J_SMOKE };
  const clip = (x, kind) => { const u = t - x; if (kind === 'throw') return ['u.throw', u];
    if (kind === 'jEquip') return u < J_EQUIP ? ['u.jEquip', u] : ['u.jIdle', u - J_EQUIP]; if (kind === 'jAway') return ['u.rest', 0]; if (JLEN[kind]) return ['u.' + kind, u]; if (kind === 'equip') return u < EQUIP ? ['u.equip', u] : ['u.idle', u - EQUIP]; if (kind === 'away') return ['u.rest', 0]; return ['u.idle', u]; };
  let out = false;
  for (const [x, kind] of acts) {
    if (x > t) break; if (kind === 'fire') continue;
    if (kind === 'jEquip') out = true; else if (kind === 'jAway') out = false;
    from = to; to = clip(x, kind); at = x; blend = kind === 'throw' ? .06 : kind === 'equip' || kind === 'jEquip' ? .1 : kind === 'away' || kind === 'jAway' ? .2 : kind === 'jSmoke' ? .05 : kind[0] === 'j' ? .05 : .22;
    // a knife throw / fan / smoke throw ends: back to holding the knives, or to rest
    if (JLEN[kind] && t - x > JLEN[kind] - .15 && !acts.some((q) => q[0] > x && q[0] <= t)) { from = to; to = out ? ['u.jIdle', t - x] : ['u.rest', 0]; at = x + JLEN[kind] - .15; blend = .15; }
    if (kind === 'throw' && t - x > THROW - .2 && !acts.some((q) => (q[1] === 'back' || q[1] === 'equip') && q[0] > x && q[0] < x + 1)) { from = to; to = ['u.rest', 0]; at = x + THROW - .2; blend = .2; }
  }
  const ft = t - h.fireT, fired = ft >= 0 && ft < FIRE + .2;
  if (fired && a.jf === null) a.jf = air; if (!fired) a.jf = null;
  if (fired && !a.jf && ft < FIRE) { from = to; to = ['u.fire', ft]; at = h.fireT; blend = .02; }
  if (fired && ft > .7 && !(a.jf && ft < FIRE)) { from = to; to = ['u.rest', 0]; at = h.fireT + (a.jf ? FIRE : .7); blend = .2; }
  const w = Math.min(1, Math.max(0, (t - at) / blend));
  const f = fired && a.jf && ft < FIRE ? [ft, Math.min(1, ft / .05) * Math.min(1, (FIRE - ft) / .1)] : null;
  e.razeMotion = 'raze-live'; e.razeTime = t; e.razeAnim = { l, u: [from, to, w], f, p: 0 };
  e.ccRzHide = h.launcher || h.knives ? 1 : 0;
  // Launcher out / firing / throwing: no bullets from her gun.
  s.fire = 0;
  // Launcher model pose for the display: fold-out while equipping, the fire clip, else idle.
  s.rzGun = h.launcher ? (ft >= 0 && ft < FIRE ? ['fire', ft] : ['idle', 0]) : null;
  if (h.launcher && !(ft >= 0 && ft < FIRE)) { let eq = -1; for (const [x, kind] of acts) { if (x > t) break; if (kind === 'equip') eq = x; else if (kind === 'back') eq = -1; } if (eq >= 0 && t - eq < EQUIP) s.rzGun = ['equip', t - eq]; }
}

// Rockets: one per recorded shot that the run reaches (a loop / pingpong turn arms them again). Fired from her chest toward
// your feet (the COUNTER RAZE ULT bot's aim), game speed curve, blast damage 150 inside 4.5 m to 30 at 7 m, no damage
// through walls or while you Dismiss. actor.ccRocket / ccRocketBoom are drawn by copycat-raze-display.mjs.
const len = (v) => Math.hypot(v.x, v.y, v.z), norm = (v) => { const d = len(v) || 1; return { x: v.x / d, y: v.y / d, z: v.z / d }; };
export function ccRazeRockets({ player: p, actors, tick, dt, events, ray, damage }) {
  for (const a of actors) {
    const s = a.behavior?.replay; if (!s || s.rzFires === undefined) continue;
    if (a.__rzN === undefined || s.rzFires < a.__rzN) a.__rzN = s.rzFires; // spawned mid-run / run turned back: no catch-up shots
    if (s.rzFires > a.__rzN && a.alive && a.visible !== false && !a.ccRocket) {
      a.__rzN = s.rzFires;
      const pos = { x: a.position.x + (a.offset?.x ?? 0), y: a.position.y + (a.offset?.y ?? 0), z: a.position.z + (a.offset?.z ?? 0) };
      const toward = norm({ x: p.position.x - pos.x, y: 0, z: p.position.z - pos.z }), from = { x: pos.x + toward.x * .75, y: pos.y + 1.3, z: pos.z + toward.z * .75 };
      const direction = norm({ x: p.position.x - from.x, y: p.position.y + .12 - from.y, z: p.position.z - from.z });
      a.ccRocket = { position: from, direction, age: 0, born: tick };
      events.push({ tick, kind: 'copycatRocketFired', actorId: a.id, position: { ...from } });
    } else if (s.rzFires > a.__rzN) a.__rzN = s.rzFires;
    if (s.jKnives !== undefined) ccJettKnives(a, s, p, tick, events, ray, damage);
    const r = a.ccRocket; if (!r || tick <= r.born) continue;
    const d = rocketSpeed(r.age + dt * .5) * dt, old = r.position, dir = r.direction;
    let hit = ray(old, dir, d);
    if (!(p.reDismissUntil > tick)) {
      const c = { x: p.position.x, y: p.position.y + .9, z: p.position.z }, v = { x: c.x - old.x, y: c.y - old.y, z: c.z - old.z };
      const along = v.x * dir.x + v.y * dir.y + v.z * dir.z, cl = clamp(along, 0, d), dist = Math.hypot(old.x + dir.x * cl - c.x, old.y + dir.y * cl - c.y, old.z + dir.z * cl - c.z);
      if (dist < .4 && (!hit || cl < hit.t)) hit = { t: cl };
    }
    const k = hit?.t ?? d;
    a.ccRocket = { ...r, position: { x: old.x + dir.x * k, y: old.y + dir.y * k, z: old.z + dir.z * k }, age: r.age + dt };
    if (hit || a.ccRocket.age >= RT.life) {
      const boom = a.ccRocket.position, center = { x: p.position.x, y: p.position.y + .9, z: p.position.z }, distance = len({ x: boom.x - center.x, y: boom.y - center.y, z: boom.z - center.z });
      const delta = { x: center.x - boom.x, y: center.y - boom.y, z: center.z - boom.z }, L = len(delta);
      const wall = L > .1 ? ray({ x: boom.x + delta.x / L * .08, y: boom.y + delta.y / L * .08, z: boom.z + delta.z / L * .08 }, norm(delta), Math.max(0, L - .15)) : null;
      const raw = distance <= RT.radius && !wall ? RT.maxDamage + (RT.minDamage - RT.maxDamage) * clamp((distance - RT.inner) / (RT.radius - RT.inner), 0, 1) : 0;
      const dealt = damage(p.reDismissUntil > tick ? 0 : raw);
      a.ccRocketBoom = { ...boom, tick }; a.ccRocket = null;
      events.push({ tick, kind: 'copycatRocketBlast', actorId: a.id, damage: dealt, position: { ...boom } });
    }
  }
}

// copycat-jett-arms-v1: her Blade Storm knives. Each recorded throw (your look then, so aimed where the recording's target bot
// stood = your start spot) is a hit-scan knife from her eyes when the run gets there; a fan throws all its knives 3 deg apart.
// Hits on you: 150 head / 50 body (VALORANT's Blade Storm numbers; not read from the files), walls stop it, Dismiss protects.
// actor.ccKnives: the flying knives for copycat-raze-display.mjs.
const FAN_DEG = 3, EYE = 1.55;
function ccJettKnives(a, s, p, tick, events, ray, damage) {
  if (a.__jkN === undefined || s.jKnives < a.__jkN) a.__jkN = s.jKnives;
  if (a.ccKnives?.length) a.ccKnives = a.ccKnives.filter((k) => tick - k.born < 128);
  if (s.jKnives <= a.__jkN) return;
  const list = parse(s.__n ?? { rz: s.rzEv }).knives;
  for (let i = a.__jkN; i < s.jKnives && i < list.length; i++) {
    const kn = list[i]; if (!a.alive || a.visible === false) continue;
    const from = { x: a.position.x + (a.offset?.x ?? 0), y: a.position.y + (a.offset?.y ?? 0) + EYE, z: a.position.z + (a.offset?.z ?? 0) };
    const n0 = kn.fan ? kn.count : 1;
    for (let j = 0; j < n0; j++) {
      const ang = (j - (n0 - 1) / 2) * FAN_DEG * Math.PI / 180, c = Math.cos(ang), sn = Math.sin(ang), d0 = kn.dir;
      const dir = norm({ x: d0.x * c - d0.z * sn, y: d0.y, z: d0.x * sn + d0.z * c });
      const wall = ray(from, dir, 60), reach = wall ? wall.t : 60;
      // closest approach to your body line (feet + .1 .. head top 1.85)
      const fx = p.position.x, fz = p.position.z, along = (fx - from.x) * dir.x + (fz - from.z) * dir.z, hor = Math.hypot(dir.x, dir.z) || 1;
      const tt = clamp(along / (hor * hor), 0, reach), px = from.x + dir.x * tt, py = from.y + dir.y * tt, pz = from.z + dir.z * tt;
      const off = Math.hypot(px - fx, pz - fz), h = py - p.position.y;
      let hit = null;
      if (off < .38 && h > .05 && h < 1.9 && !(p.reDismissUntil > tick)) hit = h > 1.5 ? 'head' : 'body';
      const len = hit ? tt : reach;
      (a.ccKnives ??= []).push({ born: tick, from, dir, len });
      const dealt = hit ? damage(hit === 'head' ? 150 : 50) : 0;
      events.push({ tick, kind: 'copycatKnife', actorId: a.id, hit, damage: dealt, fan: kn.fan ? 1 : 0 });
    }
  }
  a.__jkN = s.jKnives;
}

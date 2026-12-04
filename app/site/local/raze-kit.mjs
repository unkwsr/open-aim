// Raze (game name "Clay") Blast Pack (Q) and Showstopper (X) for the player, 29 Nov 2026. raze-kit-v1.
// Every number and formula is from the installed game (exports/auto/raze-satchel-ult, Blueprint bytecode read with
// tools/kismet/decompile.cjs); cm -> m. What the files do not say is listed at the bottom of previews/raze-kit/NUMBERS.md.
//  Ability_Clay_Q_Satchel    2 charges; state machine: throw -> UnequipDelay .7 s (hands busy) -> gun; detonate allowed
//                            .15 s after the throw; next throw .15 s after BOTH the .7 s and the detonation.
//  Projectile_TossBase       1650 cm/s, gravity x0.7 of DefaultGravityZ -2500, +10 % of your velocity, sphere 5.75 cm,
//                            UpwardArc 8 deg, ThrowOffset 40 cm forward. Sticks. Arms 1.5 s after sticking. Life 5 s.
//  GameObject_Clay_Q_Explosion  search radius 500; damage only when armed: 50 inside 150 cm to 10 at 500 cm.
//  ForceModule_Clay_Q_KnockbackSelf (parent ForceModule_Knockback): .6 s, strength 1100, HorizontalMult .75, KnockUp 225.
//  Ability_Clay_X_RocketLauncher  equip 1.4 s, quick re-equip .7 s, 10 s timer from the press, force .3 s + unequip .4 s,
//                            timeout .4 s. ForceModule_Clay_X_Knockback: backwards along the view, 850, KnockUp 500.
//  Projectile_Clay_X_Rocket  500 -> 5000 cm/s curve, no gravity, life 10 s, 150 inside 450 cm to 30 at 700 cm.
import { rocketSpeed } from './raze-intercept.mjs';
export const razeKitTuning = Object.freeze({
  charges: 2, throwSpeed: 16.5, throwGravity: 25 * .7, throwArcDeg: 8, throwOffset: .4, throwInherit: .1, radius: .0575,
  unequipDelay: .7, throttle: .15, armSeconds: 1.5, satchelLife: 5,
  blastRadius: 5, damageInner: 1.5, damageBase: 50, damageMin: 10,
  forceSeconds: .6, strength: 11, horizontal: .75, knockUp: 2.25, knockUpFadeHeight: 2,
  equipSeconds: 1.4, quickEquipSeconds: .7, ultSeconds: 10, fireSeconds: .3, afterFireSeconds: .4, timeoutSeconds: .4,
  ultStrength: 8.5, ultKnockUp: 5, ultForceSeconds: .3,
  rocketLife: 10, rocketInner: 4.5, rocketRadius: 7, rocketMax: 150, rocketMin: 30,
  runSpeed: 6.75, capsuleHalf: .98, capsuleRadius: .42,
});
const T = razeKitTuning;
export const razeFields = ['rzCharges', 'rzSat', 'rzThrowAt', 'rzBoomAt', 'rzBooms', 'rzMods', 'rzUntil', 'rzEquipAt', 'rzQuick', 'rzFireAt', 'rzAwayAt', 'rzRocket', 'rzRocketBoom', 'rzHeld', 'rzN', 'rzRun', 'rzBack', 'rzPressAt', 'rzUltAt'];
const ticks = (s, dt) => Math.round(s / dt);
const len = v => Math.hypot(v.x, v.y, v.z), clamp = (x, a, b) => Math.max(a, Math.min(b, x));
const unit = v => { const d = len(v); return d < 1e-9 ? { x: 0, y: 0, z: 0 } : { x: v.x / d, y: v.y / d, z: v.z / d }; };
const view = (p, up = 0) => { const pitch = Math.min(Math.PI / 2, p.pitch + up), c = Math.cos(pitch); return { x: -Math.sin(p.yaw) * c, y: Math.sin(pitch), z: -Math.cos(p.yaw) * c }; };
// UE RCIM_Cubic between two keys (tangents per second).
function cubic(t, a, b, la, tb) { t = clamp(t, 0, 1); const t2 = t * t, t3 = t2 * t; return (2 * t3 - 3 * t2 + 1) * a + (t3 - 2 * t2 + t) * la + (3 * t2 - 2 * t3) * b + (t3 - t2) * tb; }
const halfHeight = p => T.capsuleHalf - .3 * (p.crouchAmount ?? 0);
export const razeCentre = p => ({ x: p.position.x, y: p.position.y + halfHeight(p), z: p.position.z });

// Curve_Clay_Q_PitchForgiveness: cubic (-88,-90) -> (88,90), flat ends.
export function razePitch(deg) { return cubic((deg + 88) / 176, -90, 90, 0, 0); }
// ForceModule_Knockback.GetAppliedForce: strength and knock-up are scaled by the speed you already have.
function applied(v, dir, strength, knockUp, horizontal, curve) {
  const s = strength * curve((v.x * dir.x + v.y * dir.y + v.z * dir.z) / strength), up = knockUp * curve(unit(v).y);
  return { x: v.x + dir.x * s * horizontal, y: v.y + dir.y * s + up, z: v.z + dir.z * s * horizontal };
}
// Curve_Clay_Q_BoostModifier: linear (-1,2) -> (1,0). Curve_Clay_X_BoostModifier: linear (-1,1.75) -> (1,.2).
const qCurve = x => 1 - clamp(x, -1, 1), xCurve = x => 1.75 + (clamp(x, -1, 1) + 1) / 2 * (.2 - 1.75);
export function razeSatchelVelocity(v, centre, source, jumpHeight) {
  // GetKnockbackDirection: satchel -> body centre, pitch pushed toward straight up / down by the forgiveness curve.
  const d = unit({ x: centre.x - source.x, y: centre.y - source.y, z: centre.z - source.z });
  const pitch = razePitch(Math.asin(clamp(d.y, -1, 1)) * 180 / Math.PI) * Math.PI / 180, yaw = Math.atan2(d.z, d.x), c = Math.cos(pitch);
  const dir = { x: Math.cos(yaw) * c, y: Math.sin(pitch), z: Math.sin(yaw) * c };
  // Initialize: KnockUp *= DesiredZVelocityByJumpHeight (1 on the ground -> 0 at 200 cm above the jump start).
  return applied(v, dir, T.strength, T.knockUp * (1 - clamp(jumpHeight / T.knockUpFadeHeight, 0, 1)), T.horizontal, qCurve);
}
export function razeRocketVelocity(v, look) { return applied(v, { x: -look.x, y: -look.y, z: -look.z }, T.ultStrength, T.ultKnockUp, 1, xCurve); }
function launch(p, v, kind, tick) {
  p.velocity = { x: v.x, y: v.z }; p.verticalVelocity = v.y;
  if (v.y > 0) { if (p.grounded) { p.jumpY0 = p.position.y; p.jumpY1 = p.position.y; } p.grounded = false; }
  p.airSpeedCap = Math.max(p.airSpeedCap ?? 0, Math.hypot(v.x, v.z)); // only the legacy (non-game) mover reads this
  p.rzMods = [...(p.rzMods ?? []), { kind, at: tick }].slice(-4);
}
// Movement multipliers while a force module is on (module time 0-1). Braking = the parent's DefaultForceEaseOut on Q.
export function razeMods(p, tick, dt) {
  let out = null;
  for (const m of p.rzMods ?? []) {
    const u = (tick - m.at) * dt / (m.kind === 'q' ? T.forceSeconds : T.ultForceSeconds);
    if (u < 0 || u >= 1) continue;
    out ??= { accel: 1, friction: 1, braking: 1, decay: 1 };
    if (m.kind === 'q') { out.accel *= cubic(u, .2, 1, 1.3245, 0); out.friction *= cubic(u, .4, 1, 0, 1.1383231); out.braking *= cubic(u, 0, 1, 0, 3.0147748); out.decay = cubic(u, -.05, 0, 0, 0); }
    else { out.accel *= cubic(u, 2, 1, 0, 0); out.friction *= cubic(u, 0, 1, 0, 3.5054529); out.braking *= cubic(u, 0, 1, 0, 3.1683908); out.decay = cubic(u, -.07, 0, 0, 0); }
  }
  return out;
}
function toCapsule(point, feet, half) {
  const seg = half - T.capsuleRadius, cy = feet.y + half, dy = Math.max(0, Math.abs(point.y - cy) - seg);
  return Math.max(0, Math.hypot(point.x - feet.x, dy, point.z - feet.z) - T.capsuleRadius);
}
export const razeHandsBusy = (p, tick, dt) => p.rzEquipAt !== undefined || p.rzFireAt !== undefined || (p.rzAwayAt ?? -1) > tick || p.rzThrowAt !== undefined && tick - p.rzThrowAt < ticks(T.unequipDelay, dt);
const launcherOut = p => p.rzEquipAt !== undefined || p.rzFireAt !== undefined;
export function razeHolster(p) { if (p.rzEquipAt !== undefined && p.rzFireAt === undefined) { delete p.rzEquipAt; return true; } return false; }

// ctx: { eye, ray(from, dir, len) -> {t, nx, ny, nz} | null, hurt(point, damageAt(distance), inner) , limited }
export function stepRaze(p, tick, dt, { q = false, x = false, fire = false, limited = false, eye, ray, hurt = () => {} } = {}) {
  const ev = [], pressed = fire && p.rzHeld !== 1;
  p.rzHeld = fire ? 1 : 0; p.rzCharges ??= T.charges;
  if (pressed) p.rzPressAt = tick;
  if (p.rzMods) p.rzMods = p.rzMods.filter(m => (tick - m.at) * dt < T.forceSeconds);
  const alive = (p.health ?? 100) > 0;
  // --- satchel in the air / stuck ---
  let s = p.rzSat;
  if (s) {
    s = p.rzSat = { ...s };
    if (!s.stuck && tick > s.born) {
      const move = { x: s.vx * dt, y: s.vy * dt - .5 * T.throwGravity * dt * dt, z: s.vz * dt }, L = len(move), d = unit(move), hit = ray({ x: s.x, y: s.y, z: s.z }, d, L + T.radius);
      if (hit && hit.t <= L + T.radius) {
        let n = { x: hit.nx ?? 0, y: hit.ny ?? 1, z: hit.nz ?? 0 }; if (n.x * d.x + n.y * d.y + n.z * d.z > 0) n = { x: -n.x, y: -n.y, z: -n.z };
        s.x += d.x * hit.t + n.x * T.radius; s.y += d.y * hit.t + n.y * T.radius; s.z += d.z * hit.t + n.z * T.radius;
        s.nx = n.x; s.ny = n.y; s.nz = n.z; s.stuck = 1; s.stuckAt = tick; ev.push({ kind: 'razeSatchelStick', position: { x: s.x, y: s.y, z: s.z } });
      } else { s.x += move.x; s.y += move.y; s.z += move.z; s.vy -= T.throwGravity * dt; }
    }
    if (s.stuck && !s.armed && tick - s.stuckAt >= ticks(T.armSeconds, dt)) { s.armed = 1; ev.push({ kind: 'razeSatchelArmed' }); }
  }
  // --- Q: detonate, or throw ---
  const boom = () => {
    const at = { x: s.x, y: s.y, z: s.z }, c = razeCentre(p);
    // A little off the surface, so the surface it sits on does not block the check.
    const from = { x: at.x + (s.nx ?? 0) * .05, y: at.y + (s.ny ?? 0) * .05, z: at.z + (s.nz ?? 0) * .05 };
    const clear = to => { const v = { x: to.x - from.x, y: to.y - from.y, z: to.z - from.z }, L = len(v); if (L < .1) return true; const h = ray(from, unit(v), L); return !h || h.t >= L - .05; };
    const reach = toCapsule(at, p.position, halfHeight(p)) <= T.blastRadius && [c, { ...c, y: p.position.y + .1 }, { ...c, y: p.position.y + 2 * halfHeight(p) - .1 }].some(clear);
    if (alive && reach) {
      const height = p.grounded ? 0 : Math.max(0, p.position.y - (p.jumpY0 ?? p.position.y));
      launch(p, razeSatchelVelocity({ x: p.velocity.x, y: p.verticalVelocity, z: p.velocity.y }, c, at, height), 'q', tick);
    }
    if (s.armed) hurt(from, d => d > T.blastRadius ? 0 : T.damageBase + (T.damageMin - T.damageBase) * clamp((d - T.damageInner) / (T.blastRadius - T.damageInner), 0, 1), clear);
    ev.push({ kind: 'razeSatchelBoom', position: at, armed: s.armed ? 1 : 0, self: reach ? 1 : 0 });
    p.rzBooms = [...(p.rzBooms ?? []), { ...at, tick, armed: s.armed ? 1 : 0 }].slice(-3);
    p.rzSat = null; s = null; p.rzBoomAt = tick;
  };
  if (s && (tick - s.born >= ticks(T.satchelLife, dt) || q && alive && tick - s.born >= ticks(T.throttle, dt))) boom();
  else if (q && alive && !s && p.rzCharges > 0) {
    const ready = Math.max(p.rzThrowAt === undefined ? -1e9 : p.rzThrowAt + ticks(T.unequipDelay, dt), p.rzBoomAt ?? -1e9) + ticks(T.throttle, dt);
    // Q is an input of the idle ability: not while the launcher is firing / being put away.
    if (tick >= ready && p.rzFireAt === undefined && !((p.rzAwayAt ?? -1) > tick)) {
      // UnequipState: bIgnorePlayerSettingsAndReequipMostRecent, EquipSpeed::Fast -> the launcher comes back by itself (the ult cancel).
      if (p.rzEquipAt !== undefined) { delete p.rzEquipAt; p.rzBack = 1; }
      if (limited) p.rzCharges -= 1;
      const d = view(p, T.throwArcDeg * Math.PI / 180), f = view(p);
      const hit = ray(eye, f, T.throwOffset), k = hit ? Math.max(0, hit.t - T.radius) : T.throwOffset;
      p.rzN = (p.rzN ?? 0) + 1; p.rzThrowAt = tick;
      p.rzSat = { id: p.rzN, born: tick, x: eye.x + f.x * k, y: eye.y + f.y * k, z: eye.z + f.z * k,
        vx: d.x * T.throwSpeed + p.velocity.x * T.throwInherit, vy: d.y * T.throwSpeed + p.verticalVelocity * T.throwInherit, vz: d.z * T.throwSpeed + p.velocity.y * T.throwInherit };
      ev.push({ kind: 'razeSatchelThrow', position: { x: p.rzSat.x, y: p.rzSat.y, z: p.rzSat.z } });
    }
  }
  // --- X: launcher ---
  const on = p.rzUntil !== undefined;
  if (p.rzBack && (!on || !alive)) delete p.rzBack;
  if (p.rzBack && !launcherOut(p) && tick - p.rzThrowAt >= ticks(T.unequipDelay, dt)) { delete p.rzBack; p.rzEquipAt = tick; p.rzQuick = 1; ev.push({ kind: 'razeUltReequip', auto: 1 }); }
  if (x && alive && !launcherOut(p) && !razeHandsBusy(p, tick, dt)) {
    if (on) { p.rzEquipAt = tick; p.rzQuick = 1; ev.push({ kind: 'razeUltReequip' }); }
    else if (!limited || !p.rzRun?.ultUsed) { p.rzUntil = tick + ticks(T.ultSeconds, dt); p.rzUltAt = tick; p.rzEquipAt = tick; p.rzQuick = 0; if (p.rzRun) p.rzRun = { ...p.rzRun, ultUsed: 1 }; ev.push({ kind: 'razeUltEquip' }); }
  }
  const equipped = p.rzEquipAt !== undefined && p.rzFireAt === undefined && tick - p.rzEquipAt >= ticks(p.rzQuick ? T.quickEquipSeconds : T.equipSeconds, dt);
  // raze-ult-fire-v4 (30 Nov 2026): any click made after X and still held shoots the moment the launcher is ready: during
  // the 1.4 s equip, or mid-air after a Blast Pack while the launcher comes back (user: X, double satchel, click in the
  // air "takes so much to shoot"; v3 dropped that click). A click held from before X (shooting the gun) does not.
  if (fire && equipped && alive && p.rzUntil !== undefined && tick < p.rzUntil && (pressed || (p.rzPressAt ?? -1) >= (p.rzUltAt ?? Infinity))) {
    const look = view(p);
    p.rzFireAt = tick; delete p.rzUntil; // firing ends the timer
    p.rzN = (p.rzN ?? 0) + 1;
    p.rzRocket = { id: p.rzN, born: tick, age: 0, position: { ...eye }, direction: look };
    ev.push({ kind: 'razeRocketFire', position: { ...eye }, direction: look });
    launch(p, razeRocketVelocity({ x: p.velocity.x, y: p.verticalVelocity, z: p.velocity.y }, look), 'x', tick);
  }
  if (p.rzUntil !== undefined && tick >= p.rzUntil) { delete p.rzUntil; if (p.rzEquipAt !== undefined) { delete p.rzEquipAt; p.rzAwayAt = tick + ticks(T.timeoutSeconds, dt); } ev.push({ kind: 'razeUltTimeout' }); }
  if (p.rzFireAt !== undefined && tick - p.rzFireAt >= ticks(T.fireSeconds + T.afterFireSeconds, dt)) { delete p.rzFireAt; delete p.rzEquipAt; }
  // --- rocket ---
  const r = p.rzRocket;
  if (r && tick > r.born) {
    const d = rocketSpeed(r.age + dt * .5) * dt, hit = ray(r.position, r.direction, d), bot = hurt.hitBot?.(r.position, r.direction, hit ? hit.t : d), t = bot ?? hit?.t;
    const k = t ?? d, next = { ...r, age: r.age + dt, position: { x: r.position.x + r.direction.x * k, y: r.position.y + r.direction.y * k, z: r.position.z + r.direction.z * k } };
    if (t !== undefined && t !== null || next.age >= T.rocketLife) {
      const at = next.position, from = { x: at.x - r.direction.x * .05, y: at.y - r.direction.y * .05, z: at.z - r.direction.z * .05 };
      const clear = to => { const v = { x: to.x - from.x, y: to.y - from.y, z: to.z - from.z }, L = len(v); if (L < .1) return true; const h = ray(from, unit(v), L); return !h || h.t >= L - .05; };
      hurt(from, d => d > T.rocketRadius ? 0 : T.rocketMax + (T.rocketMin - T.rocketMax) * clamp((d - T.rocketInner) / (T.rocketRadius - T.rocketInner), 0, 1), clear);
      p.rzRocket = null; p.rzRocketBoom = { ...at, tick }; ev.push({ kind: 'razeRocketBoom', position: at });
    } else p.rzRocket = next;
  }
  return ev;
}
export const razeActorDistance = (point, actor) => toCapsule(point, { x: actor.position.x + (actor.offset?.x || 0), y: actor.position.y + (actor.offset?.y || 0), z: actor.position.z + (actor.offset?.z || 0) }, T.capsuleHalf);

export function razeSnapshot(p, tick, dt) {
  const at = v => v === undefined ? null : v * dt;
  return { charges: p.rzCharges ?? T.charges, satchel: p.rzSat ? { ...p.rzSat } : null, booms: (p.rzBooms ?? []).map(b => ({ ...b })), rocket: p.rzRocket ? { ...p.rzRocket, position: { ...p.rzRocket.position } } : null,
    rocketBoom: p.rzRocketBoom ? { ...p.rzRocketBoom } : null, ultSeconds: p.rzUntil === undefined ? 0 : Math.max(0, (p.rzUntil - tick) * dt), launcher: launcherOut(p), ultUsed: p.rzRun?.ultUsed ? 1 : 0,
    run: p.rzRun ? { wall: p.rzRun.wall, n: p.rzRun.n, t: (tick - p.rzRun.at) * dt, done: p.rzRun.doneAt !== undefined, saved: p.rzRun.saved ?? 0, damage: p.rzRun.damage ?? null } : null,
    arms: { throwAt: at(p.rzThrowAt), equipAt: at(p.rzEquipAt), quick: p.rzQuick ? 1 : 0, fireAt: at(p.rzFireAt), awayUntil: at(p.rzAwayAt) } };
}

// --- "Play as Raze" recording card (rules.razeRecord = {starts:[{wall,x,z}], target:{x,z}}) ---
// A run = one attempt from behind a wall, ended by the rocket's explosion (saved) or by R / the 10 s timer (thrown away).
// Samples every 2nd sim tick (64 a second): [x, y, z, yaw, pitch, crouch, air]. Events carry their time in the run.
const ROW = 7, MAX_SECONDS = 30;
export function razeRecordBegin(p, cfg, tick, rec, n, saved) {
  const start = cfg.starts[n % cfg.starts.length];
  p.position = { x: start.x, y: 0, z: start.z }; p.velocity = { x: 0, y: 0, z: 0 }; p.verticalVelocity = 0; p.grounded = false; p.airSpeedCap = 0;
  // Faces the player spot, like she would when she starts (yaw 0 looks toward -z).
  p.yaw = Math.atan2(-(cfg.target.x - start.x), -(cfg.target.z - start.z)); p.pitch = 0; p.recoilYaw = 0; p.recoilPitch = 0; p.health = 100;
  for (const k of ['rzBack', 'jumpY0', 'jumpY1', 'rzUntil', 'rzEquipAt', 'rzFireAt', 'rzAwayAt', 'rzThrowAt', 'rzBoomAt']) delete p[k];
  p.rzSat = null; p.rzRocket = null; p.rzMods = []; p.rzCharges = T.charges;
  p.rzRun = { wall: start.wall, n, at: tick, saved };
  rec.f = []; rec.events = [];
}
export function stepRazeRecord(p, cfg, tick, dt, rec, { reset = false, events = [] } = {}) {
  const out = [];
  let run = p.rzRun;
  if (!run) { razeRecordBegin(p, cfg, tick, rec, 0, 0); return out; }
  if (reset) { razeRecordBegin(p, cfg, tick, rec, run.n, run.saved); return out; }
  const t = (tick - run.at) * dt;
  if (run.doneAt === undefined) {
    if ((tick - run.at) % 2 === 0 && t <= MAX_SECONDS) rec.f.push(...[p.position.x, p.position.y, p.position.z, p.yaw, p.pitch, p.crouchAmount ?? 0].map(v => Math.round(v * 1e3) / 1e3), p.grounded ? 0 : 1);
    for (const e of events) if (/^raze(Satchel|Ult|Rocket)/.test(e.kind)) rec.events.push({ t: Math.round(t * 1e4) / 1e4, ...e, tick: undefined });
    const boom = events.find(e => e.kind === 'razeRocketBoom'), over = events.some(e => e.kind === 'razeUltTimeout') || t > MAX_SECONDS;
    if (boom) {
      const d = toCapsule(boom.position, { x: cfg.target.x, y: 0, z: cfg.target.z }, T.capsuleHalf);
      const damage = d > T.rocketRadius ? 0 : Math.round(T.rocketMax + (T.rocketMin - T.rocketMax) * clamp((d - T.rocketInner) / (T.rocketRadius - T.rocketInner), 0, 1));
      p.rzRun = { ...run, doneAt: tick, saved: run.saved + 1, damage };
      out.push({ kind: 'razeRun', run: { v: 1, hz: 64, row: ROW, wall: run.wall, seconds: Math.round(t * 1e3) / 1e3, damage, f: rec.f, events: rec.events } });
    } else if (over) p.rzRun = { ...run, doneAt: tick, damage: null };
  } else if ((tick - run.doneAt) * dt >= 1.5) razeRecordBegin(p, cfg, tick, rec, run.n + 1, run.saved);
  return out;
}

// Iso (game name "Sequoia") Double Tap (E), 28 Nov 2026. Values traced from Characters/Sequoia/S0/Ability_E in the
// installed archive (exports/auto/iso-e-*, see handoffskins.md "Iso Double Tap"):
//   UIData_Sequoia_E            "INSTANTLY channel Focus. Gain a shield that blocks one instance of damage."
//   Buff_Sequoia_E_WreckingBall Focus lasts 12 s (also ReloadTimeModifier x0.75; not applied here, see handoff)
//   GameObject_Sequoia_E_Orb OwnerDestroyedOrb -> OnOwnerOrbDestroyed: shield refreshed AND the 12 s buff applied again
//     (stack limit 1), so Focus goes back to 12 s on every orb you shoot.
//   Buff_Sequoia_E_Invulnerability  tag DamageInstanceProtection, stack limit 1 (one hit blocked, no stacking)
//   GameObject_Sequoia_E_Orb    InitialLifeSpan 3 s, hit sphere radius 45 cm, 1 HP (one bullet pops it)
//   Ability_Sequoia_E_WreckingBall state machine (BuildStateMachine): CheckResources -> Equip -> ConsumeResources ->
//     CastCommitDelay (TimedState 1.0 s, PreventUnequip; on enter: AttachOrRefreshShield + ApplyWreckingBallBuff, FXC
//     CastCommit plays FP_Sequoia_S0_E_Cast(_Cosmetic)_Montage 1.1 s) -> Unequip (Instant) -> back to the gun.
//     So the shield and Focus start on the press, and your hands are on the ability (no gun) for 1.0 s.
//   Orb placement, decompiled from the Blueprint bytecode (OrbFindSpawnLocation / OrbGenerateUnitVectors /
//     OrbGetOffset / OrbWrapAngle / OrbTraceForMaxDistance / OrbTraceForLineOfSight):
//     victim point = enemy capsule centre + TraceOffset 75 cm (trainer capsule half height .98 m -> 1.73 m above feet);
//     3 directions: the UP vector rotated around the axis (enemy - Iso, flattened) by ((k*60 + start) % 180) - 90 deg
//     (RotateAngleAxis(InVect (0,0,1), angle, axis)), start = offset + RandInt(1,3)*15, offset = 60 with p .6 else
//     0 / 120 (50/50) -> a fan above the enemy facing you: straight up (+-15 deg) or 60 deg to either side of up,
//     tried in that order; each goes as far as a wall / ceiling or 275 cm, minus Orb Size 30 cm,
//     kept if that is >= 100 cm; the first one you can see from your eyes wins, a blocked one is retried 30 cm
//     closer (queued at the end) while still >= 100 cm; none -> the victim point itself.
// Charges: 1, back after 2 kills (VALORANT's signature recharge; not found in the files).
export const isoTuning = Object.freeze({
  focusSeconds: 12, castSeconds: 1, orbSeconds: 3, orbHitRadius: .45, orbSize: .30,
  orbMinMeters: 1, orbMaxMeters: 2.75, victimHeight: .98 + .75,
  angleRange: 120, extraAngles: 2, angleInterval: 15, centerProbability: .6,
  charges: 1, killsToRecharge: 2,
});

export const isoFields = ['isoCharges', 'isoKills', 'isoFocusAt', 'isoFocusUntil', 'isoShield', 'isoShieldAt', 'isoBreakAt', 'isoOrbs', 'isoOrbN', 'isoCastUntil'];

const ticks = (s, dt) => Math.max(1, Math.ceil(s / dt));
const focused = (p, tick) => (p.isoFocusUntil ?? -1) > tick;
export const isoFocused = focused;
// CastCommitDelay: the ability is in your hands for 1.0 s (no fire / reload / switch / melee).
export const isoHandsBusy = (p, tick) => (p.isoCastUntil ?? -1) > tick;

// Deterministic 0..1 from integers (the sim replays and restores checkpoints, so no Math.random).
function hash(a, b, c) { let h = (a * 374761393 + b * 668265263 + c * 2147483647) | 0; h = Math.imul(h ^ (h >>> 13), 1274126177); return ((h ^ (h >>> 16)) >>> 0) / 4294967296; }

// One tick, before movement. activate: E pressed this tick.
export function stepIso(p, tick, dt, { activate = false } = {}) {
  const events = [];
  p.isoCharges ??= isoTuning.charges;
  p.isoKills ??= 0;
  const orbs = p.isoOrbs ?? [];
  if (orbs.length) {
    const keep = [];
    for (const o of orbs) if (o.until > tick) keep.push(o); else events.push({ kind: 'isoOrbTimeout', orbId: o.id, position: { x: o.x, y: o.y, z: o.z } });
    p.isoOrbs = keep;
  }
  if (p.isoFocusUntil !== undefined && p.isoFocusUntil === tick) {
    events.push({ kind: 'isoFocusEnd' });
    if (p.isoShield === 1) { p.isoShield = 0; events.push({ kind: 'isoShieldTimeout' }); }
  }
  if (activate && (p.health ?? 100) > 0 && !focused(p, tick) && !isoHandsBusy(p, tick) && p.isoCharges > 0) {
    p.isoCharges -= 1;
    p.isoFocusAt = tick; p.isoCastUntil = tick + ticks(isoTuning.castSeconds, dt); p.isoFocusUntil = tick + ticks(isoTuning.focusSeconds, dt);
    p.isoShield = 1; p.isoShieldAt = tick;
    events.push({ kind: 'isoFocusStart' }, { kind: 'isoShieldForm' });
  }
  return events;
}

// A bot shot at the player. Returns true when the shield takes this damage instance (it breaks).
export function isoAbsorb(p, tick, damage) {
  if (!(damage > 0) || p.isoShield !== 1) return false;
  p.isoShield = 0; p.isoBreakAt = tick;
  return true;
}

// After the tick's shots and kills: pop orbs that a shot ray went through, then spawn orbs for kills during Focus,
// and count kills toward the next charge. eye = player view point, sight(from, to) = clear line through the map.
export function isoAfterTick(p, tick, dt, events, actors, { eye, sight = () => true, ray = () => null } = {}) {
  const out = [];
  const orbs = p.isoOrbs ?? [];
  if (orbs.length) for (const e of events) {
    if (e.kind !== 'shot' || !e.origin || !e.direction) continue;
    const o = e.origin, d = e.direction, dl = Math.hypot(d.x, d.y, d.z) || 1;
    const dx = d.x / dl, dy = d.y / dl, dz = d.z / dl;
    // A wall the bullet hit first stops it; a bot doesn't (orbs float beside bodies).
    let stop = Infinity;
    if (e.hitPoint && e.hitActorId == null) stop = Math.hypot(e.hitPoint.x - o.x, e.hitPoint.y - o.y, e.hitPoint.z - o.z) + .05;
    let best = null, bestT = stop;
    for (const orb of p.isoOrbs) {
      const ox = orb.x - o.x, oy = orb.y - o.y, oz = orb.z - o.z, t = ox * dx + oy * dy + oz * dz;
      if (t < 0) continue;
      const px = ox - dx * t, py = oy - dy * t, pz = oz - dz * t;
      if (px * px + py * py + pz * pz > isoTuning.orbHitRadius ** 2) continue;
      if (t < bestT) { bestT = t; best = orb; }
    }
    if (!best) continue;
    // iso-orb-hitrate-v1: a bullet that pops your orb and hits no bot is not a miss: stats leave it out of the hit rate.
    if (e.hitActorId == null) e.isoOrb = 1;
    p.isoOrbs = p.isoOrbs.filter(x => x !== best);
    const refresh = p.isoShield === 1;
    p.isoShield = 1; p.isoShieldAt = tick;
    // iso-orb-focus-v1: OnOwnerOrbDestroyed -> AttachOrRefreshShield + ApplyWreckingBallBuff: back to the full 12 s
    // (also restarts Focus when the orb outlived it; a kill alone or an orb timeout doesn't refresh).
    p.isoFocusUntil = tick + ticks(isoTuning.focusSeconds, dt);
    out.push({ kind: 'isoFocusRefresh' }, { kind: 'isoOrbPop', orbId: best.id, position: { x: best.x, y: best.y, z: best.z } }, { kind: refresh ? 'isoShieldRefresh' : 'isoShieldForm', fromOrb: 1 });
    if (!p.isoOrbs.length) break;
  }
  for (const e of events) {
    if (e.kind !== 'kill') continue;
    if (p.isoCharges < isoTuning.charges) {
      p.isoKills = (p.isoKills ?? 0) + 1;
      if (p.isoKills >= isoTuning.killsToRecharge) { p.isoKills = 0; p.isoCharges = isoTuning.charges; out.push({ kind: 'isoRecharge' }); }
    }
    if (!focused(p, tick)) continue;
    const actor = actors.find(a => a.id === e.actorId);
    if (!actor) continue;
    const orb = spawnOrb(p, tick, dt, actor, eye, sight, ray);
    out.push({ kind: 'isoOrbSpawn', orbId: orb.id, position: { x: orb.x, y: orb.y, z: orb.z } });
  }
  return out;
}

// ray(from, dirX, dirY, dirZ, length) -> distance to the first map hit, or null.
function spawnOrb(p, tick, dt, actor, eye, sight, ray) {
  const T = isoTuning, pos = actor.position ?? { x: 0, y: 0, z: 0 }, off = actor.offset ?? { x: 0, y: 0, z: 0 };
  const victim = { x: pos.x + off.x, y: pos.y + off.y + T.victimHeight, z: pos.z + off.z };
  p.isoOrbN = (p.isoOrbN ?? 0) + 1;
  const id = p.isoOrbN, rnd = k => hash(tick, id, k);
  // OrbGetOffset + OrbGenerateUnitVectors
  const offset = rnd(1) <= T.centerProbability ? T.angleRange / 2 : rnd(2) <= .5 ? 0 : T.angleRange;
  const steps = Math.floor((180 - T.angleRange) / T.angleInterval) - 1;          // RandomIntegerInRange(1, 3)
  const start = offset + (1 + Math.min(steps - 1, Math.floor(rnd(3) * steps))) * T.angleInterval;
  const inc = Math.floor(T.angleRange / T.extraAngles);
  let fx = victim.x - (eye?.x ?? victim.x), fz = victim.z - (eye?.z ?? victim.z - 1); const fl = Math.hypot(fx, fz) || 1; fx /= fl; fz /= fl;
  const spots = [];
  for (let k = 0; k <= T.extraAngles; k++) {
    // Up (0,1,0) rotated around the horizontal axis f: cos * up + sin * (f x up); f x up = (-fz, 0, fx).
    const deg = ((k * inc + start) % 180) - 90, a = deg * Math.PI / 180, c = Math.cos(a), s = Math.sin(a);
    const dx = -fz * s, dy = c, dz = fx * s;
    // OrbTraceForMaxDistance: to a wall / ceiling or 275 cm, minus the orb size; keep if still >= 100 cm.
    const hit = ray(victim, dx, dy, dz, T.orbMaxMeters), d = (hit ?? T.orbMaxMeters) - T.orbSize;
    if (d >= T.orbMinMeters) spots.push({ x: dx * d, y: dy * d, z: dz * d });
  }
  // OrbFindSpawnLocation + OrbTraceForLineOfSight: first spot you can see; blocked ones come back 30 cm closer.
  let spot = null;
  for (let i = 0; i < spots.length && i < 64; i++) {
    const o = spots[i], at = { x: victim.x + o.x, y: victim.y + o.y, z: victim.z + o.z };
    if (!eye || sight(eye, at)) { spot = at; break; }
    const len = Math.hypot(o.x, o.y, o.z);
    if (len - T.orbSize >= T.orbMinMeters) { const k = (len - T.orbSize) / len; spots.push({ x: o.x * k, y: o.y * k, z: o.z * k }); }
  }
  spot ??= victim;
  const orb = { id, x: spot.x, y: spot.y, z: spot.z, until: tick + ticks(T.orbSeconds, dt) };
  p.isoOrbs = [...(p.isoOrbs ?? []), orb];
  return orb;
}

export function isoSnapshot(p, tick, dt) {
  return {
    charges: p.isoCharges ?? isoTuning.charges, kills: p.isoKills ?? 0, killsToRecharge: isoTuning.killsToRecharge,
    focusSeconds: focused(p, tick) ? (p.isoFocusUntil - tick) * dt : 0,
    shield: p.isoShield === 1,
    orbs: (p.isoOrbs ?? []).filter(o => o.until > tick).map(o => ({ id: o.id, x: o.x, y: o.y, z: o.z, seconds: (o.until - tick) * dt })),
    // seconds (tick * dt) of the last shield form / break, for VFX flashes
    shieldAt: p.isoShieldAt === undefined ? null : p.isoShieldAt * dt,
    breakAt: p.isoBreakAt === undefined ? null : p.isoBreakAt * dt,
    focusAt: p.isoFocusAt === undefined ? null : p.isoFocusAt * dt,
    castSeconds: Math.max(0, ((p.isoCastUntil ?? 0) - tick) * dt),
    // first-person cast clip start (seconds, tick * dt), read by the viewmodel (iso-arms-v1)
    arms: { castAt: p.isoFocusAt === undefined ? null : p.isoFocusAt * dt },
  };
}

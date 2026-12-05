// Reyna Devour/Dismiss values traced from Characters/Vampire/S0 in the installed archive.
export const reynaTuning = Object.freeze({
  orbSeconds: 3, orbSearchMeters: 60,
  // Orb spawn height above the killed bot's feet: about body centre (estimate; was .25 m, at the bot's ankles).
  orbHeightMeters: 1,
  devourCharges: 2, devourHeal: 100, devourSeconds: 3,
  losGraceSeconds: .6, overhealMax: 50, overhealSustainSeconds: 10,
  overhealDecayPerSecond: 25, dismissSeconds: 1.5, dismissRecoverySeconds: .6,
  empressSeconds: 30, empressCastSeconds: 1, empressAutoHeal: 50,
  empressAutoHealSeconds: 2,
  // reyna-dismiss-reequip-v1: Dismiss's UnequipState uses EEquipSpeed::Fast. The gun's EquipFast montage is
  // .9803921 s vs 1.65 s for the normal Equip (FP_Core_AK_S0_EquipFast/Equip_Montage), so the fast draw takes
  // that share of the weapon's normal ready time (estimate: the ready time itself is not in the data).
  fastEquipRatio: .9803921 / 1.65,
  // reyna-dismiss-release-v1: Ability_Vampire_E_Escape ubergraph adds the E-again input response (-> UnequipDelay)
  // to both Dismiss buff states with 0.5 s: an early release is only taken after 0.5 s in Dismiss.
  dismissReleaseAfterSeconds: .5,
  // reyna-dismiss-reequip-v4: fire is allowed the moment the gun shows again: the first-person hand clip
  // FP_Vampire_S0_E_Escape_End (.65041 s) + its .15 s fade-out (DXHU7cEs __aimReynaClip hides the gun until then),
  // counted from the end of Dismiss; the hands are already free after dismissRecoverySeconds (.6), so .20041 s more.
  gunBackSeconds: .65041 + .15 - .6,
});

export const reynaFields = [
  'reOrbs','reCharges','reHeal','reHealLostAt','reOverheal','reOverhealUntil',
  'reDismissAt','reDismissUntil','reRecoveryUntil','reEmpressUntil',
  'reEmpressCastUntil','reAutoHealUntil','reAutoHealLeft','reDevourAt','reEmpressAt',
  'reEquipPending','reEquipFastAt',
];

const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));
const ticks = (s, dt) => Math.max(1, Math.ceil(s / dt));
const alive = (p, tick) => (p.health ?? 100) > 0 && tick >= (p.reEmpressCastUntil ?? 0);

export function reynaOnKill(p, actor, tick, dt) {
  if (!actor) return;
  const pos = actor.position ?? { x: 0, y: 0, z: 0 };
  const off = actor.offset ?? { x: 0, y: 0, z: 0 };
  const orb = { id: actor.id, x: pos.x + off.x, y: pos.y + off.y + reynaTuning.orbHeightMeters,
    z: pos.z + off.z, until: tick + ticks(reynaTuning.orbSeconds, dt) };
  p.reOrbs = [...(p.reOrbs ?? []).filter(o => o.until > tick && o.id !== orb.id), orb];
  if ((p.reEmpressUntil ?? 0) > tick) {
    p.reEmpressUntil = tick + ticks(reynaTuning.empressSeconds, dt);
    p.reAutoHealUntil = tick + ticks(reynaTuning.empressAutoHealSeconds, dt);
    const firstTick = reynaTuning.empressAutoHeal / reynaTuning.empressAutoHealSeconds * dt;
    addHealing(p, firstTick);
    p.reAutoHealLeft = reynaTuning.empressAutoHeal - firstTick;
  }
  return orb;
}

function nearestOrb(p, tick, eye, sight) {
  let found = null, closest = reynaTuning.orbSearchMeters ** 2;
  for (const orb of p.reOrbs ?? []) {
    if (orb.until <= tick) continue;
    const dx = orb.x - eye.x, dy = orb.y - eye.y, dz = orb.z - eye.z;
    const d2 = dx * dx + dy * dy + dz * dz;
    if (d2 <= closest && sight(eye, orb)) { closest = d2; found = orb; }
  }
  return found;
}

// reyna-overheal-v2: overheal is health above 100 (up to 150), as in VALORANT, so damage takes it first
// (the game's damage code lowers player.health with no 100 cap).
const MAX_HP = 100 + reynaTuning.overhealMax;
function addHealing(p, amount) {
  if (!(amount > 0)) return;
  const hp = Math.max(0, p.health ?? 100);
  p.health = Math.min(MAX_HP, hp + amount);
  p.reOverheal = Math.max(0, p.health - 100);
}

export function reynaDamage(p, damage, tick, dt) {
  if (!(damage > 0)) return;
  p.reOverheal = Math.max(0, (p.health ?? 100) - 100);
  // Damage interrupts the overheal source, as configured on the manager.
  if ((p.reOverheal ?? 0) > 0) p.reOverhealUntil = tick + ticks(reynaTuning.overhealSustainSeconds, dt);
}

// reyna-dismiss-reequip-v3: the fast redraw after Dismiss has its own timer (reEquipFastAt) and only blocks firing;
// equipTick is left alone, so the viewmodel shows no draw clip and plays no equip sound (look as before, user request).
export function reynaFastEquip(p) { return false; }

export function reynaProtected(p, tick) { return (p.reDismissUntil ?? 0) > tick; }
export function reynaHandsBusy(p, tick) { return reynaProtected(p, tick) || (p.reRecoveryUntil ?? 0) > tick || (p.reEmpressCastUntil ?? 0) > tick; }

// Source ForceModule curve: MaxSpeed 2 at t=0/.6, 1 at t=1; acceleration 2.25 at 0/.6, 1 at 1.
function curve(a, b, u, outTangent, inTangent, span) {
  const u2 = u * u, u3 = u2 * u;
  return (2*u3-3*u2+1)*a + (u3-2*u2+u)*outTangent*span + (-2*u3+3*u2)*b + (u3-u2)*inTangent*span;
}
export function reynaMovement(p, tick, dt) {
  if (!reynaProtected(p, tick)) return { speed: 1, acceleration: 1 };
  const u = clamp((tick - (p.reDismissAt ?? tick)) * dt / reynaTuning.dismissSeconds, 0, 1);
  if (u <= .6) return { speed: 2, acceleration: 2.25 };
  const v = (u - .6) / .4;
  return { speed: clamp(curve(2, 1, v, -.12323897, -2.9888504, .4), 1, 2),
    acceleration: clamp(curve(2.25, 1, v, -1.25, -4.533293, .4), 1, 2.25) };
}

export function stepReyna(p, tick, dt, { devour = false, dismiss = false, empress = false, eye, sight = () => true } = {}) {
  const events = [];
  p.reOrbs = (p.reOrbs ?? []).filter(o => o.until > tick);
  p.reCharges ??= reynaTuning.devourCharges;
  const wasDismissed = p.reDismissUntil !== undefined && p.reDismissUntil <= tick && p.reDismissUntil > tick - 1;
  if (wasDismissed) { p.reRecoveryUntil = tick + ticks(reynaTuning.dismissRecoverySeconds, dt); p.reEquipPending = 1; events.push({ kind: 'dismissEnd' }); }
  // reyna-dismiss-reequip-v1: hands free after Dismiss (+ UnequipDelay) -> the gun is drawn again (fast equip), no instant shot.
  if (p.reEquipPending && !reynaHandsBusy(p, tick)) {
    delete p.reEquipPending; p.reEquipFastAt = tick; events.push({ kind: 'reynaReequip' });
  }
  // Empress (X) removed on request, 26 Nov 2026: the `empress` input is ignored.
  if (dismiss && reynaProtected(p, tick) && (tick - (p.reDismissAt ?? tick)) * dt >= reynaTuning.dismissReleaseAfterSeconds) {
    p.reDismissUntil = tick;
    p.reRecoveryUntil = tick + ticks(reynaTuning.dismissRecoverySeconds, dt);
    p.reEquipPending = 1;
    events.push({ kind: 'dismissEnd', early: true });
  } else if (dismiss && alive(p, tick) && !reynaHandsBusy(p, tick)) {
    const orb = nearestOrb(p, tick, eye, sight);
    if (orb) {
      p.reOrbs = p.reOrbs.filter(o => o !== orb);
      delete p.reHeal; delete p.reHealLostAt;
      p.reDismissAt = tick;
      p.reDismissUntil = tick + ticks(reynaTuning.dismissSeconds, dt);
      events.push({ kind: 'dismissStart', orbId: orb.id });
    }
  }
  if (devour && alive(p, tick) && !reynaHandsBusy(p, tick) && p.reCharges > 0) {
    const orb = nearestOrb(p, tick, eye, sight);
    if (orb) {
      p.reOrbs = p.reOrbs.filter(o => o !== orb);
      p.reCharges--;
      p.reDevourAt = tick;
      p.reHeal = { x: orb.x, y: orb.y, z: orb.z, until: tick + ticks(reynaTuning.devourSeconds, dt) };
      delete p.reHealLostAt;
      events.push({ kind: 'devourStart', orbId: orb.id });
    }
  }
  if (p.reHeal) {
    if (tick >= p.reHeal.until || reynaProtected(p, tick)) {
      delete p.reHeal; delete p.reHealLostAt; events.push({ kind: 'devourEnd' });
    } else if (!sight(eye, p.reHeal)) {
      p.reHealLostAt ??= tick;
      if ((tick - p.reHealLostAt) * dt >= reynaTuning.losGraceSeconds) {
        delete p.reHeal; delete p.reHealLostAt; events.push({ kind: 'devourEnd', reason: 'lineOfSight' });
      }
    } else {
      delete p.reHealLostAt;
      addHealing(p, reynaTuning.devourHeal / reynaTuning.devourSeconds * dt);
      if ((p.reOverheal ?? 0) > 0) p.reOverhealUntil = tick + ticks(reynaTuning.overhealSustainSeconds, dt);
    }
  }
  if ((p.reAutoHealUntil ?? 0) > tick && (p.reAutoHealLeft ?? 0) > 0) {
    const amount = Math.min(p.reAutoHealLeft, reynaTuning.empressAutoHeal / reynaTuning.empressAutoHealSeconds * dt);
    addHealing(p, amount); p.reAutoHealLeft -= amount;
    p.reOverhealUntil = tick + ticks(reynaTuning.overhealSustainSeconds, dt);
  }
  if ((p.health ?? 100) > 100 && tick > (p.reOverhealUntil ?? tick)) {
    p.health = Math.max(100, p.health - reynaTuning.overhealDecayPerSecond * dt);
  }
  p.reOverheal = Math.max(0, (p.health ?? 100) - 100);
  return events;
}

export function reynaSnapshot(p, tick, dt) {
  return { charges: p.reCharges ?? reynaTuning.devourCharges,
    orbs: (p.reOrbs ?? []).filter(o => o.until > tick).map(o => ({ ...o, seconds: (o.until - tick) * dt })),
    devour: p.reHeal ? { ...p.reHeal, seconds: Math.max(0, (p.reHeal.until - tick) * dt) } : null,
    dismiss: reynaProtected(p, tick) ? { seconds: (p.reDismissUntil - tick) * dt, invisible: (p.reEmpressUntil ?? 0) > tick } : null,
    // Dismiss is held in hand (1.5 s, PreventUnequip) plus UnequipDelay .6 s: no ADS (same window as firing).
    handsBusy: reynaHandsBusy(p, tick),
    // reyna-dismiss-reequip-v1: viewmodel plays the gun's equip clip this much faster (EquipFast).
    equipRate: reynaFastEquip(p) ? 1 / reynaTuning.fastEquipRatio : 1,
    recoverySeconds: Math.max(0, ((p.reRecoveryUntil ?? 0) - tick) * dt),
    health: p.health ?? 100, overheal: Math.max(0, (p.health ?? 100) - 100),
    empressSeconds: Math.max(0, ((p.reEmpressUntil ?? 0) - tick) * dt),
    // reyna-arms-v1: start times in seconds (tick * dt) for the first-person ability clips (DXHU7cEs __aimReynaClip).
    arms: { devourAt: p.reDevourAt === undefined ? null : p.reDevourAt * dt,
      dismissAt: p.reDismissAt === undefined ? null : p.reDismissAt * dt,
      dismissUntil: p.reDismissUntil === undefined ? null : p.reDismissUntil * dt,
      invisible: p.reDismissAt !== undefined && (p.reEmpressUntil ?? 0) > p.reDismissAt,
      empressAt: p.reEmpressAt === undefined ? null : p.reEmpressAt * dt } };
}

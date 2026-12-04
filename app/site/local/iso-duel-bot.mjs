// ISO ULT duel bot (28 Nov 2026 iso-duel-v1; 29 Nov iso-duel-bot-v2 "make him unexpected"): the brain of the bot in the
// Kill Contract arena (replay behavior live:3, called from BiMsX6Xn.js aimReplayUpdate). Arena facts from the game files
// (previews/iso/ult-bot-research.md): covers drop 4.3 s into the duel, the duel times out at 13 s, the covers can be
// walked through (Pawn ignored) but stop bullets and sight. The bot plays Iso and starts behind one of its two covers.
//
// One play per duel, weighted by rank (smarter plays more often at higher ranks), never the same play twice in a row:
//   hold   - waits in its pocket, holds the angle at the drop.
//   swing  - wide swing just before the drop, to the side AWAY from your crosshair, then stops to shoot.
//   jiggle - 2-4 short A-D taps at the drop, firing in the stops.
//   crouch - crouches in its pocket just before the drop and holds crouched.
//   delay  - holds still 0.4-0.9 s after the drop (looks like a hold), then wide-swings away from your crosshair.
//   swap   - starts at one cover, runs to the other one just before the drop.
//   center - waits between its two covers instead of behind one.
//   early  - walks out through its cover before the drop and waits somewhere open.
//   push   - leaves at 0.5-1.4 s and walks through the walls toward you, stopping ~3 m short, for a close fight.
// Duel (after the opening): stop + shoot 0.35-0.7 s <-> A-D 0.8-1.8 m (70% the other way). Each stop may be crouched
// (and may stand back up halfway); some A-D moves are crouch-walks (slower, shorter). A hit (health drop or its shield
// breaking) -> moves right away.
// Reaction: the shooter's reaction comes from the rank; while the bot stands still holding an angle it uses
// replay.reactScale .55 of it (tools/patch-iso-duel-bot-v2.cjs), so peeking into a held angle is punished faster.
// The bot only fires while (nearly) stopped: that is the existing shooter (BiMsX6Xn), like VALORANT's moving inaccuracy.
// Crouch = behavior.studioCrouch.amount (drives the crouch pose, the smaller hitbox, eye height and crouch accuracy).
// iso-record-v1: when the card carries your recorded runs (n.duel.runs, packed by tools/iso-ult/pack-runs.mjs from the
// "Play as Iso" record card), the bot plays one of them instead of a play: a run not used in the last few duels,
// mirrored left/right half the time, positions / crouch / jumps exactly as you moved (30 samples/s, smooth monotone
// cubic between samples). Shooting stays the rank's shooter. The duel brain takes over at the bot's first hit (health
// or shield) or when your run ends (where you won, died or the run was cut).
// All randomness comes from the actor's rng (replays and checkpoints stay deterministic); the last play is kept on the
// player state (me.isoDuelLast) so it is saved with checkpoints too.

const clamp = (v, a, b) => Math.max(a, Math.min(b, v));
export const ISO_DUEL_PLANS = ['hold', 'swing', 'jiggle', 'crouch', 'delay', 'swap', 'center', 'early', 'push'];
const BASE = { hold: 1, swing: 1.1, jiggle: .9, crouch: .8, delay: .8, swap: .8, center: .6, early: .9, push: .8 };
const SMART = new Set(['swing', 'delay', 'swap', 'early', 'push']);
const HOLD_REACT = .55;

// 0 (Iron) .. 1 (Radiant) from the rank's shooter reaction (app/enemy-rank.js: Iron .9-1.1 s ... Radiant .17-.23 s).
function skillOf(e, t) {
  const tpl = t && t.templateOf ? t.templateOf(e) : null;
  const sh = tpl && tpl.behaviors ? tpl.behaviors.find((b) => b && b.kind === 'shooter') : null;
  const r = sh && sh.reaction;
  return Array.isArray(r) ? clamp((1 - (r[0] + r[1]) / 2) / .8, 0, 1) : .5;
}
export function isoDuelWeights(skill) {
  const w = {};
  for (const p of ISO_DUEL_PLANS) w[p] = BASE[p] * (SMART.has(p) ? .6 + .8 * skill : 1.4 - .8 * skill);
  return w;
}

export function isoDuelInit(n, e) {
  Object.assign(e.behavior.replay, {
    hunt: 1, see: 0, seeAt: -1, vx: 0, vz: 0, dk: -1, plan: null, ph: 'init', phEnd: -1, dir: 1, fx: NaN, fz: NaN,
    hp: e.health ?? 0, sh: e.isoShield === 1 ? 1 : 0, jig: 0, at: -1, cr: 0, ca: 0, upAt: -1, po: 0, reactScale: 1, open: 0, next: null,
  });
}

// n: behavior (n.duel = arena config), e: actor, t: context (t.me = you, t.tick, t.target.canSee), i: dt,
// s: state, collide(n, x, z, out) + out: the game's mirror-bot collision (bounds / solids) and its output point.
export function isoDuelUpdate(n, e, t, i, s, collide, out) {
  const me = t.me, d = n.duel;
  if (!me || !me.position || !(i > 0) || !d) return;
  const tick = t.tick, p = e.position, P = me.position, rng = e.rng;
  // iso-duel-v2: the duel clock starts when this bot spawns (each wave is a new duel; CnrSARj_ uses the same start)
  const el = (tick - (e.bornTick | 0)) * i;
  const R = (a, b) => a + rng.next() * (b - a), T = (sec) => tick + Math.round(sec / i);
  if (s.ph === undefined) isoDuelInit(n, e);
  const covers = d.covers || [];

  if (s.ph === 'init') {
    // pick this duel's play (rank-weighted, not the last one) and its cover
    const w = isoDuelWeights(skillOf(e, t)), last = me.isoDuelLast;
    if (covers.length < 2) { w.swap = 0; w.center = 0; } // the pulled player's side has one cover
    let sum = 0; for (const k of ISO_DUEL_PLANS) if (k !== last) sum += w[k];
    let r = rng.next() * sum; s.plan = ISO_DUEL_PLANS.find((k) => k !== last && (r -= w[k]) < 0) || 'hold';
    if (ISO_DUEL_PLANS.includes(d.forcePlan)) s.plan = d.forcePlan; // tests: duel.forcePlan pins one play
    const runs = Array.isArray(d.runs) ? d.runs : null;
    if (runs && runs.length && !ISO_DUEL_PLANS.includes(d.forcePlan)) {
      // one of your recorded runs, not one of the last few (kept on the player state like the last play)
      const recent = Array.isArray(me.isoRunRecent) ? me.isoRunRecent : [], keep = Math.min(8, Math.floor(runs.length / 2));
      const free = []; for (let k = 0; k < runs.length; k++) if (!recent.includes(k)) free.push(k);
      const pick = free.length ? free[Math.floor(rng.next() * free.length)] : Math.floor(rng.next() * runs.length);
      me.isoRunRecent = [pick, ...recent].slice(0, keep);
      s.run = pick; s.mir = rng.next() < .5 ? -1 : 1; s.plan = 'run'; s.ph = 'run';
    }
    me.isoDuelLast = s.plan;
    s.dk = covers.length ? Math.floor(rng.next() * covers.length) : -1;
    s.dir = rng.next() < .5 ? -1 : 1;
    s.at = s.plan === 'early' ? R(1.2, 2.6) : s.plan === 'push' ? R(.5, 1.4) : s.plan === 'swap' ? d.dropAt - R(1.5, 1.9)
      : s.plan === 'crouch' ? d.dropAt - R(.2, .6) : s.plan === 'swing' ? d.dropAt - R(.05, .2) : -1;
    s.po = (rng.next() < .5 ? -1 : 1) * R(.5, 1.8);
    if (s.ph !== 'run') s.ph = 'pre';
  }
  if ((tick + (e.bornTick | 0)) % 4 === 0) {
    const see = t.target && t.target.canSee ? t.target.canSee({ x: p.x, y: p.y + 1.5, z: p.z }) : false;
    if (see) { s.see = 1; s.seeAt = tick; } else if (tick - (s.seeAt ?? -1e9) > Math.round(.3 / i)) s.see = 0;
  }
  const runSpeed = (n.runSpeed ?? 5.4) * (t.speedScale ?? 1), A = n.accel ?? 70;
  const crouchRatio = t.profile && t.profile.crouchSpeed > 0 && t.profile.runSpeed > 0 ? t.profile.crouchSpeed / t.profile.runSpeed : .5;
  const dx = P.x - p.x, dz = P.z - p.z, far = Math.hypot(dx, dz) || 1;
  const ux = dx / far, uz = dz / far, px = -uz, pz = ux; // toward you, and across your view
  let gx = p.x, gz = p.z, v = 0;

  // Hit (health went down or the shield broke): move now, the other way from the last move.
  const hp = e.health ?? 0, sh = e.isoShield === 1 ? 1 : 0, hit = hp < s.hp - .01 || sh < s.sh;
  s.hp = hp; s.sh = sh;

  if (s.ph === 'run') {
    const run = d.runs && d.runs[s.run], f = run && run.f, hz = (run && run.hz) || 30, N = f ? Math.floor(f.length / 6) : 0;
    const k = el * hz;
    if (!f || N < 2 || k >= N - 1 || hit) {
      // hand over to the duel brain: carry on from where the run left the bot
      s.ph = 'stop'; s.plan = 'hold'; s.open = 1; s.phEnd = tick; s.cr = s.ca > .5 ? 1 : 0; s.upAt = -1; s.dir = rng.next() < .5 ? -1 : 1;
      if (hit) { s.dir = -s.dir; s.next = null; }
    } else {
      const a = Math.floor(k), w = k - a;
      const at = (c) => { // monotone cubic (Fritsch-Carlson) through the samples of column c
        const y = (j) => f[Math.max(0, Math.min(N - 1, j)) * 6 + c];
        const y0 = y(a - 1), y1 = y(a), y2 = y(a + 1), y3 = y(a + 2), d0 = y1 - y0, d1 = y2 - y1, d2 = y3 - y2;
        const m1 = d0 * d1 <= 0 ? 0 : (d0 + d1) / 2, m2 = d1 * d2 <= 0 ? 0 : (d1 + d2) / 2;
        const t2 = w * w, t3 = t2 * w;
        return (2 * t3 - 3 * t2 + 1) * y1 + (t3 - 2 * t2 + w) * m1 + (-2 * t3 + 3 * t2) * y2 + (t3 - t2) * m2;
      };
      const nx = at(0) * s.mir, nz = at(2), ny = f[a * 6 + 1] + (f[(a + 1) * 6 + 1] - f[a * 6 + 1]) * w;
      s.vx = (nx - p.x) / i; s.vz = (nz - p.z) / i; s.vy = (ny - p.y) / i;
      p.x = nx; p.z = nz; p.y = ny;
      s.ca = clamp(f[a * 6 + 3] + (f[(a + 1) * 6 + 3] - f[a * 6 + 3]) * w, 0, 1); s.cr = s.ca > .5 ? 1 : 0;
      s.air = f[a * 6 + 5] || f[(a + 1) * 6 + 5] ? 1 : 0;
      e.behavior.studioCrouch = { born: e.bornTick, amount: s.ca, low: s.ca > .5, nextAt: -1, until: -1 };
      s.reactScale = Math.hypot(s.vx, s.vz) < .3 ? HOLD_REACT : 1;
      return;
    }
  }

  const inArena = (x, z, m) => { const cx = x - d.center.x, cz = z - d.center.z, cr = Math.hypot(cx, cz), lim = d.radius - m; return cr > lim ? { x: d.center.x + cx / cr * lim, z: d.center.z + cz / cr * lim } : { x, z }; };
  const goTo = (x, z) => { const q = inArena(x, z, 1); s.fx = q.x; s.fz = q.z; };
  const toSide = (len) => {
    // a point len m across your view on side s.dir, kept inside the arena
    let tx = p.x + px * s.dir * len, tz = p.z + pz * s.dir * len;
    const cx = tx - d.center.x, cz = tz - d.center.z, cr = Math.hypot(cx, cz), lim = d.radius - .6;
    if (cr > lim) { s.dir = -s.dir; tx = p.x + px * s.dir * len; tz = p.z + pz * s.dir * len; }
    s.fx = tx; s.fz = tz;
  };
  // Which side of the bot your crosshair is on (+1 = toward +px side). Facing 0 looks along -z; yaw turns toward -x.
  const aimSide = () => {
    const yaw = (me.yaw ?? 0) + (me.recoilYaw ?? 0), lx = -Math.sin(yaw), lz = -Math.cos(yaw);
    if (lx * -ux + lz * -uz < .7) return 0; // not looking toward the bot at all
    const across = lx * px + lz * pz; // how far your look leans to the bot's +side
    return Math.abs(across) < .01 ? 0 : Math.sign(across);
  };
  const awayFromAim = () => { const a = aimSide(); if (a !== 0) s.dir = -a; };
  const stop = (a, b, crouchChance) => {
    s.ph = 'stop'; s.phEnd = T(R(a, b)); s.upAt = -1;
    if (rng.next() < crouchChance) { s.cr = 1; if (rng.next() < .3) s.upAt = T(R(.15, .35)); } else s.cr = 0;
  };
  const move = (lenA, lenB) => {
    const crouchWalk = rng.next() < .18 + .12 * (s.plan === 'crouch' ? 1 : 0);
    s.cr = crouchWalk ? 1 : 0; s.upAt = -1;
    toSide(crouchWalk ? R(.5, 1.1) : R(lenA, lenB)); s.ph = 'move'; s.phEnd = T(crouchWalk ? 1 : .7);
  };
  const crouchStop = s.plan === 'crouch' ? .55 : .3;
  const atDrop = el >= d.dropAt;
  const pocket = covers[s.dk] || { x: p.x, z: p.z };

  // ---- before the drop -------------------------------------------------------------------------------------------
  if (s.ph === 'pre' || s.ph === 'go' || s.ph === 'wait') {
    if (s.ph === 'pre') {
      gx = pocket.x; gz = pocket.z; v = runSpeed;
      if (s.plan === 'crouch' && el >= s.at) s.cr = 1;
      if (s.plan === 'center' && covers.length > 1) { s.ph = 'go'; goTo((covers[0].x + covers[1].x) / 2, (covers[0].z + covers[1].z) / 2); }
      else if (s.plan === 'early' && el >= s.at) {
        // somewhere open in its half: off to a side and a bit toward you
        // (at least 1.5 m from both pockets, so it really is somewhere you aren't aiming)
        const c = covers.length > 1 ? { x: (covers[0].x + covers[1].x) / 2, z: (covers[0].z + covers[1].z) / 2 } : pocket;
        let gx0 = c.x, gz0 = c.z;
        for (let k = 0; k < 12; k++) {
          const fwd = R(0, 2.5), side = (rng.next() < .5 ? -1 : 1) * R(1, 5.5);
          gx0 = c.x + ux * fwd + px * side; gz0 = c.z + uz * fwd + pz * side;
          if (covers.every((q) => Math.hypot(q.x - gx0, q.z - gz0) >= 1.5)) break;
        }
        s.ph = 'go'; goTo(gx0, gz0);
      } else if (s.plan === 'swap' && el >= s.at && covers.length > 1) { s.dk = 1 - s.dk; s.ph = 'go'; goTo(covers[s.dk].x, covers[s.dk].z); }
      else if (s.plan === 'push' && el >= s.at) s.ph = 'go';
    }
    if (s.ph === 'go' || s.ph === 'wait') {
      if (s.plan === 'push') {
        // through the walls toward you, stopping ~3 m short, a little off your line
        goTo(P.x - ux * 3 + px * s.po, P.z - uz * 3 + pz * s.po);
        if (far <= 3.4 || (s.see && far <= 6)) { s.ph = 'wait'; s.fx = p.x; s.fz = p.z; }
        else s.ph = 'go';
      }
      gx = s.fx; gz = s.fz; v = s.ph === 'wait' ? 0 : runSpeed;
      if (s.ph === 'go' && Math.hypot(gx - p.x, gz - p.z) < .12) {
        s.ph = 'wait';
        if (s.plan === 'early' || s.plan === 'center') s.cr = rng.next() < .4 ? 1 : 0;
      }
    }
    if (s.plan === 'swing' && el >= s.at) atDropOpen(); // the swing starts a little before the drop
    else if (atDrop) atDropOpen();
    // pushed through to your side: it can see you before the drop, so it fights right away
    else if (s.plan === 'push' && s.ph === 'wait' && s.see) { s.open = 1; stop(.35, .7, .4); }
  } else if (s.ph === 'jig' || s.ph === 'move') {
    gx = s.fx === s.fx ? s.fx : p.x; gz = s.fz === s.fz ? s.fz : p.z; v = runSpeed;
    const arrived = Math.hypot(gx - p.x, gz - p.z) < .12 && Math.hypot(s.vx || 0, s.vz || 0) < .8;
    if (arrived || tick >= s.phEnd) {
      if (s.ph === 'jig' && s.jig > 0) { s.jig--; s.dir = -s.dir; toSide(R(.6, 1.1)); s.phEnd = T(R(.18, .32)); }
      else stop(.35, .7, s.cr ? .6 : crouchStop);
    }
  } else if (s.ph === 'stop') {
    v = 0;
    if (s.upAt >= 0 && tick >= s.upAt) { s.cr = 0; s.upAt = -1; } // stands back up mid-fight
    if (tick >= s.phEnd || hit) {
      if (s.next === 'swing') { s.next = null; awayFromAim(); toSide(R(2, 3)); s.cr = 0; s.ph = 'move'; s.phEnd = T(1); }
      else { s.dir = hit || rng.next() < .7 ? -s.dir : s.dir; move(.8, 1.8); }
      gx = s.fx; gz = s.fz; v = runSpeed;
    }
  }

  function atDropOpen() {
    if (s.open) return; s.open = 1;
    const plan = s.plan;
    if (plan === 'swing') { awayFromAim(); s.cr = 0; toSide(R(2.2, 3.2)); s.ph = 'move'; s.phEnd = T(1); }
    else if (plan === 'jiggle') { s.cr = 0; s.jig = 2 + Math.floor(rng.next() * 3); toSide(R(.5, .9)); s.ph = 'jig'; s.phEnd = T(.35); }
    else if (plan === 'delay') { s.cr = 0; s.ph = 'stop'; s.phEnd = T(R(.4, .9)); s.upAt = -1; s.next = 'swing'; }
    else if (plan === 'crouch') { s.cr = 1; s.ph = 'stop'; s.phEnd = T(R(.7, 1.5)); s.upAt = -1; }
    else if (plan === 'swap' && s.ph === 'go') { s.ph = 'move'; s.phEnd = T(1.2); } // still running across: a moving peek
    else if (plan === 'push' && s.ph === 'go') { s.ph = 'stop'; s.phEnd = T(R(.35, .7)); s.cr = rng.next() < .4 ? 1 : 0; s.upAt = -1; }
    else { const keep = s.cr; s.ph = 'stop'; s.phEnd = T(R(.6, 1.4)); s.upAt = -1; s.cr = keep || (rng.next() < .2 ? 1 : 0); }
    if (s.ph === 'move' || s.ph === 'jig') { gx = s.fx; gz = s.fz; v = runSpeed; } else v = 0;
  }
  if (hit && (s.ph === 'stop' || s.ph === 'wait' || s.ph === 'pre') && s.next !== 'swing') { s.open = 1; s.dir = -s.dir; move(1, 1.8); gx = s.fx; gz = s.fz; v = runSpeed; }
  else if (hit && s.next === 'swing') { s.next = null; s.open = 1; awayFromAim(); toSide(R(1.5, 2.5)); s.cr = 0; s.ph = 'move'; s.phEnd = T(.8); gx = s.fx; gz = s.fz; v = runSpeed; }

  // crouch: ramp the pose (~0.12 s), crouch-walk speed
  s.ca = s.ca + clamp((s.cr ? 1 : 0) - s.ca, -i / .12, i / .12);
  e.behavior.studioCrouch = { born: e.bornTick, amount: s.ca, low: s.ca > .5, nextAt: -1, until: -1 };
  if (s.ca > 0) v *= 1 - (1 - crouchRatio) * s.ca;

  // Steering (iso-duel-move-v1): the player's own VALORANT movement, measured in the game sim with a Vandal (game
  // values from BasePlayerCharacter CharMoveComp: accel 36.75 m/s2, friction 4.75, braking 30, rifle 5.4 m/s):
  // speeding up 0 -> 5.4 m/s in 0.44 s (fit: 24 - 3.2 v m/s2), stopping from 5.4 in 0.16 s (fit: 30 + 3 v m/s2),
  // counter-strafing a little faster. It used to be 70 m/s2 both ways (full speed in 0.08 s), so the AI bot started,
  // stopped and changed direction ~5x faster than any player could, and looked fast.
  const wx = gx - p.x, wz = gz - p.z, L = Math.hypot(wx, wz), cur = Math.hypot(s.vx || 0, s.vz || 0);
  const brakeAt = (v0) => { let d = 0, w = v0; while (w > .05) { const dv = Math.min(w, (30 + 3 * w) * .005); d += (w - dv / 2) * .005; w -= dv; } return d; };
  const want = v <= 0 || L < .03 ? 0 : L <= brakeAt(cur) + .03 ? 0 : v;
  const tvx = L > 1e-6 ? wx / L * want : 0, tvz = L > 1e-6 ? wz / L * want : 0;
  let vx = s.vx || 0, vz = s.vz || 0;
  {
    const along = cur > 1e-6 ? (vx * tvx + vz * tvz) / cur : 0; // target speed along the current direction
    const speedingUp = want > 0 && along >= cur - 1e-6;
    // speeding up / turning: drive toward the target velocity at the player's acceleration;
    // slowing / stopping / reversing: the player's braking (counter-strafe x1.25 when the target points back)
    const rate = speedingUp ? Math.max(4, 24 - 3.2 * cur) * (A / 70) : (30 + 3 * cur) * (want > 0 && along < 0 ? 1.25 : 1) * (A / 70);
    let ddx = tvx - vx, ddz = tvz - vz; const dl = Math.hypot(ddx, ddz), acc = rate * i;
    if (dl > acc) { ddx *= acc / dl; ddz *= acc / dl; }
    vx += ddx; vz += ddz;
  }
  if (want === 0 && Math.hypot(vx, vz) < .3) { vx = 0; vz = 0; }
  let nx = p.x + vx * i, nz = p.z + vz * i;
  // arena: a circle (Kill Contract floor, radius from the game's invisible wall)
  const cx = nx - d.center.x, cz = nz - d.center.z, cr = Math.hypot(cx, cz), lim = d.radius - .45;
  if (cr > lim) { nx = d.center.x + cx / cr * lim; nz = d.center.z + cz / cr * lim; }
  if (collide && out) { collide(n, nx, nz, out); nx = out.x; nz = out.z; }
  s.vx = (nx - p.x) / i; s.vz = (nz - p.z) / i;
  p.x = nx; p.z = nz; p.y = n.frames[1];
  s.air = 0; s.vy = 0;
  // holding an angle (standing still, not mid-move): faster reaction when you show up
  s.reactScale = Math.hypot(s.vx, s.vz) < .3 && (s.ph === 'stop' || s.ph === 'wait' || s.ph === 'pre') ? HOLD_REACT : 1;
}

export const isoDuelClamp = clamp;

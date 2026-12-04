// studio-hold-dot-v1/v2 (2 Dec 2026): the Studio's "Hold dot", like the centre hold in Counter Raze Ult.
// Until the crosshair stays on the dot for `ready` seconds nothing spawns and the drill's clock (spawns, waves,
// trades, Shows-up delays) waits; then the dot turns green and the drill goes on.
// rules.holdDot = { x, y, z, deg (dot radius in degrees), ready (seconds),
//   v2: keep (must stay on the dot through the random wait; leaving > grace restarts the hold),
//       lead (pairs-v1: seconds the dot is green before the clock goes on, so a linked bot comes exactly then),
//       wait [min,max] (random extra seconds after the hold, still red), every (dot comes back whenever no bot is
//       left, before the next bot / wave), green 'short' | 'bot' (until a bot appears) | 'always' (display only) }.
// Sim side only (no three.js here). Off = ticks the drill clock was held back, so the clock is (tick - off) * dt.
const num = (v, lo, hi, d) => (Number.isFinite(v) ? Math.max(lo, Math.min(hi, v)) : d);
const GRACE = 0.15;

export function holdDotInit(r, rng) {
  if (!r || !Number.isFinite(r.x) || !Number.isFinite(r.y) || !Number.isFinite(r.z)) return null;
  const w = Array.isArray(r.wait) ? r.wait : [0, 0], lo = num(w[0], 0, 10, 0), hi = Math.max(lo, num(w[1], 0, 10, lo));
  const s = {
    x: r.x, y: r.y, z: r.z, deg: num(r.deg, 0.3, 10, 1.5), ready: num(r.ready, 0, 5, 0.2),
    lead: num(r.lead, 0, 3, 0), keep: r.keep === true, waitMin: lo, waitMax: hi, every: r.every === true,
    green: r.green === 'bot' || r.green === 'short' ? r.green : 'always', rng: rng || null,
    wait: true, first: true, phase: 'hold', on: false, inside: 0, outside: 0, extra: 0, left: 0,
    base: 0, off: 0, freeTick: null, seenTick: null, rounds: 0,
  };
  s.extra = roll(s);
  return s;
}

function roll(s) {
  if (s.waitMax <= s.waitMin) return s.waitMin;
  const t = s.rng && typeof s.rng.range === 'function' ? s.rng.range(s.waitMin, s.waitMax) : s.rng && typeof s.rng.next === 'function' ? s.waitMin + s.rng.next() * (s.waitMax - s.waitMin) : s.waitMin;
  return t;
}

// Angle in degrees between the view and the dot (same maths as razeHold's offCentre).
function offDot(s, p, eye) {
  const dx = s.x - eye.x, dz = s.z - eye.z;
  const yaw = Math.atan2(-dx, -dz) - p.yaw, pitch = Math.atan2(s.y - eye.y, Math.hypot(dx, dz)) - p.pitch;
  return (Math.hypot(Math.atan2(Math.sin(yaw), Math.cos(yaw)), pitch) * 180) / Math.PI;
}

// A bot / dot that is in play (a hit dot waiting to move counts as gone).
const present = (actors) => Array.isArray(actors) && actors.some((a) => a.alive && !a.needsRelocate);

// Each sim tick, before spawns. Returns true while the drill still waits.
export function holdDotStep(s, p, eye, tick, dt, actors) {
  if (!s.wait) {
    const here = present(actors);
    if (here && s.seenTick === null) s.seenTick = tick;
    // "Every bot": once a bot was out and none is left, the dot comes back before the next one.
    if (!s.every || here || s.seenTick === null) return false;
    s.wait = true; s.first = false; s.phase = 'hold'; s.inside = 0; s.outside = 0; s.left = 0;
    s.base = tick - 1 - s.off; s.extra = roll(s); s.seenTick = null; s.freeTick = null;
  }
  s.on = offDot(s, p, eye) <= s.deg;
  s.inside = s.on ? s.inside + dt : 0;
  s.outside = s.on ? 0 : s.outside + dt;
  s.off = tick - s.base;
  // pairs-v1: green already, the drill clock waits `lead` more seconds; no need to stay on the dot.
  if (s.phase === 'lead') { s.left -= dt; if (s.left <= 1e-9) { s.wait = false; s.rounds++; } return s.wait; }
  if (s.phase === 'hold') {
    if (s.inside >= s.ready) { s.phase = 'extra'; s.left = s.extra; }
  } else if (s.keep && s.outside > GRACE) {
    s.phase = 'hold'; s.inside = 0; s.extra = roll(s);
  } else s.left -= dt;
  if (s.phase === 'extra' && s.left <= 1e-9) {
    s.freeTick = tick;
    if (s.lead > 0) { s.phase = 'lead'; s.left = s.lead; } else { s.wait = false; s.rounds++; }
  }
  return s.wait;
}

export const holdDotSnapshot = (s) => ({ x: s.x, y: s.y, z: s.z, deg: s.deg, wait: s.wait, go: !s.wait || s.phase === 'lead', phase: s.phase, on: s.on, keep: s.keep, green: s.green, freeTick: s.freeTick, seenTick: s.seenTick });

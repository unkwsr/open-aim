// Raze bot body: native third-person clips in two layers, like the game's montage slots (LowerBody / UpperBody / FullBody).
// The same sampler feeds the drawn body (CnrSARj_.js wo) and the hitboxes (pose-sampler.mjs), so they always agree.
// state (actor.razeAnim, plain, new object every tick): { l:[[clip,time,weight],...], u:[[clip,time],[clip,time],weightOfSecond], f:[time,weight]|null, p:pitch }
//  l  lower body mix, u  upper body from -> to, f  full-body jump fire, p  aim pitch (rad, up +)
import { LB, UB, SLOT_BONE, PARENTS, BIND_T, BIND_Q, clips } from './anim-clips.mjs';
const i16 = b => { const s = atob(b), u = Uint8Array.from(s, c => c.charCodeAt(0)); return new Int16Array(u.buffer); };
const cache = new Map();
function load(key) {
  let c = cache.get(key); if (c) return c;
  const r = clips[key], slots = r.layer === 'L' ? LB : r.layer === 'U' ? UB : SLOT_BONE.map((_, i) => i);
  const f = (b, k) => { const a = i16(b), o = new Float32Array(a.length); for (let i = 0; i < a.length; i++) o[i] = a[i] / k; return o; };
  c = { ...r, slots, t: f(r.t, 100), q: f(r.q, 32767), bt: f(r.base.t, 100), bq: f(r.base.q, 32767) }; cache.set(key, c); return c;
}
export const razeClipDuration = key => clips[key].duration;
const ST = new Float32Array(88 * 3), SQ = new Float32Array(88 * 4), AT = new Float32Array(88 * 3), AQ = new Float32Array(88 * 4), BT = new Float32Array(88 * 3), BQ = new Float32Array(88 * 4);
// One clip into T/Q (88 slots; only its layer's slots are written).
function sample(key, time, T, Q) {
  const c = load(key), N = c.slots.length;
  for (let j = 0; j < N; j++) { const s = c.slots[j]; for (let k = 0; k < 3; k++) T[s * 3 + k] = c.bt[j * 3 + k]; for (let k = 0; k < 4; k++) Q[s * 4 + k] = c.bq[j * 4 + k]; }
  if (c.frames < 2) return c;
  const M = c.moving, m = M.length, u = c.loop ? ((time % c.duration) + c.duration) % c.duration : Math.min(Math.max(0, time), c.duration * (1 - 1 / c.frames));
  const x = u / c.duration * c.frames, a = Math.min(c.frames - 1, Math.floor(x)), b = c.loop ? (a + 1) % c.frames : Math.min(c.frames - 1, a + 1), w = x - a;
  for (let j = 0; j < m; j++) {
    const s = c.slots[M[j]], p = (a * m + j) * 3, q = (b * m + j) * 3;
    for (let k = 0; k < 3; k++) T[s * 3 + k] = c.t[p + k] + (c.t[q + k] - c.t[p + k]) * w;
    mix(c.q, (a * m + j) * 4, c.q, (b * m + j) * 4, w, Q, s * 4);
  }
  return c;
}
function mix(A, a, B, b, w, O, o) {
  let d = 0; for (let k = 0; k < 4; k++) d += A[a + k] * B[b + k];
  const g = d < 0 ? -w : w, v = 1 - w; let l = 0, x = 0;
  for (let k = 0; k < 4; k++) { x = A[a + k] * v + B[b + k] * g; O[o + k] = x; l += x * x; }
  l = 1 / (Math.sqrt(l) || 1); for (let k = 0; k < 4; k++) O[o + k] *= l;
}
function blend(T, Q, t, q, slots, w) {
  if (w <= 0) return;
  for (const s of slots) { for (let k = 0; k < 3; k++) T[s * 3 + k] += (t[s * 3 + k] - T[s * 3 + k]) * w; mix(Q, s * 4, q, s * 4, w, Q, s * 4); }
}
const ALL = SLOT_BONE.map((_, i) => i);
// Aim pitch: the launcher aim set's N / S poses against its base, as local rotations on the upper body.
const D = new Float32Array(4);
function aim(Q, pitch) {
  const w = Math.min(1, Math.abs(pitch) / (Math.PI / 2)); if (w < .003) return;
  const base = load('u.aim0'), to = load(pitch > 0 ? 'u.aimN' : 'u.aimS');
  for (let j = 0; j < UB.length; j++) {
    const s = UB[j], b = j * 4, B = base.bq, A = to.bq;
    // delta = aim * conj(base), scaled, in front of the pose
    const bx = -B[b], by = -B[b + 1], bz = -B[b + 2], bw = B[b + 3], ax = A[b], ay = A[b + 1], az = A[b + 2], aw = A[b + 3];
    D[0] = aw * bx + ax * bw + ay * bz - az * by; D[1] = aw * by - ax * bz + ay * bw + az * bx; D[2] = aw * bz + ax * by - ay * bx + az * bw; D[3] = aw * bw - ax * bx - ay * by - az * bz;
    const g = D[3] < 0 ? -1 : 1; let dx = D[0] * g * w, dy = D[1] * g * w, dz = D[2] * g * w, dw = 1 + (D[3] * g - 1) * w; const l = 1 / Math.hypot(dx, dy, dz, dw); dx *= l; dy *= l; dz *= l; dw *= l;
    const o = s * 4, x = Q[o], y = Q[o + 1], z = Q[o + 2], v = Q[o + 3];
    Q[o] = dw * x + dx * v + dy * z - dz * y; Q[o + 1] = dw * y - dx * z + dy * v + dz * x; Q[o + 2] = dw * z + dx * y - dy * x + dz * v; Q[o + 3] = dw * v - dx * x - dy * y - dz * z;
  }
}
// Full local pose (88 animated slots) of a state. dt shifts every clip time (the renderer draws between ticks).
export function razeLocalPose(state, T, Q, dt = 0) {
  let sum = 0;
  for (const [key, time, w] of state.l) { if (w <= 0) continue; sum += w; if (sum === w) sample(key, time + dt, T, Q); else { sample(key, time + dt, ST, SQ); blend(T, Q, ST, SQ, LB, w / sum); } }
  const [a, b, w] = state.u;
  sample(a[0], a[1] + dt, T, Q);
  if (b && w > 0) { sample(b[0], b[1] + dt, AT, AQ); blend(T, Q, AT, AQ, UB, w); }
  if (state.p) aim(Q, state.p * (state.f ? 1 - state.f[1] : 1));
  if (state.f && state.f[1] > 0) { sample('f.fire', state.f[0] + dt, BT, BQ); blend(T, Q, BT, BQ, ALL, state.f[1]); }
}
// Forward kinematics for the whole 117-bone skeleton in actor space (feet at 0, facing +Z), metres. out: 117 x 12 (3x4 row-major).
const bindT = (() => { const a = i16(BIND_T), o = new Float32Array(a.length); for (let i = 0; i < a.length; i++) o[i] = a[i]; return o; })();
const bindQ = (() => { const a = i16(BIND_Q), o = new Float32Array(a.length); for (let i = 0; i < a.length; i++) o[i] = a[i] / 32767; return o; })();
const SLOT = new Int16Array(PARENTS.length).fill(-1); SLOT_BONE.forEach((b, s) => { SLOT[b] = s; });
const ORDER = (() => { const o = [], put = i => { if (o.includes(i)) return; if (PARENTS[i] >= 0) put(PARENTS[i]); o.push(i); }; PARENTS.forEach((_, i) => put(i)); return o; })();
const GROUND = .02;
// stage: rotate -90 about Y after -90 about X, scale (.01, -.01, .01)
const STAGE = (() => { const h = Math.SQRT1_2, y = [0, -h, 0, h], x = [-h, 0, 0, h], q = [y[3] * x[0] + y[0] * x[3] + y[1] * x[2] - y[2] * x[1], y[3] * x[1] - y[0] * x[2] + y[1] * x[3] + y[2] * x[0], y[3] * x[2] + y[0] * x[1] - y[1] * x[0] + y[2] * x[3], y[3] * x[3] - y[0] * x[0] - y[1] * x[1] - y[2] * x[2]]; const m = mat(q[0], q[1], q[2], q[3], 0, GROUND, 0), S = [.01, -.01, .01]; for (let r = 0; r < 3; r++) for (let c = 0; c < 3; c++) m[r * 4 + c] *= S[c]; return m; })();
function mat(x, y, z, w, tx, ty, tz) { const l = 1 / (Math.hypot(x, y, z, w) || 1); x *= l; y *= l; z *= l; w *= l; return [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), tx, 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), ty, 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), tz]; }
export function razeSkeleton(T, Q, out) {
  for (const i of ORDER) {
    const s = SLOT[i], A = s < 0 ? bindT : T, B = s < 0 ? bindQ : Q, a = (s < 0 ? i : s) * 3, b = (s < 0 ? i : s) * 4;
    const m = mat(B[b], B[b + 1], B[b + 2], B[b + 3], A[a], A[a + 1], A[a + 2]), p = PARENTS[i] < 0 ? STAGE : out, o = PARENTS[i] < 0 ? 0 : PARENTS[i] * 12, d = i * 12;
    for (let r = 0; r < 3; r++) { const x = p[o + r * 4], y = p[o + r * 4 + 1], z = p[o + r * 4 + 2], t = p[o + r * 4 + 3]; for (let c = 0; c < 4; c++) out[d + r * 4 + c] = x * m[c] + y * m[4 + c] + z * m[8 + c] + (c === 3 ? t : 0); }
  }
  return out;
}

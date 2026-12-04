// copycat-jett-arms-v1 (2 Dec 2026): copycat bots make the sounds of what they do (handoff.md CM-E).
// copycatSoundEvents (game loop, page or worker; OkAdunfX next to aimBotSteps): from the snapshot it works out which sounds
// start this frame, then calls audio.playBotSounds(list, cam) (forwarded to the page in Worker mode, like playBotSteps) and,
// for footsteps, the game's own audio.playBotSteps (its step samples, HRTF at the feet).
// playCopycatSounds (page): the agent sample files already used for your own abilities (aim-audio/neon, jett, raze-intercept,
// reyna, iso), HRTF-panned at the copycat, fading out with distance, on the game's master volume.
//   footsteps   running on the ground (>= 3.24 m/s, the game's step rule) and not shift-walking, one per 0.29 s
//   Neon        High Gear out (equip), slide (slide + whoosh + skid), sprint foley on steps
//   Jett        dash, Updraft, knives out (equip), knife throw / fan (throw + burst-N + burst-last), Cloudburst thrown
//   Raze        satchel throw, satchel blast, launcher out (energy + mechanical), rocket fired, rocket blast (sim rocket)
//   Reyna       Dismiss start / end        Iso   Double Tap cast (shield form), shield broken
const RANGE = 45, STEP = .29, RUN = 3.24, HEAR_STEPS = 3;
const FILES = {
  neon: { equip: 1, 'slide-1': 1, 'slide-2': 1, 'slide-3': 1, 'slide-whoosh-1': 1, 'slide-whoosh-2': 1, 'slide-skid-1': 1, 'slide-skid-2': 1, 'sprint-1': 1, 'sprint-2': 1, 'sprint-3': 1, 'sprint-4': 1 },
  jett: { dash: 1, updraft: 1, equip: 1, throw: 1, 'burst-1': 1, 'burst-2': 1, 'burst-3': 1, 'burst-4': 1, 'burst-5': 1, 'burst-last': 1, 'smoke-throw': 1 },
  'raze-intercept': { throw: 1, satchel: 1, 'activate-energy': 1, 'activate-mechanical': 1, fire: 1, explode: 1 },
  reyna: { 'dismiss-start': 1, 'dismiss-end': 1 },
  iso: { 'shield-form': 1, 'shield-break': 1 },
};
// Levels: the player's own modules' levels (neon.mjs LEVEL, raze-kit.mjs KIND, jett.mjs) as a start; a copycat at 0 m.
const LEVEL = { 'neon/equip': .38, 'neon/slide': .3, 'neon/slide-whoosh': .26, 'neon/slide-skid': .14, 'neon/sprint': .2,
  'jett/dash': .45, 'jett/updraft': .45, 'jett/equip': .4, 'jett/throw': .4, 'jett/burst': .25, 'jett/burst-last': .22, 'jett/smoke-throw': .4,
  'raze-intercept/throw': .5, 'raze-intercept/satchel': .55, 'raze-intercept/activate-energy': .35, 'raze-intercept/activate-mechanical': .35, 'raze-intercept/fire': .55, 'raze-intercept/explode': .7,
  'reyna/dismiss-start': .45, 'reyna/dismiss-end': .4, 'iso/shield-form': .4, 'iso/shield-break': .5 };
const level = (name) => LEVEL[name] ?? LEVEL[name.replace(/-\d+$/, '')] ?? .4;
const any = (base, n) => `${base}-${1 + Math.floor(Math.random() * n)}`;

// ---------- game loop side ----------
const S = { bots: new Map(), tick: -1, t: -1 };
export function copycatSoundEvents(audio, snap, now, m) {
  if (!audio || !snap?.actors) return;
  if (snap.tick < S.tick || now < S.t) { S.bots.clear(); } // a replayed round starts again
  if (snap.tick === S.tick) return; // once per sim tick is enough
  const dt = S.t < 0 ? 0 : Math.min(.1, now - S.t); S.tick = snap.tick; S.t = now;
  const cx = m[12], cy = m[13], cz = m[14], out = [], steps = [];
  const put = (name, p, g = 1) => { const d = Math.hypot(p.x - cx, p.y - cy, p.z - cz); if (d < RANGE) out.push({ s: name, x: p.x, y: p.y + 1, z: p.z, g: g * Math.pow(1 - d / RANGE, 1.3) }); };
  for (const a of snap.actors) {
    const r = a.behavior?.replay; if (!r || r.ms === undefined || !a.position) continue; // copycats only
    const p = { x: a.position.x + (a.offset?.x ?? 0), y: a.position.y + (a.offset?.y ?? 0), z: a.position.z + (a.offset?.z ?? 0) };
    let b = S.bots.get(a.id);
    if (!b || b.born !== a.bornTick) { b = { born: a.bornTick, ms: r.ms, mst: r.mst, x: p.x, z: p.z, sp: 0, acc: 0, ev: -1, t: r.rzT ?? -1, rocket: null, boom: -1, iso: a.isoShield, seen: 0 }; S.bots.set(a.id, b); b.ev = evIndex(r, r.rzT); }
    b.seen = snap.tick;
    if (!a.alive) { b.x = p.x; b.z = p.z; continue; }
    const agent = r.agent || '';
    // movement states
    const started = r.ms !== b.ms || r.mst < b.mst - .02;
    if (started) {
      if (r.ms === 1) put('neon/equip', p);
      else if (r.ms === 2) { put(any('neon/slide', 3), p); put(any('neon/slide-whoosh', 2), p); put(any('neon/slide-skid', 2), p); }
      else if (r.ms === 3) put('jett/dash', p);
      else if (r.ms === 4) put('jett/updraft', p);
      else if (r.ms === 8) put('reyna/dismiss-start', p);
      else if (r.ms === 9) put('reyna/dismiss-end', p);
      else if (r.ms === 10) put('iso/shield-form', p);
    }
    b.ms = r.ms; b.mst = r.mst;
    if (b.iso === 1 && a.isoShield === 0) put('iso/shield-break', p); b.iso = a.isoShield;
    // footsteps: running on the ground, not shift-walking / sliding / in Dismiss
    if (dt > 0) {
      const v = Math.hypot(p.x - b.x, p.z - b.z) / dt; b.sp += (Math.min(v, 12) - b.sp) * Math.min(1, dt * 10);
      const quiet = r.ms === 7 || r.ms === 2 || r.ms === 5 || r.ms === 8 || r.air === 1;
      if (b.sp >= RUN && !quiet) { b.acc += dt; if (b.acc >= STEP) { b.acc -= STEP; if (b.acc > STEP) b.acc = 0; const d = Math.hypot(p.x - cx, p.y - cy, p.z - cz); if (d < 24) { steps.push({ x: p.x, y: p.y + .05, z: p.z, g: Math.min(1, 1.1 * (1 - d / 24)), d }); if (r.ms === 1) put(any('neon/sprint', 4), p, .8); } } }
      else b.acc = Math.min(b.acc, STEP * .6);
    }
    b.x = p.x; b.z = p.z;
    // kit events of the run (Raze / Jett), in order, once each
    const E = r.rzEv, T = r.rzT;
    if (E && Number.isFinite(T)) {
      if (T < b.t - .05) b.ev = evIndex(r, T); b.t = T;
      for (let i = b.ev + 8; i + 8 <= E.length && E[i] <= T + 1e-6; i += 8) {
        b.ev = i; const k = E[i + 1];
        if (k === 1) put('raze-intercept/throw', p); else if (k === 3) put('raze-intercept/satchel', { x: E[i + 2], y: E[i + 3] - 1, z: E[i + 4] });
        else if (k === 4) { put('raze-intercept/activate-energy', p); put('raze-intercept/activate-mechanical', p); }
        else if (k === 8) put('jett/equip', p); else if (k === 12) put('jett/smoke-throw', p);
        else if (k === 9) { if (E[i + 6] === 1) { const n = Math.max(1, Math.min(5, E[i + 5] | 0)); put('jett/throw', p, .55); put('jett/burst-' + n, p); put('jett/burst-last', p); } else put('jett/throw', p); }
      }
    }
    // her rocket (the sim's): fired / blast
    if (a.ccRocket && a.ccRocket.born !== b.rocket) { b.rocket = a.ccRocket.born; put('raze-intercept/fire', p); }
    if (a.ccRocketBoom && a.ccRocketBoom.tick !== b.boom) { if (b.boom !== -1 || snap.tick - a.ccRocketBoom.tick < 8) put('raze-intercept/explode', { x: a.ccRocketBoom.x, y: a.ccRocketBoom.y - 1, z: a.ccRocketBoom.z }); b.boom = a.ccRocketBoom.tick; }
    void agent;
  }
  for (const [id, b] of S.bots) if (b.seen !== snap.tick) S.bots.delete(id);
  const cam = { p: [cx, cy, cz], f: [-m[8], -m[9], -m[10]], u: [m[4], m[5], m[6]] };
  if (out.length) audio.playBotSounds?.(out, cam);
  if (steps.length) { steps.sort((u, w) => u.d - w.d); audio.playBotSteps?.(steps.slice(0, HEAR_STEPS).map(({ d, ...s }) => s), cam); }
}
// last event index at or before time T (so a bot that appears mid-run does not replay the earlier ones)
function evIndex(r, T) { const E = r.rzEv; let j = -8; if (!E || !Number.isFinite(T)) return j; for (let i = 0; i + 8 <= E.length && E[i] <= T + 1e-6; i += 8) j = i; return j; }

// ---------- page side ----------
const buffers = new WeakMap();
function load(ctx) {
  let v = buffers.get(ctx); if (v) return v;
  v = { ready: {}, pending: null }; buffers.set(ctx, v);
  v.pending = Promise.all(Object.entries(FILES).flatMap(([dir, names]) => Object.keys(names).map(async (n) => {
    try { const r = await fetch(`/aim-audio/${dir}/${n}.wav`); if (!r.ok) throw Error(r.status); v.ready[`${dir}/${n}`] = await ctx.decodeAudioData(await r.arrayBuffer()); } catch (e) { console.warn('Copycat sound', dir, n, e); }
  })));
  return v;
}
let voices = 0;
export function playCopycatSounds(a, list, cam, levels) {
  if (!a || !Array.isArray(list)) return;
  const ctx = a.context, B = load(ctx); if (ctx.state === 'closed') return;
  const L = ctx.listener, set = (q, v) => q.setTargetAtTime(v, ctx.currentTime, .005);
  if (cam?.p) { if (L.positionX) { set(L.positionX, cam.p[0]); set(L.positionY, cam.p[1]); set(L.positionZ, cam.p[2]); set(L.forwardX, cam.f[0]); set(L.forwardY, cam.f[1]); set(L.forwardZ, cam.f[2]); set(L.upX, cam.u[0]); set(L.upY, cam.u[1]); set(L.upZ, cam.u[2]); } else { L.setPosition(...cam.p); L.setOrientation(...cam.f, ...cam.u); } }
  const master = levels?.ability ?? 1; // the game's footstep level (Ap.step .5) is for steps only; a.master carries your volume
  for (const s of list) {
    const buf = B.ready[s.s]; if (!buf || voices >= 16) continue;
    const src = ctx.createBufferSource(); src.buffer = buf; src.playbackRate.value = .97 + Math.random() * .06;
    const g = ctx.createGain(); g.gain.value = level(s.s) * Math.max(0, Math.min(1, s.g)) * Math.min(1.5, master);
    const pn = ctx.createPanner(); pn.panningModel = 'HRTF'; pn.distanceModel = 'linear'; pn.rolloffFactor = 0; pn.refDistance = 1; pn.maxDistance = 1e4;
    if (pn.positionX) { pn.positionX.value = s.x; pn.positionY.value = s.y; pn.positionZ.value = s.z; } else pn.setPosition(s.x, s.y, s.z);
    src.connect(g).connect(pn).connect(a.master); voices++;
    src.onended = () => { voices--; g.disconnect(); pn.disconnect(); }; src.start();
  }
}

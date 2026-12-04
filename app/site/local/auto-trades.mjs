// auto-trades-v1 (2 Dec 2026): the game picks who trades after each kill, and when.
// Studio: Drill settings > Auto trades (drill.js gives each bot a dispatcher with auto: true, autoPts, afterKill []).
// The sim (CnrSARj_.js, tools/patch-auto-trades.cjs) calls autoTradesTick once per tick, before the dispatchers run.
// It opens a dispatcher's trade gate by setting its runtime killWait (the gate then spawns it at that time).
//
// Per kill: 1-3 bots (weighted by Pressure, capped by how many are already out), scored by
//   sees you (from any of its points) > near the bot that died > 30-95 deg off your crosshair > not used lately,
//   group members far apart in angle; weighted random among the scores.
// Timing: skewed random window per Pressure; near bots a bit faster; members staggered 0.15-0.6 s (sometimes a
// double peek); ~12% a late swing (1.8-3 s). After the kill: standing still pulls the trades in, falling back
// (moving > 1.2 m) pushes them out once. Fast kills (avg < 0.45 s) tighten timing, slow (> 1.1 s) loosen it.
// Nothing out and nothing coming: a new group after a short gap (round start, or bots that peeked and left).

const PRESS = {
  easy: { n: [0.65, 0.3, 0.05], cap: 2, win: [0.45, 1.1], dbl: 0.08, idle: 1.2, behind: 2 },
  normal: { n: [0.4, 0.4, 0.2], cap: 3, win: [0.3, 0.85], dbl: 0.15, idle: 0.9, behind: 1.5 },
  hard: { n: [0.25, 0.45, 0.3], cap: 4, win: [0.18, 0.6], dbl: 0.25, idle: 0.6, behind: 0.8 },
};
const LATE = 0.12, DEG = 180 / Math.PI;

export function autoTradesTick(o) {
  const { rules, dispatchers, runtimes, actors, now, tick, dt, eye, yaw, feet, sees } = o;
  const cfg = PRESS[rules.p] || PRESS.normal;
  const ds = dispatchers.filter((h) => h.auto);
  if (!ds.length) return;
  const st = runtimes.__autoTrades || (runtimes.__autoTrades = { seen: -1, recent: [], idleAt: -1, ttk: [], q: [], rnd: rules.seed != null ? mulberry(rules.seed) : Math.random });
  const R = st.rnd;
  const aliveBy = new Set();
  for (const a of actors) if (a.alive) aliveBy.add(a.spawnerId);
  const rt = (h) => {
    const r = runtimes.get(h.id);
    if (r && r.killSeen === undefined) { r.killSeen = -1; r.killWait = null; }
    return r;
  };
  const pending = (h) => { const r = runtimes.get(h.id); return !!r && r.killWait != null; };
  // auto-trades-v2: the cap counts every bot that is up (a Mirror, anything not picked here) plus picks still coming.
  const autoIds = new Set(ds.map((h) => h.id));
  let others = 0;
  for (const a of actors) if (a.alive && !autoIds.has(a.spawnerId)) others++;
  const out = () => others + ds.filter((h) => aliveBy.has(h.id) || pending(h)).length;

  // Kills since last tick (any bot or target): where, and how fast you got it.
  let kill = null, maxTick = st.seen;
  for (const a of actors) {
    if (a.killedTick === undefined || a.killedTick <= st.seen) continue;
    if (a.killedTick > maxTick) maxTick = a.killedTick;
    if (!kill || a.killedTick >= kill.tick) kill = { tick: a.killedTick, at: { x: a.position.x + (a.offset?.x || 0), y: a.position.y, z: a.position.z + (a.offset?.z || 0) } };
    if (a.bornTick !== undefined && a.killedTick >= a.bornTick) { st.ttk.push((a.killedTick - a.bornTick) * dt); if (st.ttk.length > 6) st.ttk.shift(); }
  }
  st.seen = maxTick;

  // Adjust queued trades to what you did after the kill.
  st.q = st.q.filter((e) => {
    const r = runtimes.get(e.id);
    if (!r || r.killWait == null || aliveBy.has(e.id)) return false;
    const moved = Math.hypot(feet.x - e.kp.x, feet.z - e.kp.z);
    if (!e.back && moved > 1.2) { e.back = true; r.killWait += 0.25 + R() * 0.35; } // fell back: they wait
    else if (!e.punish && !e.back && moved < 0.35 && now - e.t0 > 0.2 && r.killWait - now > 0.2) { e.punish = true; r.killWait -= 0.12; } // still there: punish
    return true;
  });

  if (kill) {
    st.idleAt = -1;
    send(Math.min(pickCount(cfg, R), cfg.cap - out()), kill.at);
  } else if (out() === 0) {
    if (st.idleAt < 0) st.idleAt = now + (tick <= 1 ? 0.6 + R() * 0.6 : cfg.idle + R() * 0.6);
    else if (now >= st.idleAt) { st.idleAt = -1; send(Math.max(1, Math.min(pickCount(cfg, R), cfg.cap)), null); }
  } else st.idleAt = -1;

  function send(count, killAt) {
    if (count <= 0) return;
    const fwd = { x: -Math.sin(yaw), z: -Math.cos(yaw) };
    const free = ds.filter((h) => !aliveBy.has(h.id) && !pending(h));
    const chosen = [];
    for (let i = 0; i < count && free.length; i++) {
      const scored = free.map((h) => ({ h, s: score(h, killAt, fwd, chosen) }));
      const top = Math.max(...scored.map((x) => x.s));
      const w = scored.map((x) => Math.exp((x.s - top) * 0.9));
      let pick = R() * w.reduce((a, b) => a + b, 0), k = 0;
      while (k < w.length - 1 && (pick -= w[k]) > 0) k++;
      chosen.push(scored[k].h);
      free.splice(free.indexOf(scored[k].h), 1);
    }
    const ttk = st.ttk.length >= 3 ? st.ttk.reduce((a, b) => a + b, 0) / st.ttk.length : 0.7;
    const speed = ttk < 0.45 ? 0.85 : ttk > 1.1 ? 1.15 : 1;
    let at = now;
    chosen.forEach((h, i) => {
      const [lo, hi] = cfg.win;
      if (i === 0) {
        let d = (lo + (hi - lo) * (R() + R()) / 2) * speed;
        if (killAt) { const dist = Math.hypot(h.autoPts[0].x - killAt.x, h.autoPts[0].z - killAt.z); d *= dist < 8 ? 0.85 : dist > 25 ? 1.15 : 1; }
        at = now + (killAt ? d : R() * 0.3);
      } else at += R() < cfg.dbl ? R() * 0.08 : 0.15 + R() * 0.45;
      let when = at;
      if (i === chosen.length - 1 && R() < LATE) when = now + 1.8 + R() * 1.2; // late swing when you relax
      const r = rt(h);
      if (!r) return;
      r.killWait = when;
      st.q.push({ id: h.id, kp: { x: feet.x, z: feet.z }, t0: now });
      st.recent.unshift(h.id);
      if (st.recent.length > 6) st.recent.length = 6;
    });
  }

  function score(h, killAt, fwd, chosen) {
    const pts = h.autoPts && h.autoPts.length ? h.autoPts : [];
    let s = 0;
    if (pts.length) {
      s += pts.some((p) => sees(p, eye)) ? 3 : -1;
      const p = pts[0], dx = p.x - eye.x, dz = p.z - eye.z, len = Math.hypot(dx, dz) || 1;
      const ang = Math.acos(Math.max(-1, Math.min(1, (dx * fwd.x + dz * fwd.z) / len))) * DEG;
      if (ang < 15) s -= 2; else if (ang <= 95) s += 1.5; else if (ang > 130) s -= cfg.behind;
      if (killAt) s += 2 * Math.max(0, 1 - Math.hypot(p.x - killAt.x, p.z - killAt.z) / 25);
      for (const c of chosen) {
        const q = c.autoPts?.[0];
        if (!q) continue;
        const a1 = Math.atan2(dx, dz), a2 = Math.atan2(q.x - eye.x, q.z - eye.z);
        if (Math.abs(Math.atan2(Math.sin(a1 - a2), Math.cos(a1 - a2))) * DEG < 20) s -= 2.5;
      }
    }
    const idx = st.recent.indexOf(h.id);
    if (idx === 0) s -= 3; else if (idx === 1) s -= 2; else if (idx >= 2 && idx <= 3) s -= 1;
    return s;
  }
}

function pickCount(cfg, R) {
  let r = R();
  for (let i = 0; i < cfg.n.length; i++) if ((r -= cfg.n[i]) <= 0) return i + 1;
  return 1;
}
function mulberry(a) {
  return () => { a |= 0; a = (a + 0x6d2b79f5) | 0; let t = Math.imul(a ^ (a >>> 15), 1 | a); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
}

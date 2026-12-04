// ISO ULT "Play as Iso" run recorder (29 Nov 2026, iso-record-v1). Main window, fed by iso-duel-hud.mjs from
// aim-audio/jett.mjs observe (both launchers: in Worker mode the snapshot comes from the worker). Only runs on the
// record card (snapshot.isoDuel.record). Each duel = one run, from the duel start (isoDuel.t 0) to its result:
//   f: [x, y, z, crouch, fired, air] per sample, 30 samples/s, arena metres (x mirrored on playback, not here);
//   result win / loss / timeout, at (s), kill time after the drop (wins), shield broken, the cover side you were on.
// Saved through POST /api/local/iso-ult-run (app/main.js) to <profile>/AimTrainer/iso-ult-runs/<day>/ as one JSON per
// run. Skipped (not saved): runs where you never moved more than 0.5 m, and losses before the covers dropped.
// tools/iso-ult/pack-runs.mjs packs the saved runs into the Kill Contract card for the Iso bot to play.
const HZ = 30, MAX_SECONDS = 13.5;
const r2 = (v) => Math.round(v * 100) / 100;

export function createIsoRunRecorder({ post = defaultPost } = {}) {
  let cur = null, saved = 0, failed = 0, skipped = 0;
  function start() { return { f: [], next: 0, lastT: -1, fired: 0, shieldBroke: 0, done: false, side: 0 }; }
  const stateOf = (t, pl) => { const p = pl.position || { x: 0, y: 0, z: 0 }; return { t, x: p.x, y: p.y, z: p.z, c: Math.max(0, Math.min(1, pl.crouchAmount ?? 0)), air: pl.grounded === false ? 1 : 0 }; };
  // the state at duel time `at`, between the last two observed states (the page may see fewer frames than sim ticks)
  function sample(run, at, a, b) {
    const w = b.t > a.t ? Math.max(0, Math.min(1, (at - a.t) / (b.t - a.t))) : 1, L = (u, v) => u + (v - u) * w;
    run.f.push(r2(L(a.x, b.x)), r2(L(a.y, b.y)), r2(L(a.z, b.z)), r2(L(a.c, b.c)), run.fired ? 1 : 0, w < .5 ? a.air : b.air);
    run.fired = 0;
  }
  function finish(run, d) {
    run.done = true;
    const at = d.resultAt ?? d.t, n = run.f.length / 6;
    if (n < 2) { skipped++; return; }
    let moved = 0;
    for (let k = 1; k < n; k++) moved = Math.max(moved, Math.hypot(run.f[k * 6] - run.f[0], run.f[k * 6 + 2] - run.f[2]));
    if (moved < .5 || (d.result === 'loss' && at < d.dropAt)) { skipped++; return; }
    const body = {
      v: 1, hz: HZ, dropAt: d.dropAt, timeout: d.timeout, result: d.result, at: r2(at),
      kill: d.result === 'win' ? r2(at - d.dropAt) : null, shieldBroke: run.shieldBroke ? 1 : 0, side: run.side, f: run.f,
    };
    post(body).then((ok) => { if (ok) saved++; else failed++; }).catch(() => { failed++; });
  }
  return {
    // d: snapshot.isoDuel, events: this frame's sim events, player: snapshot.player
    observe(d, events = [], player = null) {
      if (!d || !d.record || !player) { cur = null; return; }
      if (!d.live && !d.result) { cur = null; return; } // before the first duel (no bot yet): nothing to record
      if (!cur || (d.t < cur.lastT - .05 && d.t < .3)) cur = start(); // a new duel (the clock went back to ~0)
      cur.lastT = d.t;
      if (cur.done) return;
      for (const e of events) {
        if (e.kind === 'shot') cur.fired = 1;
        if (e.kind === 'isoShieldBreak') cur.shieldBroke = 1;
      }
      // samples at 0, 1/30, 2/30 ... s of the duel clock (the snapshot is the sim state at that tick)
      const now = stateOf(d.t, player), prev = cur.prev && cur.prev.t <= d.t ? cur.prev : now;
      while (d.t >= cur.next && cur.next <= MAX_SECONDS) { sample(cur, cur.next, prev, now); cur.next += 1 / HZ; }
      cur.prev = now;
      if (!cur.side && d.t >= d.dropAt - .3) cur.side = Math.sign(player.position?.x ?? 0) || 0;
      if (d.result) finish(cur, d);
    },
    stats: () => ({ saved, failed, skipped, recording: !!(cur && !cur.done) }),
  };
}

async function defaultPost(body) {
  const r = await fetch('/api/local/iso-ult-run', { method: 'POST', headers: { 'content-type': 'application/json', 'x-aim-local': '1' }, body: JSON.stringify(body) });
  return r.ok;
}

// Watch mode, page side (watch-v1, 3 Dec 2026). Injected only by watch-main.cjs ("Start Test Game - Watch.cmd").
// Listens to what the game worker already sends the page (frame end times, once-a-second health, detailed
// performance packets) and the page's own long frames / errors. Keeps everything in small queues that
// watch-main.cjs collects every 500 ms (window.__aimWatch.take()). Nothing here touches the game's code.
(() => {
  if (window.__aimWatch) return;
  const now = () => performance.timeOrigin + performance.now();
  const q = { samples: [], hitches: [], events: [] };
  const push = (list, item, max = 2000) => { if (list.length < max) list.push(item); };
  const hooked = new WeakSet();
  const recent = []; // last running frame intervals (ms), for the hitch threshold
  let lastFrameAt = 0, lastRunning = false, hitchId = 0, latestHealth = null, latestContext = null, latestSummary = null;
  let frames = 0, worst = 0, sec = { n: 0, sum: 0, over: 0 };

  const median = () => { if (recent.length < 30) return null; const s = recent.slice().sort((a, b) => a - b); return s[s.length >> 1]; };
  // Trace clock sync: a user-timing mark every second carries the wall-clock time (watch analyzer lines up traces with it).
  const sync = (label) => { try { performance.mark('aimwatch ' + label + ' ' + now().toFixed(3)); performance.clearMarks(); } catch {} };

  function frame(at, running) {
    if (!running) { lastRunning = false; lastFrameAt = 0; return; }
    if (lastRunning && lastFrameAt) {
      const dt = at - lastFrameAt;
      frames++; sec.n++; sec.sum += dt; if (dt > worst) worst = dt;
      const m = median();
      // A hiccup: clearly longer than this round's normal frame (relative, so it works at 60 or 300 FPS).
      if (m !== null && dt > Math.max(2.5 * m, m + 8, 12)) {
        sec.over++;
        const h = { id: ++hitchId, kind: 'game-frame', endAt: at, startAt: lastFrameAt, ms: +dt.toFixed(2), normalMs: +m.toFixed(2), health: latestHealth, map: latestContext?.map, phase: latestContext?.phase };
        push(q.hitches, h); sync('hitch ' + h.id);
      }
      recent.push(dt); if (recent.length > 600) recent.shift();
    }
    lastRunning = true; lastFrameAt = at;
  }

  function hook(game) {
    const w = game?.worker; if (!w || hooked.has(w)) return; hooked.add(w);
    recent.length = 0; lastFrameAt = 0; lastRunning = false;
    push(q.events, { at: now(), kind: 'game-start' });
    w.addEventListener('message', ({ data: m }) => {
      if (!m) return;
      if (m.type === 'batch') {
        if (m.frames) for (const f of m.frames) frame(f.at, f.running);
        if (m.health) latestHealth = { fps: m.health.fps, calls: m.health.render?.calls, programs: m.health.render?.programs, buffer: m.health.render?.buffer, pixelRatio: m.health.render?.pixelRatio, shadows: m.health.render?.shadowMap, aa: m.health.render?.aa?.mode, bots: m.health.bots, phase: m.health.phase, cull: m.health.cullMode, command: m.health.command, waiting: m.health.waiting?.length || 0 };
      } else if (m.type === 'performance' && m.packet) {
        const p = m.packet;
        if (p.context && Object.keys(p.context).length) latestContext = { map: p.context.map, phase: p.context.phase, canvas: p.context.canvas, pacing: p.context.pacing, scene: p.context.scene, settings: p.context.settings, heap: p.context.heap, gpuQueue: p.context.gpuQueue };
        if (p.summary?.frames) latestSummary = { fps: p.summary.fps, p99Ms: p.summary.p99Ms, worstMs: p.summary.worstMs, onePercentLow: p.summary.onePercentLow };
        for (const e of p.events || []) if (/drill|map|kill|spawn|wave|loading|preparation|prewarm|gpu-ready-wait|gap|blur|gameplay/.test(e.kind)) push(q.events, { at: p.timeOrigin + e.atMs, kind: 'worker:' + e.kind, details: e.details }, 4000);
      } else if (m.type === 'error' || m.type === 'fatal') push(q.events, { at: now(), kind: 'worker-error', details: String(m.message ?? m.error ?? '').slice(0, 2000) });
    });
    w.addEventListener('error', (e) => push(q.events, { at: now(), kind: 'worker-error', details: String(e.message || e).slice(0, 2000) + ' @' + (e.filename || '') + ':' + (e.lineno || '') }));
    w.addEventListener('messageerror', () => push(q.events, { at: now(), kind: 'worker-messageerror' }));
  }

  // Page (menus, lobby, Workshop, HUD) hiccups: any page frame blocked 50 ms or more, with the scripts that ran.
  try {
    new PerformanceObserver((list) => {
      for (const e of list.getEntries()) {
        const h = { id: ++hitchId, kind: 'page-frame', startAt: performance.timeOrigin + e.startTime, endAt: performance.timeOrigin + e.startTime + e.duration, ms: +e.duration.toFixed(1), blockingMs: e.blockingDuration, renderStartMs: e.renderStart ? +(e.renderStart - e.startTime).toFixed(1) : null, styleLayoutMs: e.styleAndLayoutStart ? +(e.startTime + e.duration - e.styleAndLayoutStart).toFixed(1) : null,
          scripts: (e.scripts || []).slice(0, 8).map((s) => ({ file: (s.sourceURL || '').replace(location.origin, '').split('?')[0].slice(0, 160), fn: s.sourceFunctionName, invoker: String(s.invoker || '').slice(0, 120), ms: +s.duration.toFixed(1), layoutMs: +(s.forcedStyleAndLayoutDuration || 0).toFixed(1) })),
          screen: screenName(), round: !!document.pointerLockElement };
        push(q.hitches, h); sync('page ' + h.id);
      }
    }).observe({ type: 'long-animation-frame', buffered: false });
  } catch {}
  addEventListener('error', (e) => push(q.events, { at: now(), kind: 'page-error', details: String(e.message).slice(0, 2000) + ' @' + (e.filename || '').replace(location.origin, '') + ':' + e.lineno }));
  addEventListener('unhandledrejection', (e) => push(q.events, { at: now(), kind: 'page-rejection', details: String(e.reason?.stack || e.reason).slice(0, 2000) }));
  document.addEventListener('visibilitychange', () => push(q.events, { at: now(), kind: 'visibility', details: document.visibilityState }));
  document.addEventListener('pointerlockchange', () => push(q.events, { at: now(), kind: document.pointerLockElement ? 'mouse-locked' : 'mouse-unlocked' }));

  // Which screen the player is on, from the page itself (cheap: only read once a second).
  function screenName() {
    const active = document.querySelector('[aria-selected="true"], .active[role="tab"], nav .router-link-active');
    return (location.pathname + location.hash).slice(0, 80) + (active ? ' · ' + (active.textContent || '').trim().slice(0, 40) : '');
  }

  setInterval(() => {
    for (const g of window.__aimWorkerGames || []) hook(g);
    const mem = performance.memory;
    push(q.samples, { at: now(), screen: screenName(), round: !!document.pointerLockElement, frames, fps: sec.n ? +(1000 * sec.n / sec.sum).toFixed(1) : null, worstMs: +worst.toFixed(2), hitches: sec.over,
      health: latestHealth, context: latestContext, summary: latestSummary, pageHeapMB: mem ? +(mem.usedJSHeapSize / 1048576).toFixed(1) : null, domNodes: document.getElementsByTagName('*').length, workers: (window.__aimWorkerGames || []).length }, 20000);
    sec = { n: 0, sum: 0, over: 0 }; worst = 0; frames = 0; sync('sync');
  }, 1000);

  window.__aimWatch = { take() { const out = { samples: q.samples.splice(0), hitches: q.hitches.splice(0), events: q.events.splice(0) }; return out; } };
})();

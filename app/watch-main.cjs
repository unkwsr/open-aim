// Watch mode (watch-v1, 3 Dec 2026). "Start Test Game - Watch.cmd" starts Worker Test exactly as the normal
// launcher does, plus one recorder that keeps everything needed to explain hiccups, so nothing has to be added
// for the next investigation:
//   - Chromium trace of every thread (game worker, page, GPU process, compositor, garbage collection, shader
//     compiles, JS function samples) kept in a ring buffer in memory; when a hiccup happens, the last few
//     seconds are saved to traces/ (at most one every 20 s, 40 per session).
//   - Hiccups (game frames and page frames), a once-a-second sample (FPS, draw calls, programs, bots, screen,
//     map, heap, CPU and memory of every Electron process), errors, warnings, crashes, GPU info.
//   - The game's own per-frame recorder keeps writing test-data/performance-runs/ as always; PresentMon and the
//     PC usage log are started by the launcher. tools/watch/analyze-watch.mjs reads all of it into report.md.
// Output folder: AIM_WATCH_DIR (set by the launcher) or test-data/watch/<time>.
'use strict';
const { app } = require('electron');
const fs = require('node:fs'), path = require('node:path'), os = require('node:os');

const ROOT = path.join(__dirname, '..');
const OUT = process.env.AIM_WATCH_DIR || path.join(ROOT, 'test-data', 'watch', new Date().toISOString().replace(/[:.]/g, '-'));
const TRACES = path.join(OUT, 'traces');
fs.mkdirSync(TRACES, { recursive: true });
const PAGE_JS = fs.readFileSync(path.join(__dirname, 'watch-page.js'), 'utf8');

// Measured 3 Dec 2026: the full set (toplevel.flow, cc, blink, devtools.timeline detail, mojo) gave 510 MB of JSON for
// 26 s and a 24 s save. This set keeps what explains a hiccup: every thread's tasks (toplevel), JS calls + samples,
// garbage collection, compile, GPU process + display compositor work, input, user-timing marks.
const CATEGORIES = [
  'toplevel', 'v8', 'blink.user_timing', 'devtools.timeline', 'disabled-by-default-v8.gc', 'disabled-by-default-v8.cpu_profiler',
  'gpu', 'viz', 'input', 'latencyInfo',
];
// DevTools-protocol tracing (Tracing.start on the game page's debugger): measured 3 Dec 2026, its recordContinuously
// ring buffer really keeps only the newest data (Electron's contentTracing ignored the size or stopped when full).
const BUFFER_KB = 16 * 1024;
const TRACE_EVERY_MS = 20000, MAX_TRACES = 40, AFTER_HITCH_MS = 1500, MIN_TRACE_HITCH_MS = 25;

const lines = {};
function write(name, obj) { (lines[name] ??= fs.createWriteStream(path.join(OUT, name + '.jsonl'), { flags: 'a' })).write(JSON.stringify(obj) + '\n'); }
const stamp = () => Date.now();
const session = { format: 1, startedAt: new Date().toISOString(), out: OUT, electron: process.versions.electron, chrome: process.versions.chrome, v8: process.versions.v8,
  cpu: os.cpus()[0]?.model, cores: os.cpus().length, ramGB: +(os.totalmem() / 2 ** 30).toFixed(1), os: os.release(), trace: { categories: CATEGORIES, bufferKB: BUFFER_KB, everyMs: TRACE_EVERY_MS, max: MAX_TRACES } };
const saveSession = () => { try { fs.writeFileSync(path.join(OUT, 'session.json'), JSON.stringify(session, null, 1)); } catch {} };
saveSession();

// ---- tracing ring buffer (DevTools protocol on the game window; covers page, game worker, GPU process, browser) ----
let dbg = null, tracing = false, dumping = false, lastDumpAt = 0, traces = 0, pendingHitch = null, completed = null;
// Note: while Watch holds the page's debugger, the detailed recorder's manual Ctrl+Shift+C CPU profile reports
// "another diagnostic already owns this debugger"; the trace's own JS samples cover that.
function attachTrace(wc) {
  if (dbg || wc.isDestroyed() || process.env.AIM_WATCH_NOTRACE === '1') return;
  try { wc.debugger.attach('1.3'); } catch (e) { write('events', { at: stamp(), kind: 'watch-trace-error', details: 'attach: ' + (e?.message || e) }); return; }
  dbg = wc.debugger;
  dbg.on('message', (_e, method, params) => { if (method === 'Tracing.tracingComplete') completed?.(params); });
  dbg.on('detach', (_e, reason) => { dbg = null; tracing = false; write('events', { at: stamp(), kind: 'watch-trace-detached', details: reason }); if (!quitting) setTimeout(() => { attachTrace(wc); }, 2000); });
  startTrace();
}
async function startTrace() {
  if (!dbg || tracing) return;
  try {
    await dbg.sendCommand('Tracing.start', { traceConfig: { recordMode: 'recordContinuously', traceBufferSizeInKb: BUFFER_KB, includedCategories: CATEGORIES, excludedCategories: ['*'] }, transferMode: 'ReturnAsStream', streamFormat: 'json', streamCompression: 'none' });
    tracing = true;
  } catch (e) { write('events', { at: stamp(), kind: 'watch-trace-error', details: 'start: ' + (e?.message || e) }); }
}
async function dump(reason, hitch) {
  if (!tracing || dumping || !dbg) return;
  dumping = true; tracing = false;
  const file = path.join(TRACES, new Date().toISOString().replace(/[:.]/g, '-') + '.json');
  const at = stamp(); let bytes = 0;
  try {
    const done = new Promise((resolve, reject) => { completed = resolve; setTimeout(() => reject(Error('trace end timed out')), 30000); });
    await dbg.sendCommand('Tracing.end');
    const { stream } = await done; completed = null;
    // Read the stream in 1 MB pieces straight to disk: no parsing in this (browser) process.
    const out = fs.openSync(file, 'w');
    try { for (;;) { const r = await dbg.sendCommand('IO.read', { handle: stream, size: 1 << 20 }); const buf = Buffer.from(r.data, r.base64Encoded ? 'base64' : 'utf8'); bytes += buf.length; fs.writeSync(out, buf); if (r.eof) break; } }
    finally { fs.closeSync(out); dbg?.sendCommand('IO.close', { handle: stream }).catch(() => {}); }
    traces++;
    write('traces', { at, savedAt: stamp(), file: path.basename(file), mb: +(bytes / 2 ** 20).toFixed(1), reason, hitch: hitch ? { id: hitch.id, kind: hitch.kind, ms: hitch.ms, endAt: hitch.endAt } : null });
  } catch (e) { write('events', { at, kind: 'watch-trace-error', details: 'save: ' + (e?.message || e) }); }
  // The save itself costs CPU: hiccups right after it are marked as possibly caused by the watcher.
  write('events', { at, kind: 'watch-dump', details: { tookMs: stamp() - at, mb: +(bytes / 2 ** 20).toFixed(1) } });
  lastDumpAt = stamp(); dumping = false;
  if (!quitting) await startTrace();
}
function considerHitch(h) {
  if (h.ms < MIN_TRACE_HITCH_MS && h.kind === 'game-frame' && h.ms < 3 * (h.normalMs || 99)) return;
  if (traces >= MAX_TRACES || dumping || !tracing) return;
  if (pendingHitch) { if (h.ms > pendingHitch.ms) pendingHitch = h; return; }
  if (stamp() - lastDumpAt < TRACE_EVERY_MS) return;
  pendingHitch = h;
  setTimeout(() => { const x = pendingHitch; pendingHitch = null; dump('hitch', x); }, AFTER_HITCH_MS);
}

// ---- page collection ------------------------------------------------------------------------------------------
const watched = new Set();
function watch(wc) {
  if (watched.has(wc)) return; watched.add(wc);
  const inject = () => { const url = wc.getURL(); if (/^https?:\/\/(127\.0\.0\.1|localhost)/.test(url)) attachTrace(wc); if (/^https?:\/\/(127\.0\.0\.1|localhost)/.test(url)) wc.executeJavaScript(PAGE_JS, true).catch(e => write('events', { at: stamp(), kind: 'watch-inject-error', details: String(e?.message || e) })); };
  wc.on('dom-ready', inject);
  wc.on('did-navigate', (_e, url) => write('events', { at: stamp(), kind: 'navigate', details: url }));
  wc.on('did-fail-load', (_e, code, desc, url) => write('events', { at: stamp(), kind: 'load-failed', details: { code, desc, url } }));
  wc.on('render-process-gone', (_e, d) => write('events', { at: stamp(), kind: 'page-crash', details: d }));
  wc.on('unresponsive', () => write('events', { at: stamp(), kind: 'page-unresponsive' }));
  wc.on('responsive', () => write('events', { at: stamp(), kind: 'page-responsive' }));
  wc.on('preload-error', (_e, p, err) => write('events', { at: stamp(), kind: 'preload-error', details: p + ': ' + err?.message }));
  wc.on('console-message', (...args) => {
    const e = args[0]; const level = e?.level ?? args[1], message = e?.message ?? args[2], line = e?.lineNumber ?? args[3], source = e?.sourceId ?? args[4];
    const bad = level === 'warning' || level === 'error' || level === 2 || level === 3;
    if (bad) write('console', { at: stamp(), level: typeof level === 'number' ? ['verbose', 'info', 'warning', 'error'][level] : level, message: String(message).slice(0, 4000), source: String(source || '').replace(/^https?:\/\/[^/]+/, '') + ':' + line });
  });
  const timer = setInterval(async () => {
    if (wc.isDestroyed()) { clearInterval(timer); return; }
    if (wc.isLoadingMainFrame()) return;
    let got;
    try { got = await wc.executeJavaScript('window.__aimWatch ? window.__aimWatch.take() : null', true); } catch { return; }
    if (!got) return;
    for (const h of got.hitches) { write('hitches', h); considerHitch(h); }
    for (const e of got.events) write('events', e);
    for (const s of got.samples) { s.processes = metrics; write('samples', s); }
  }, 500);
}
app.on('web-contents-created', (_e, wc) => { if (wc.getType() === 'window') watch(wc); });

// ---- process metrics (every Electron process: browser, page, GPU, utility) -------------------------------------
let metrics = null;
setInterval(() => {
  try { metrics = app.getAppMetrics().map(p => ({ type: p.type, name: p.name || p.serviceName || undefined, pid: p.pid, cpu: +(p.cpu?.percentCPUUsage ?? 0).toFixed(1), idleWakeups: p.cpu?.idleWakeupsPerSecond, mb: Math.round((p.memory?.workingSetSize ?? 0) / 1024), privateMB: Math.round((p.memory?.privateBytes ?? 0) / 1024) })); } catch {}
}, 1000).unref();

app.on('child-process-gone', (_e, d) => write('events', { at: stamp(), kind: 'process-gone', details: d }));
app.on('gpu-info-update', () => write('events', { at: stamp(), kind: 'gpu-info-update' }));
process.on('uncaughtException', e => write('events', { at: stamp(), kind: 'main-exception', details: String(e?.stack || e) }));

app.whenReady().then(async () => {
  write('events', { at: stamp(), kind: 'watch-start', details: OUT });
  try { const info = await app.getGPUInfo('complete'); session.gpu = { devices: info.gpuDevice, aux: info.auxAttributes, driver: info.auxAttributes?.driverVersion, featureStatus: app.getGPUFeatureStatus() }; saveSession(); } catch (e) { session.gpuError = String(e); saveSession(); }
});
let quitting = false;
app.on('will-quit', () => {
  quitting = true; session.endedAt = new Date().toISOString(); session.traces = traces; saveSession();
  if (tracing && dbg) { tracing = false; dbg.sendCommand('Tracing.end').catch(() => {}); }
});

require('./worker-test-main.cjs');

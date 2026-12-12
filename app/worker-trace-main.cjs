// Input trace launcher (14 Nov 2026, aim jerk investigation). Starts Worker Test exactly as
// "Start Test Game - Worker Test.cmd" does, plus one hotkey: F10 records 6 s of Chromium's trace (mouse input
// events, browser / GPU / page / worker threads) to test-data/input-traces/<time>.json. Nothing else changes.
// style-probe-v1: F10 first runs a 3 s page check (<time>-style-probe.json), then the 6 s trace.
// Read a trace with: node --max-old-space-size=8192 previews/input-trace/read-trace.cjs [file]
"use strict";
const { app, globalShortcut, contentTracing, BrowserWindow } = require("electron");
const fs = require("node:fs"), path = require("node:path");

const OUT = path.join(__dirname, "..", "test-data", "input-traces");
// 6 s keeps the file around 150-250 MB (a synthetic 3 s test with more categories was 105 MB).
const SECONDS = 6;
// style-probe-v1: invalidationTracking names the elements each style recalc touches.
const CATEGORIES = ["input", "latencyInfo", "toplevel", "benchmark", "viz", "gpu", "renderer.scheduler", "devtools.timeline", "disabled-by-default-devtools.timeline.invalidationTracking"];
const PROBE_SECONDS = 3;
let busy = false;

// style-probe-v1: runs in the game page for PROBE_SECONDS and returns which elements had style / class /
// attribute / text changes (per second), plus every running CSS animation or transition.
const PROBE = `new Promise((done) => {
  const name = (el) => { if (!el || el.nodeType !== 1) return String(el && el.nodeName); let s = el.tagName.toLowerCase();
    if (el.id) s += "#" + el.id; const c = typeof el.className === "string" ? el.className : el.getAttribute("class") || "";
    if (c.trim()) s += "." + c.trim().split(/\\s+/).slice(0, 4).join("."); const p = el.parentElement;
    let pc = p && (typeof p.className === "string" ? p.className : "") || ""; return (p ? p.tagName.toLowerCase() + (pc.trim() ? "." + pc.trim().split(/\\s+/)[0] : "") + " > " : "") + s; };
  const counts = new Map(), values = new Map();
  const add = (k, v) => { counts.set(k, (counts.get(k) || 0) + 1); if (v !== undefined) { const s = values.get(k) || new Set(); if (s.size < 4) s.add(String(v).slice(0, 120)); values.set(k, s); } };
  const mo = new MutationObserver((list) => { for (const m of list) {
    if (m.type === "attributes") add(name(m.target) + " [" + m.attributeName + "]", m.target.getAttribute(m.attributeName));
    else if (m.type === "characterData") add(name(m.target.parentElement) + " [text]");
    else add(name(m.target) + " [children +" + m.addedNodes.length + " -" + m.removedNodes.length + "]");
  } });
  mo.observe(document, { subtree: true, attributes: true, characterData: true, childList: true });
  const anim = () => document.getAnimations().map((a) => ({ target: name(a.effect && a.effect.target), kind: a.constructor.name,
    name: a.animationName || a.transitionProperty || a.id || "", state: a.playState,
    iterations: a.effect && a.effect.getTiming ? String(a.effect.getTiming().iterations) : "" }));
  const before = anim();
  let sheets = 0, rules = 0; for (const s of document.styleSheets) { sheets++; try { rules += s.cssRules.length; } catch {} }
  setTimeout(() => { mo.disconnect(); const secs = ${PROBE_SECONDS};
    const rows = [...counts].sort((a, b) => b[1] - a[1]).map(([k, n]) => ({ perSecond: +(n / secs).toFixed(1), change: k, sample: [...(values.get(k) || [])] }));
    done({ url: location.href, elements: document.getElementsByTagName("*").length, sheets, rules, changes: rows, animationsAtStart: before, animationsAtEnd: anim() });
  }, ${PROBE_SECONDS} * 1000);
})`;

async function probe(stamp) {
  const results = [];
  for (const w of BrowserWindow.getAllWindows()) {
    if (w.isDestroyed()) continue;
    try { results.push(await w.webContents.executeJavaScript(PROBE, true)); }
    catch (err) { results.push({ error: String(err && err.message || err) }); }
  }
  const file = path.join(OUT, stamp + "-style-probe.json");
  fs.writeFileSync(file, JSON.stringify(results, null, 1));
  console.log(`STYLE PROBE: saved ${file}`);
}

function title(text) {
  for (const w of BrowserWindow.getAllWindows()) {
    if (w.isDestroyed()) continue;
    if (!w.__aimTitle) w.__aimTitle = w.getTitle();
    w.setTitle(text ? `${w.__aimTitle} - ${text}` : w.__aimTitle);
  }
}

async function record() {
  if (busy) return;
  busy = true;
  try {
    fs.mkdirSync(OUT, { recursive: true });
    // style-probe-v1: 3 s page check first (kept out of the trace so it does not add page work to it).
    title(`STYLE CHECK ${PROBE_SECONDS}s`);
    await probe(new Date().toISOString().replace(/[:.]/g, "-"));
    await contentTracing.startRecording({ included_categories: CATEGORIES, excluded_categories: ["*"] });
    title(`TRACE RECORDING ${SECONDS}s`);
    console.log(`INPUT TRACE: recording ${SECONDS} s`);
    await new Promise((r) => setTimeout(r, SECONDS * 1000));
    const file = path.join(OUT, new Date().toISOString().replace(/[:.]/g, "-") + ".json");
    await contentTracing.stopRecording(file);
    title("trace saved");
    console.log(`INPUT TRACE: saved ${file}`);
    setTimeout(() => title(""), 4000);
  } catch (err) {
    console.log(`INPUT TRACE: ${err && err.stack || err}`);
    title("trace failed");
  } finally {
    busy = false;
  }
}

app.whenReady().then(() => {
  // F10 is not a game key by default; the shortcut only exists while this launcher runs.
  if (!globalShortcut.register("F10", () => { record(); })) console.log("INPUT TRACE: F10 could not be registered");
});
app.on("will-quit", () => globalShortcut.unregisterAll());

require("./worker-test-main.cjs");

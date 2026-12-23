/* sens-finder-v1: Sens Finder overlay (lobby Tools > Sens finder).
   A guided sensitivity calibration with the mouse captured (pointer lock, raw input when the browser
   allows it): five sensitivity levels around the player's current one, each with a flick test and a
   tracking test, then the best levels are re-tested and scored (see sens-finder-core.js).
   Everything stays on this PC: the result is saved in localStorage ("es-sens-finder-v1"), and applying
   a sensitivity changes the trainer only (window.__aimTools.setSens). */
(() => {
  if (window.__aimSensFinder) return;
  const Core = window.AimSensFinderCore;
  if (!Core) { console.error("SENS FINDER: sens-finder-core.js is not loaded"); return; }

  const STORAGE_KEY = "es-sens-finder-v1";
  const DPI_KEY = "es-mouse-dpi";
  const FOV_H = 103; // VALORANT's horizontal FOV (degrees)
  const RAD = Math.PI / 180;

  // Trial sizes. Everything a trial needs is here; window.__aimSensFinderConfig can shorten it for the
  // test harness (never set in the real app).
  const DEFAULTS = {
    stage1FlickTargets: 11, stage1TrackMs: 9000,
    stage2FlickTargets: 15, stage2TrackMs: 11000,
    firstCountdown: 2.6, nextCountdown: 2.0, stageBreakExtra: 0.9,
    flickTimeoutMs: 5000,
  };
  const CFG = Object.assign({}, DEFAULTS, window.__aimSensFinderConfig || {});

  const STYLE = `
.sf-root{position:fixed;inset:0;z-index:2147483200;background:
  radial-gradient(1100px 520px at 50% -8%,rgba(255,70,85,.10),transparent 62%),
  repeating-linear-gradient(0deg,rgba(255,255,255,.022) 0 1px,transparent 1px 56px),
  repeating-linear-gradient(90deg,rgba(255,255,255,.022) 0 1px,transparent 1px 56px),
  linear-gradient(180deg,#0b0e14 0%,#07090d 100%);
  color:#f4f5f7;font-family:"Bahnschrift","DIN Alternate","Segoe UI",system-ui,sans-serif;
  -webkit-user-select:none;user-select:none;overflow:hidden;cursor:default;text-align:left}
.sf-root *,.sf-root *::before,.sf-root *::after{box-sizing:border-box}
.sf-root [hidden]{display:none!important}
.sf-root button{font-family:inherit}
.sf-canvas{position:absolute;inset:0;width:100%;height:100%;display:none}
.sf-root.is-play .sf-canvas{display:block}
.sf-root.is-play{background:#07090d}
.sf-kbd,.sf-root kbd{display:inline-block;border:1px solid #343b4a;background:#171b23;padding:1px 6px 2px;border-radius:3px;font:inherit;font-size:11px;font-weight:700;color:#d6d9df;letter-spacing:.04em}

/* ---- HUD over the arena ---- */
.sf-hud{position:absolute;inset:0;pointer-events:none;padding:24px 32px;display:flex;justify-content:space-between;align-items:flex-start;gap:18px;z-index:2}
.sf-hud-left{min-width:190px}
.sf-logo{display:flex;align-items:center;gap:9px;font-weight:800;font-style:italic;letter-spacing:.09em;text-transform:uppercase;font-size:15px;line-height:1}
.sf-logo i{display:block;width:5px;height:15px;background:#ff4655;transform:skewX(-16deg)}
.sf-logo span{color:#8c95a3;font-weight:700}
.sf-trial-label{margin-top:9px;font-size:11.5px;letter-spacing:.15em;text-transform:uppercase;color:#7d8694;font-weight:700}
.sf-hud-mid{text-align:center;min-width:280px;margin-top:0}
.sf-task-chip{display:flex;gap:10px;justify-content:center;align-items:baseline}
.sf-task-name{font-size:14px;font-weight:800;font-style:italic;letter-spacing:.13em;text-transform:uppercase;color:#fff}
.sf-task-count{font-size:12px;color:#9aa1ae;font-weight:600;letter-spacing:.04em}
.sf-bar{height:3px;background:rgba(255,255,255,.1);margin:8px auto;width:260px;max-width:44vw;overflow:hidden}
.sf-bar i{display:block;height:100%;width:0%;background:#ff4655;transition:width .08s linear}
.sf-task-hint{font-size:12px;color:#9aa1ae;letter-spacing:.04em}
.sf-hud-right{font-size:11px;letter-spacing:.13em;text-transform:uppercase;color:#7d8694;font-weight:700;padding-top:3px;white-space:nowrap}

/* ---- countdown card ---- */
.sf-countdown{position:absolute;left:50%;top:50%;transform:translate(-50%,-50%);z-index:3;width:min(680px,90vw);padding:26px 34px 22px;text-align:center;pointer-events:none;
  background:rgba(9,11,15,.9);border:1px solid rgba(255,255,255,.08);border-top:2px solid #ff4655;box-shadow:0 30px 90px rgba(0,0,0,.6)}
.sf-cd-stage{display:inline-block;font-size:11px;font-weight:800;letter-spacing:.2em;text-transform:uppercase;color:#ff6b77;padding:5px 12px 4px;border:1px solid rgba(255,70,85,.35);background:rgba(255,70,85,.09)}
.sf-cd-sens{margin-top:14px;font-size:clamp(58px,8vw,98px);line-height:.95;font-weight:800;font-style:italic;font-stretch:75%;letter-spacing:-.01em;color:#fff}
.sf-cd-mult{margin-top:6px;font-size:15px;color:#c3c8d2;font-weight:600;letter-spacing:.04em}
.sf-cd-mult b{color:#ff6b77;font-weight:800}
.sf-cd-last{margin-top:13px;padding-top:11px;border-top:1px solid rgba(255,255,255,.08);font-size:12.5px;color:#9aa1ae;line-height:1.45}
.sf-cd-last b{color:#fff;font-weight:700}
.sf-cd-last i{font-style:normal;color:#ff6b77;font-weight:800}
.sf-cd-task{margin-top:18px;font-size:21px;font-weight:800;font-style:italic;letter-spacing:.09em;text-transform:uppercase;color:#fff}
.sf-cd-hint{margin-top:7px;font-size:13.5px;color:#9aa1ae;line-height:1.45}
.sf-cd-num{margin-top:12px;font-size:46px;font-weight:800;font-style:italic;color:#ff4655;line-height:1;min-height:46px}

/* ---- pause card ---- */
.sf-pause{position:absolute;inset:0;z-index:6;background:rgba(5,7,10,.78);display:flex;align-items:center;justify-content:center;padding:20px}
.sf-card{background:#10131a;border:1px solid #272d39;border-top:2px solid #ff4655;padding:26px 30px 26px;width:min(470px,92vw);box-shadow:0 24px 80px rgba(0,0,0,.6)}
.sf-pause h2{margin:10px 0 8px;font-size:30px;line-height:1;font-weight:800;font-style:italic;font-stretch:75%;text-transform:uppercase}
.sf-pause p{margin:0;color:#b8bec9;font-size:13.5px;line-height:1.55}
.sf-pause .sf-actions{margin-top:20px}

/* ---- side panels (intro / results) ---- */
.sf-panel{position:absolute;inset:0;z-index:4;display:flex;overflow-y:auto;padding:30px 22px}
.sf-panel-inner{width:min(980px,100%);margin:auto;background:linear-gradient(180deg,#12161e 0%,#0d1017 100%);border:1px solid #232a36;border-top:3px solid #ff4655;padding:30px 36px 28px;box-shadow:0 32px 100px rgba(0,0,0,.6);outline:none}
.sf-canvas{outline:none}
.sf-topline{display:flex;justify-content:space-between;align-items:center;gap:16px}
.sf-kicker{font-size:11.5px;font-weight:800;letter-spacing:.22em;text-transform:uppercase;color:#ff6b77}
.sf-x{width:34px;height:34px;flex:none;background:transparent;border:1px solid #2c3342;color:#9aa1ae;cursor:pointer;font-size:14px;line-height:1;transition:color .12s,border-color .12s}
.sf-x:hover{color:#fff;border-color:#ff4655}
.sf-panel h1{margin:12px 0 9px;font-size:clamp(32px,4.3vw,50px);line-height:.97;font-weight:800;font-style:italic;font-stretch:75%;text-transform:uppercase;letter-spacing:-.005em;color:#fff}
.sf-lead{margin:0;color:#b8bec9;font-size:14.5px;line-height:1.55;max-width:740px}
.sf-settings{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:9px;margin:20px 0 4px}
.sf-field{background:#0b0e14;border:1px solid #222936;padding:10px 14px 11px;display:flex;flex-direction:column;gap:3px;min-width:0}
.sf-field span{font-size:10.5px;font-weight:700;letter-spacing:.15em;text-transform:uppercase;color:#7d8694}
.sf-field b{font-size:25px;font-weight:800;font-style:italic;font-stretch:75%;color:#fff;line-height:1.15;white-space:nowrap}
.sf-field input{background:transparent;border:0;border-bottom:1px solid #343b4a;color:#fff;font:inherit;font-size:25px;font-weight:800;font-style:italic;font-stretch:75%;padding:0 0 1px;width:100%;outline:none;border-radius:0;-webkit-user-select:text;user-select:text;appearance:textfield;-moz-appearance:textfield}
.sf-field input::-webkit-outer-spin-button,.sf-field input::-webkit-inner-spin-button{-webkit-appearance:none;margin:0}
.sf-field input:focus{border-bottom-color:#ff4655}
.sf-cols{display:grid;grid-template-columns:1.12fr 1fr;gap:26px;margin-top:20px}
.sf-panel h3{margin:0 0 9px;font-size:11.5px;font-weight:800;letter-spacing:.19em;text-transform:uppercase;color:#ff6b77}
.sf-steps{margin:0;padding:0;list-style:none;counter-reset:sfstep;display:flex;flex-direction:column;gap:8px}
.sf-steps li{counter-increment:sfstep;position:relative;padding-left:33px;font-size:13.5px;line-height:1.5;color:#c3c8d2}
.sf-steps li::before{content:counter(sfstep);position:absolute;left:0;top:0;width:22px;height:22px;display:flex;align-items:center;justify-content:center;background:rgba(255,70,85,.14);border:1px solid rgba(255,70,85,.36);color:#ff6b77;font-weight:800;font-size:12px;font-style:italic}
.sf-steps b{color:#fff;font-weight:700}
.sf-tips{margin:0;padding:0;list-style:none;display:flex;flex-direction:column;gap:7px}
.sf-tips li{position:relative;padding-left:15px;font-size:13.5px;line-height:1.5;color:#c3c8d2}
.sf-tips li::before{content:"";position:absolute;left:0;top:8px;width:5px;height:5px;background:#ff4655;transform:skewX(-16deg)}
.sf-actions{display:flex;align-items:center;gap:9px;margin-top:22px;flex-wrap:wrap}
.sf-actions-end{justify-content:flex-end}
.sf-note{margin-right:auto;font-size:12px;color:#7d8694;max-width:390px;line-height:1.5}
.sf-btn{appearance:none;-webkit-appearance:none;background:#171b23;color:#e8eaee;border:1px solid #2c3342;padding:11px 17px;font-size:12.5px;font-weight:700;letter-spacing:.08em;text-transform:uppercase;cursor:pointer;transition:background .12s,border-color .12s,color .12s,transform .1s;line-height:1.2}
.sf-btn:hover{background:#1f2531;border-color:#3d4658}
.sf-btn:active{transform:translateY(1px)}
.sf-btn:focus-visible{outline:2px solid #ff6b77;outline-offset:2px}
.sf-btn-primary{background:#ff4655;border-color:#ff4655;color:#fff}
.sf-btn-primary:hover{background:#ff5d6a;border-color:#ff5d6a}
.sf-btn-ghost{background:transparent}
.sf-btn-lg{padding:13px 23px;font-size:13px}
.sf-btn[disabled]{opacity:.55;cursor:default}
.sf-status{margin-top:12px;font-size:13px;color:#9aa1ae;line-height:1.45;min-height:18px}
.sf-status.is-good{color:#58e08f}
.sf-status.is-bad{color:#ff6b77}

/* ---- results ---- */
.sf-result-label{font-size:11.5px;font-weight:800;letter-spacing:.19em;text-transform:uppercase;color:#7d8694;margin-top:16px}
.sf-big{font-size:clamp(62px,8.4vw,104px);line-height:.92;font-weight:800;font-style:italic;font-stretch:75%;letter-spacing:-.01em;color:#fff;margin-top:2px}
.sf-big small{display:inline-block;vertical-align:middle;margin-left:14px;font-size:15px;font-style:normal;font-stretch:normal;font-weight:700;letter-spacing:.08em;color:#ff6b77;text-transform:uppercase}
.sf-result-head{display:flex;align-items:flex-end;justify-content:space-between;gap:18px;flex-wrap:wrap}
.sf-chips{display:flex;gap:7px;flex-wrap:wrap;padding-bottom:6px}
.sf-chip{padding:7px 10px 6px;border:1px solid #2c3342;background:#0b0e14;font-size:10.5px;font-weight:700;letter-spacing:.13em;text-transform:uppercase;color:#8c95a3;white-space:nowrap}
.sf-chip b{color:#fff;font-weight:800}
.sf-chip.is-high b{color:#58e08f}.sf-chip.is-medium b{color:#ffb454}.sf-chip.is-low b{color:#ff6b77}
.sf-verdict{margin:12px 0 0;font-size:14px;line-height:1.55;color:#c3c8d2;max-width:780px}
.sf-verdict b{color:#fff}
.sf-tiles{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:9px;margin-top:16px}
.sf-tile{background:#0b0e14;border:1px solid #222936;padding:11px 14px 12px;min-width:0}
.sf-tile span{display:block;font-size:10.5px;font-weight:700;letter-spacing:.15em;text-transform:uppercase;color:#7d8694}
.sf-tile b{display:block;font-size:27px;font-weight:800;font-style:italic;font-stretch:75%;line-height:1.15;margin-top:2px;color:#fff}
.sf-tile small{display:block;font-size:11.5px;color:#8f98a6;margin-top:3px;line-height:1.4}
.sf-chart-wrap{margin-top:16px;background:#0b0e14;border:1px solid #222936;padding:14px 18px 10px}
.sf-chart-head{display:flex;justify-content:space-between;align-items:baseline;gap:14px;flex-wrap:wrap}
.sf-chart-head h3{margin:0;color:#d6d9df}
.sf-legend{display:flex;gap:14px;font-size:11px;color:#9aa1ae;letter-spacing:.05em;white-space:nowrap}
.sf-legend i{display:inline-block;width:9px;height:9px;margin-right:5px;vertical-align:-1px}
.sf-chart-scroll{overflow-x:auto;margin-top:8px;padding-top:8px}
.sf-plot{position:relative;min-width:560px}
.sf-gridlines{position:absolute;left:0;right:0;top:8px;height:150px;pointer-events:none}
.sf-gridlines i{position:absolute;left:0;right:0;border-top:1px dashed rgba(255,255,255,.07);height:0}
.sf-gridlines i em{position:absolute;right:0;top:-15px;font-size:10px;font-style:normal;color:#5c6675;font-weight:600}
.sf-bars{position:relative;display:flex;align-items:flex-start;gap:8px;padding-top:22px}
.sf-bar-col{flex:1;display:flex;flex-direction:column;align-items:center;min-width:0;position:relative}
.sf-bar-val{height:18px;line-height:18px;font-size:12px;font-weight:800;color:#9aa1ae}
.sf-cbar{height:150px;width:min(46px,70%);display:flex;flex-direction:column-reverse;align-items:stretch;justify-content:flex-start;background:rgba(255,255,255,.028)}
.sf-cbar i{display:block;width:100%}
.sf-cbar-track{background:linear-gradient(180deg,#c08b4d,#9c6c36)}
.sf-cbar-flick{background:linear-gradient(180deg,#ff5c6a,#dd3746)}
.sf-bar-col.is-pick .sf-cbar{outline:1px solid rgba(255,70,85,.65);outline-offset:3px}
.sf-bar-col.is-pick .sf-bar-val{color:#fff}
.sf-pick-tag{position:absolute;top:-19px;left:50%;transform:translateX(-50%);background:#ff4655;color:#fff;font-size:9.5px;font-weight:800;letter-spacing:.15em;padding:3px 6px 2px;white-space:nowrap;line-height:1.2}
.sf-bar-lab{margin-top:8px;height:17px;line-height:17px;font-size:12.5px;font-weight:800;font-style:italic;color:#d6d9df;white-space:nowrap}
.sf-bar-sub{margin-top:2px;font-size:11px;color:#7d8694;white-space:nowrap}
.sf-bar-col.is-pick .sf-bar-lab{color:#fff}
.sf-chart-foot{margin:10px 0 0;font-size:11.5px;color:#7d8694;line-height:1.45}
.sf-peaks{margin:7px 0 0;font-size:12px;color:#9aa1ae;line-height:1.45}
.sf-peaks b{color:#fff;font-weight:700}
.sf-actions [data-sf-apply-slot]{display:contents}

@media (max-width:860px){
  .sf-panel-inner{padding:24px 22px 22px}
  .sf-settings{grid-template-columns:repeat(2,minmax(0,1fr))}
  .sf-cols{grid-template-columns:1fr;gap:18px}
  .sf-tiles{grid-template-columns:repeat(2,minmax(0,1fr))}
  .sf-hud-right{display:none}
  .sf-note{max-width:none;flex-basis:100%;margin-bottom:4px}
}
`;

  let state = initialState();

  function initialState() {
    return {
      root: null, canvas: null, ctx: null, el: {},
      phase: "closed", // closed | intro | countdown | trial | results
      locked: false, lockPending: false, lockTimer: 0, raf: 0, lastFrameNow: 0, lastTickNow: 0,
      w: 0, h: 0, dpr: 1,
      currentSens: 0.4, dpi: 800, rng: Math.random,
      session: null, cam: { yaw: 0, pitch: 0 }, task: null,
      countdown: { left: 0, item: null, note: "" }, trialTime: 0,
      effects: { hitAt: 0, missAt: 0, goAt: 0 },
      audio: null, lastSaved: null, viewing: null, prevFocus: null,
      lastHudLabel: "", lastHudCount: "", lastCountNum: null,
      listeners: [],
    };
  }

  // ---------- small helpers ----------
  const numOr = (v, fallback) => (typeof v === "number" && Number.isFinite(v) ? v : fallback);
  const pct = (v) => (typeof v === "number" && Number.isFinite(v) ? Math.round(v * 100) + "%" : "\u2013");
  const multText = (m) => (Math.abs(m - 1) < 0.005 ? "current" : Core.formatMult(m));
  function hide(el, off) { if (el) el.hidden = !!off; }
  function focusEl(el) { try { el?.focus?.({ preventScroll: true }); } catch {} }
  // Bubble-phase stop on the overlay: our own buttons/inputs already handled the key, the lobby must not.
  function stopAtRoot(event) { event.stopPropagation(); }
  function readDpi() {
    let dpi = 800;
    try { dpi = parseInt(localStorage.getItem(DPI_KEY), 10) || 800; } catch {}
    return dpi >= 100 && dpi <= 32000 ? dpi : 800;
  }
  function writeDpi(dpi) { try { localStorage.setItem(DPI_KEY, String(Math.round(dpi))); } catch {} }
  function readCurrentSens() {
    try {
      const fromTools = window.__aimTools?.currentSens?.();
      if (typeof fromTools === "number" && Number.isFinite(fromTools) && fromTools > 0) {
        return Core.clamp(Math.round(fromTools * 1000) / 1000, Core.MIN_SENS, Core.MAX_SENS);
      }
    } catch {}
    for (const pick of [
      () => parseFloat(document.querySelector(".hall-sens input")?.value),
      () => parseFloat(localStorage.getItem("al-sensitivity-v1")),
    ]) {
      try { const v = pick(); if (Number.isFinite(v) && v > 0) return Core.clamp(Math.round(v * 1000) / 1000, Core.MIN_SENS, Core.MAX_SENS); } catch {}
    }
    return 0.4;
  }
  function loadSaved() {
    try { return Core.sanitizeSaved(JSON.parse(localStorage.getItem(STORAGE_KEY))); } catch { return null; }
  }
  function saveResult(saved) {
    try { localStorage.setItem(STORAGE_KEY, JSON.stringify(saved)); } catch {}
  }
  function applySens(value) {
    try {
      const tools = window.__aimTools;
      if (tools && typeof tools.setSens === "function") return !!tools.setSens(value);
    } catch {}
    return false;
  }

  // ---------- audio (tiny synth; no assets) ----------
  function audioInit() {
    if (state.audio) return;
    try { const AC = window.AudioContext || window.webkitAudioContext; if (AC) state.audio = new AC(); } catch { state.audio = null; }
  }
  function tone(freq, at, dur, peak, type) {
    const ac = state.audio; if (!ac) return;
    try {
      const t = ac.currentTime + at;
      const osc = ac.createOscillator(), gain = ac.createGain();
      osc.type = type || "sine"; osc.frequency.setValueAtTime(freq, t);
      gain.gain.setValueAtTime(0.0001, t);
      gain.gain.exponentialRampToValueAtTime(peak, t + 0.008);
      gain.gain.exponentialRampToValueAtTime(0.0001, t + Math.max(0.03, dur));
      osc.connect(gain); gain.connect(ac.destination);
      osc.start(t); osc.stop(t + Math.max(0.04, dur) + 0.03);
      osc.onended = () => { try { gain.disconnect(); } catch {} };
    } catch {}
  }
  function sfx(kind) {
    const ac = state.audio; if (!ac) return;
    try { if (ac.state === "suspended") ac.resume(); } catch {}
    if (kind === "hit") { tone(1480, 0, 0.05, 0.075, "sine"); tone(2140, 0.035, 0.055, 0.06, "sine"); }
    else if (kind === "miss") { tone(170, 0, 0.06, 0.05, "triangle"); }
    else if (kind === "tick") { tone(720, 0, 0.055, 0.045, "sine"); }
    else if (kind === "go") { tone(1040, 0, 0.14, 0.065, "sine"); }
    else if (kind === "done") { tone(880, 0, 0.09, 0.05, "sine"); tone(1320, 0.085, 0.12, 0.05, "sine"); }
    else if (kind === "finish") { tone(660, 0, 0.3, 0.05, "sine"); tone(880, 0.06, 0.32, 0.05, "sine"); tone(1320, 0.12, 0.4, 0.055, "sine"); }
  }

  // ---------- DOM: intro ----------
  function introHtml() {
    const cur = state.currentSens, dpi = state.dpi;
    const saved = state.lastSaved;
    return `<div class="sf-panel-inner sf-intro-inner" tabindex="-1">
      <div class="sf-topline"><span class="sf-kicker">Sens finder</span><button type="button" class="sf-x" data-sf-act="close" aria-label="Close">\u2715</button></div>
      <h1>Find your best sensitivity</h1>
      <p class="sf-lead">A guided calibration: flick and tracking trials at several sensitivity levels, scored against each other. About 4 minutes, mouse captured. Nothing leaves your PC.</p>
      <div class="sf-settings">
        <label class="sf-field"><span>Trainer sensitivity</span><b data-sf-out="cur">${Core.formatSens(cur)}</b></label>
        <label class="sf-field"><span>Mouse DPI</span><input class="sf-dpi" data-sf-dpi type="number" inputmode="numeric" min="100" max="32000" step="50" value="${dpi}" autocomplete="off" spellcheck="false"></label>
        <div class="sf-field"><span>eDPI</span><b data-sf-out="edpi">${Math.round(Core.eDPI(cur, dpi))}</b></div>
        <div class="sf-field"><span>cm / 360\u00b0</span><b data-sf-out="cm">${Core.cm360(cur, dpi).toFixed(1)}</b></div>
      </div>
      <div class="sf-cols">
        <div>
          <h3>How it works</h3>
          <ol class="sf-steps">
            <li><b>Stage 1 \u00b7 five levels.</b> 0.6\u00d7 to 1.6\u00d7 of your current sensitivity, in random order.</li>
            <li><b>Every level:</b> a flick test (${CFG.stage1FlickTargets} targets) and a tracking test (${(CFG.stage1TrackMs / 1000).toFixed(0)} s) with your mouse captured.</li>
            <li><b>Stage 2 \u00b7 refine.</b> Your best level and its neighbours come back for longer trials.</li>
            <li><b>Result.</b> Scores combine accuracy, first-shot hits, flick speed, overshoot and time on target.</li>
          </ol>
        </div>
        <div>
          <h3>For a clean result</h3>
          <ul class="sf-tips">
            <li>Same mouse, grip and desk space as when you play.</li>
            <li>Windows pointer speed at the default (6/11) and \u201cEnhance pointer precision\u201d off.</li>
            <li>Your mouse is captured raw when Windows allows it. <span class="sf-kbd">Esc</span> pauses any time.</li>
            <li>Warm up your hand first \u2014 the first targets are always a little slow.</li>
          </ul>
        </div>
      </div>
      <div class="sf-actions sf-actions-end">
        <span class="sf-note">Applying changes the trainer's sensitivity only \u2014 never VALORANT or any other game.</span>
        <button type="button" class="sf-btn sf-btn-ghost" data-sf-act="close">Close</button>
        ${saved ? `<button type="button" class="sf-btn sf-btn-ghost" data-sf-act="view-last" title="Open your last calibration result">Last result \u00b7 ${Core.formatSens(saved.recommendedSens)}</button>` : ""}
        <button type="button" class="sf-btn sf-btn-primary sf-btn-lg" data-sf-act="start">Start calibration</button>
      </div>
    </div>`;
  }
  function refreshIntroNumbers() {
    if (!state.el.intro) return;
    const cur = state.currentSens, dpi = state.dpi;
    const set = (name, text) => { const el = state.el.intro.querySelector(`[data-sf-out="${name}"]`); if (el) el.textContent = text; };
    set("cur", Core.formatSens(cur));
    set("edpi", String(Math.round(Core.eDPI(cur, dpi))));
    set("cm", Core.cm360(cur, dpi).toFixed(1));
  }

  // ---------- DOM: results ----------
  const CONF_WORD = { high: "High", medium: "Medium", low: "Low" };
  function verdictText(saved, changed) {
    const rec = saved.recommendedSens, cur = saved.currentSens;
    const margin = numOr(saved.margin, 0);
    const pts = Math.abs(margin).toFixed(Math.abs(margin) < 1 ? 2 : 1);
    if (saved.keptCurrent) {
      return `The top levels finished within ${pts} points of each other, and <b>your current ${Core.formatSens(cur)} is right there with them</b>. Keeping it avoids chasing noise today \u2014 retest when you are warmed up.`;
    }
    if (!changed) {
      return "<b>Your current sensitivity came out on top.</b> Nothing to change \u2014 it beat the neighbouring levels on today's tests.";
    }
    const dir = rec > cur ? "higher" : "lower";
    if (saved.confidence === "high") {
      return `<b>A clear step ${dir}.</b> The recommended level finished ${pts} points ahead of the next one across flicks and tracking.` +
        (saved.interpolated ? " The best score sat between two tested levels, so the exact number is interpolated." : "");
    }
    if (saved.confidence === "medium") {
      return `It edged out the next level by ${pts} points \u2014 a real but small margin. ` +
        (saved.interpolated ? "The peak sat between tested levels, so the exact number is interpolated. " : "") +
        "Give it a few days and retest before committing.";
    }
    return `The top levels were within ${pts} points of each other, but the best one is clearly ahead of your current sensitivity. Treat the number as a hint and retest when you are warmed up.`;
  }
  // What sits where the Apply button goes: the button when the trainer is on a different
  // sensitivity than the recommendation (so a saved result stays truthful if the trainer changed
  // since), or a note when it is already there.
  function applySlotHtml(saved) {
    const rec = saved.recommendedSens;
    if (Math.abs(rec - readCurrentSens()) >= 0.0005) {
      return `<button type="button" class="sf-btn sf-btn-primary sf-btn-lg" data-sf-act="apply">Use ${Core.formatSens(rec)} in the trainer</button>`;
    }
    return `<span class="sf-note" style="flex:1">${saved.applied ? "Applied to the trainer \u2713 \u2014 it is already on this sensitivity." : "The trainer is already on this sensitivity. Copy the number to VALORANT if you want the same feel there."}</span>`;
  }
  function resultsHtml(saved, fresh) {
    const rec = saved.recommendedSens, cur = saved.currentSens, dpi = saved.dpi;
    const changed = Math.abs(rec - cur) >= 0.0005;
    const mult = rec / cur;
    const aggs = saved.aggregates.slice().sort((a, b) => a.mult - b.mult);
    const best = saved.aggregates.slice().sort((a, b) => b.total - a.total)[0];
    const b = best.breakdown || {};
    const conf = CONF_WORD[saved.confidence] || "Low";
    const title = fresh ? "Sens finder \u00b7 Result" : "Sens finder \u00b7 Last result \u00b7 " + new Date(saved.at).toLocaleDateString();
    const moved = saved.interpolated || saved.keptCurrent;
    const pickTag = moved ? "TOP TESTED" : "PICKED";
    // The current sensitivity's own aggregate (the 1.00x level), for explaining a kept result.
    const curAgg = aggs.find((a) => Math.abs(a.sens - cur) < 0.001) || aggs.find((a) => Math.abs(a.mult - 1) < 0.001) || null;
    const curGap = curAgg ? Math.max(0, numOr(best.total, 0) - numOr(curAgg.total, 0)) : null;
    // Where flick and tracking each peak on their own (only reported when that task's profile is clear).
    const peaks = Core.taskOptima(saved.aggregates, cur);
    const peakBits = [];
    if (peaks.flick) peakBits.push(`flick alone peaks near <b>${Core.formatSens(peaks.flick.sens)}</b> (${Core.formatMult(peaks.flick.mult)})`);
    if (peaks.track) peakBits.push(`tracking near <b>${Core.formatSens(peaks.track.sens)}</b> (${Core.formatMult(peaks.track.mult)})`);
    const bars = aggs.map((a) => {
      const pick = best && a.sens === best.sens;
      const trackH = Core.clamp(Core.TRACK_WEIGHT * numOr(a.track, 0), 0, 100);
      const flickH = Core.clamp(Core.FLICK_WEIGHT * numOr(a.flick, 0), 0, 100);
      const tip = `${Core.formatSens(a.sens)} (${Core.formatMult(a.sens / cur)}) \u00b7 score ${Math.round(numOr(a.total, 0))} \u00b7 flick ${Math.round(numOr(a.flick, 0))} \u00b7 tracking ${Math.round(numOr(a.track, 0))} \u00b7 ${a.trials} run${a.trials > 1 ? "s" : ""}`;
      return `<div class="sf-bar-col${pick ? " is-pick" : ""}" title="${tip}">
        ${pick ? `<span class="sf-pick-tag">${pickTag}</span>` : ""}
        <div class="sf-bar-val">${Math.round(numOr(a.total, 0))}</div>
        <div class="sf-cbar"><i class="sf-cbar-track" style="height:${trackH.toFixed(1)}%"></i><i class="sf-cbar-flick" style="height:${flickH.toFixed(1)}%"></i></div>
        <div class="sf-bar-lab">${Core.formatMult(a.sens / cur)}</div>
        <div class="sf-bar-sub">${Core.formatSens(a.sens)} \u00b7 ${a.trials} run${a.trials > 1 ? "s" : ""}</div>
      </div>`;
    }).join("");
    const verdict = verdictText(saved, changed);
    const gapText = (curGap == null ? 0 : curGap).toFixed(1);
    let delta;
    if (saved.keptCurrent) {
      delta = curGap != null && curGap > 0.05
        ? `Your current <b>${Core.formatSens(cur)}</b> kept \u2014 the top tested level (${Core.formatSens(best.sens)}) was only ${gapText} points ahead`
        : `Your current <b>${Core.formatSens(cur)}</b> kept \u2014 the top levels were within ${ptsOf(saved.margin)} points of each other`;
    } else if (changed) {
      delta = `Your current <b>${Core.formatSens(cur)}</b> \u2192 recommended <b>${Core.formatSens(rec)}</b> (${Core.formatMult(mult)}${rec > cur ? " up" : " down"})`;
    } else {
      delta = `Same as your current sensitivity <b>${Core.formatSens(cur)}</b>`;
    }
    let footNote = "";
    if (saved.interpolated) footNote = " The recommended number is interpolated between tested levels, next to the top tested level.";
    else if (saved.keptCurrent) footNote = " The top bar is marked TOP TESTED; the recommendation keeps your current sensitivity because it is within noise of that level.";
    return `<div class="sf-panel-inner sf-results-inner" tabindex="-1">
      <div class="sf-topline"><span class="sf-kicker">${title}</span><button type="button" class="sf-x" data-sf-act="close" aria-label="Close">\u2715</button></div>
      <div class="sf-result-head">
        <div>
          <div class="sf-result-label">Recommended sensitivity</div>
          <div class="sf-big">${Core.formatSens(rec)}${changed ? `<small>${Core.formatMult(mult)}</small>` : `<small>keep</small>`}</div>
          <div class="sf-lead" style="margin-top:8px;font-size:13.5px">${delta}</div>
        </div>
        <div class="sf-chips">
          <span class="sf-chip is-${saved.confidence}">Confidence <b>${conf}</b></span>
          <span class="sf-chip">eDPI <b>${Math.round(Core.eDPI(rec, dpi))}</b></span>
          <span class="sf-chip">cm/360 <b>${Core.cm360(rec, dpi).toFixed(1)}</b></span>
          <span class="sf-chip">@ <b>${dpi} DPI</b></span>
        </div>
      </div>
      <p class="sf-verdict">${verdict}</p>
      <div class="sf-tiles">
        <div class="sf-tile"><span>Flick score \u00b7 55%</span><b>${Math.round(numOr(best.flick, 0))}</b><small>${pct(b.accuracy)} accuracy \u00b7 ${pct(b.firstShot)} first shot \u00b7 ${(numOr(b.medianTimeMs, 0) / 1000).toFixed(2)} s median</small></div>
        <div class="sf-tile"><span>Tracking \u00b7 45%</span><b>${Math.round(numOr(best.track, 0))}</b><small>${pct(b.onTarget)} on target \u00b7 ${numOr(b.meanErrorDeg, 0).toFixed(2)}\u00b0 average error</small></div>
        <div class="sf-tile"><span>eDPI</span><b>${Math.round(Core.eDPI(rec, dpi))}</b><small>${Core.formatSens(rec)} \u00d7 ${dpi} DPI</small></div>
        <div class="sf-tile"><span>cm / 360\u00b0</span><b>${Core.cm360(rec, dpi).toFixed(1)}</b><small>mouse travel for one full turn</small></div>
      </div>
      <div class="sf-chart-wrap">
        <div class="sf-chart-head">
          <h3>Score by sensitivity level</h3>
          <div class="sf-legend"><span><i style="background:#ff5c6a"></i>Flick \u00b7 55%</span><span><i style="background:#c08b4d"></i>Tracking \u00b7 45%</span></div>
        </div>
        <div class="sf-chart-scroll"><div class="sf-plot">
          <div class="sf-gridlines"><i style="bottom:0%"><em>0</em></i><i style="bottom:25%"><em>25</em></i><i style="bottom:50%"><em>50</em></i><i style="bottom:75%"><em>75</em></i><i style="bottom:100%"><em>100</em></i></div>
          <div class="sf-bars">${bars}</div>
        </div></div>
        <p class="sf-chart-foot">Each bar is one tested sensitivity: bar height is the 0\u2013100 score (stacked flick + tracking). Levels with one run played in Stage 1; the picked level and its neighbours were re-tested in Stage 2, so their bars average two runs.${footNote}</p>
        ${peakBits.length ? `<p class="sf-peaks">Where each task peaks on its own: ${peakBits.join(" \u00b7 ")}.</p>` : ""}
      </div>
      <div class="sf-actions">
        <span data-sf-apply-slot>${applySlotHtml(saved)}</span>
        <button type="button" class="sf-btn sf-btn-ghost" data-sf-act="copy">Copy summary</button>
        <button type="button" class="sf-btn" data-sf-act="again">Run again</button>
        <button type="button" class="sf-btn" data-sf-act="close">Close</button>
      </div>
      <div class="sf-status" role="status" data-sf-status></div>
      <p class="sf-chart-foot" style="margin-top:10px">Applying sets the trainer's sensitivity only (top bar \u2192 Sens tools converts it to other games). VALORANT and your files are not touched. Aim scores follow daily form \u2014 retest in a few days before changing everything.</p>
    </div>`;
  }
  function ptsOf(margin) { const m = Math.abs(numOr(margin, 0)); return m.toFixed(m < 1 ? 2 : 1); }

  // ---------- visibility ----------
  function refreshVisibility() {
    const st = state, ph = st.phase, play = ph === "countdown" || ph === "trial";
    if (!st.root) return;
    // "waiting" = the mouse is not held and no lock request is in flight: show the pause card.
    const waiting = play && !st.locked && !st.lockPending;
    st.root.classList.toggle("is-play", play);
    hide(st.el.intro, ph !== "intro");
    hide(st.el.results, ph !== "results");
    hide(st.el.hud, !play);
    hide(st.el.countdown, !(ph === "countdown" && !waiting));
    hide(st.el.pause, !waiting);
  }

  // ---------- lifecycle ----------
  function bind(target, type, fn, options) {
    target.addEventListener(type, fn, options);
    state.listeners.push([target, type, fn, options]);
  }

  function open() {
    if (state.phase !== "closed") return;
    if (!document.body) return;
    state.currentSens = readCurrentSens();
    state.dpi = readDpi();
    state.lastSaved = loadSaved();
    state.rng = Math.random;

    const prevFocus = document.activeElement;
    const root = document.createElement("div");
    root.className = "sf-root";
    root.setAttribute("data-sf-root", "");
    root.setAttribute("role", "dialog");
    root.setAttribute("aria-modal", "true");
    root.setAttribute("aria-label", "Sens finder");
    root.innerHTML = `<style>${STYLE}</style>
      <canvas class="sf-canvas" tabindex="-1" aria-hidden="true"></canvas>
      <div class="sf-hud" hidden>
        <div class="sf-hud-left">
          <div class="sf-logo"><i></i>openVaim <span>Sens Finder</span></div>
          <div class="sf-trial-label" data-sf-trial></div>
        </div>
        <div class="sf-hud-mid">
          <div class="sf-task-chip"><b class="sf-task-name" data-sf-task></b><span class="sf-task-count" data-sf-count></span></div>
          <div class="sf-bar"><i data-sf-bar></i></div>
          <div class="sf-task-hint" data-sf-hint></div>
        </div>
        <div class="sf-hud-right"><kbd>Esc</kbd> pause</div>
      </div>
      <div class="sf-countdown" hidden>
        <span class="sf-cd-stage" data-sf-cd-stage></span>
        <div class="sf-cd-sens" data-sf-cd-sens></div>
        <div class="sf-cd-mult" data-sf-cd-mult></div>
        <div class="sf-cd-task" data-sf-cd-task></div>
        <div class="sf-cd-hint" data-sf-cd-hint></div>
        <div class="sf-cd-last" data-sf-cd-last hidden></div>
        <div class="sf-cd-num" data-sf-cd-num></div>
      </div>
      <div class="sf-pause" hidden>
        <div class="sf-card sf-pause-card" role="alertdialog" aria-modal="true" aria-label="Calibration paused">
          <span class="sf-kicker">Calibration paused</span>
          <h2>Paused</h2>
          <p>Your mouse is not captured and the timer is frozen. Resume to continue from the same spot, or quit the calibration.</p>
          <div class="sf-actions">
            <button type="button" class="sf-btn sf-btn-primary" data-sf-act="resume">Resume</button>
            <button type="button" class="sf-btn" data-sf-act="quit">Quit calibration</button>
          </div>
        </div>
      </div>
      <div class="sf-intro sf-panel" hidden></div>
      <div class="sf-results sf-panel" hidden></div>`;
    document.body.appendChild(root);

    state = Object.assign(initialState(), {
      root, canvas: root.querySelector(".sf-canvas"), prevFocus,
      dpi: state.dpi, currentSens: state.currentSens, lastSaved: state.lastSaved, rng: state.rng,
      el: {
        hud: root.querySelector(".sf-hud"), intro: root.querySelector(".sf-intro"), results: root.querySelector(".sf-results"),
        countdown: root.querySelector(".sf-countdown"), pause: root.querySelector(".sf-pause"),
        trial: root.querySelector("[data-sf-trial]"), taskName: root.querySelector("[data-sf-task]"),
        taskCount: root.querySelector("[data-sf-count]"), bar: root.querySelector("[data-sf-bar]"),
        taskHint: root.querySelector("[data-sf-hint]"),
        cdStage: root.querySelector("[data-sf-cd-stage]"), cdSens: root.querySelector("[data-sf-cd-sens]"),
        cdMult: root.querySelector("[data-sf-cd-mult]"), cdTask: root.querySelector("[data-sf-cd-task]"),
        cdHint: root.querySelector("[data-sf-cd-hint]"), cdLast: root.querySelector("[data-sf-cd-last]"),
        cdNum: root.querySelector("[data-sf-cd-num]"),
      },
    });
    state.ctx = state.canvas.getContext("2d", { alpha: false });
    bind(root, "click", onClick);
    bind(root, "input", onInput);
    bind(root, "change", onInput);
    // Keys pressed inside the overlay must not reach the lobby's own shortcuts; the root stops them
    // after their target (our buttons, the DPI field) has handled them. Keys aimed outside the
    // overlay (e.g. the page body while the mouse is captured) are stopped in the capture handler.
    for (const type of ["keydown", "keyup", "keypress"]) bind(root, type, stopAtRoot);
    bind(document, "pointerlockchange", onPointerLockChange);
    bind(document, "pointerlockerror", onPointerLockError);
    bind(document, "mousemove", onMouseMove, true);
    bind(document, "mousedown", onMouseDown, true);
    bind(document, "keydown", onKeyDown, true);
    bind(document, "keyup", onKeyUp, true);
    bind(document, "contextmenu", onContextMenu, true);
    bind(document, "visibilitychange", onVisibilityChange);
    bind(window, "resize", resizeCanvas);
    bind(window, "blur", onWindowBlur);

    showIntro();
    state.raf = requestAnimationFrame(tick);
  }

  function close() {
    if (state.phase === "closed") return;
    const s = state;
    try { if (document.pointerLockElement === s.canvas) document.exitPointerLock?.(); } catch {}
    if (s.raf) cancelAnimationFrame(s.raf);
    clearTimeout(s.lockTimer);
    for (const [target, type, fn, options] of s.listeners) { try { target.removeEventListener(type, fn, options); } catch {} }
    try { s.root?.remove(); } catch {}
    try { s.audio?.close?.(); } catch {}
    state = initialState();
    try { if (s.prevFocus && s.prevFocus.isConnected && typeof s.prevFocus.focus === "function") s.prevFocus.focus({ preventScroll: true }); } catch {}
  }

  function showIntro() {
    state.phase = "intro";
    state.el.intro.innerHTML = introHtml();
    state.el.intro.hidden = false;
    refreshVisibility();
    focusEl(state.el.intro.querySelector('[data-sf-act="start"]'));
  }

  function showResults(saved, fresh) {
    state.phase = "results";
    state.viewing = saved;
    state.el.results.innerHTML = resultsHtml(saved, fresh);
    state.el.results.hidden = false;
    refreshVisibility();
    try { state.el.results.querySelector(".sf-panel-inner")?.scrollIntoView?.({ block: "start" }); } catch {}
    state.el.results.scrollTop = 0;
    // Focus the panel itself first (so Enter does not instantly apply a sensitivity the player has not read yet).
    focusEl(state.el.results.querySelector(".sf-panel-inner"));
  }

  // ---------- intro / results actions ----------
  function onClick(event) {
    const btn = event.target.closest?.("[data-sf-act]");
    if (btn) {
      const act = btn.getAttribute("data-sf-act");
      event.preventDefault();
      event.stopPropagation();
      if (act === "close") return close();
      if (act === "start" || act === "again") return startCalibration();
      if (act === "view-last") { if (state.lastSaved) showResults(state.lastSaved, false); return; }
      if (act === "resume") return lockPointer();
      if (act === "quit") return close();
      if (act === "apply") return onApply();
      if (act === "copy") return copySummary();
      return;
    }
    // Clicking the paused backdrop (or the arena while unlocked) grabs the mouse again.
    if ((state.phase === "countdown" || state.phase === "trial") && !state.locked) lockPointer();
  }

  function onInput(event) {
    const input = event.target;
    if (!input || !input.matches?.("[data-sf-dpi]")) return;
    const dpi = parseInt(input.value, 10);
    if (Number.isFinite(dpi) && dpi >= 100 && dpi <= 32000) {
      state.dpi = dpi;
      writeDpi(dpi);
      refreshIntroNumbers();
    } else if (event.type === "change") {
      input.value = String(state.dpi); // typed garbage or out of range: put the last valid DPI back
    }
  }

  // Plain-text summary for sharing (Discord, a friend, a notes app). Same numbers as the results panel.
  function summaryText(saved) {
    const rec = saved.recommendedSens, cur = saved.currentSens, dpi = saved.dpi;
    const mult = rec / cur;
    const what = saved.keptCurrent ? "keep my current sensitivity \u2014 top level within noise"
      : Math.abs(rec - cur) < 0.0005 ? "same as my current sensitivity" : `${Core.formatMult(mult)} my ${Core.formatSens(cur)}`;
    const conf = (CONF_WORD[saved.confidence] || "Low").toUpperCase();
    const levels = saved.aggregates.slice().sort((a, b) => a.mult - b.mult)
      .map((a) => `${Core.formatSens(a.sens)} (${Core.formatMult(a.sens / cur)}) = ${Math.round(numOr(a.total, 0))}`).join(" \u00b7 ");
    const peaks = Core.taskOptima(saved.aggregates, cur);
    const peakParts = [];
    if (peaks.flick) peakParts.push(`flick near ${Core.formatSens(peaks.flick.sens)}`);
    if (peaks.track) peakParts.push(`tracking near ${Core.formatSens(peaks.track.sens)}`);
    const lines = [
      `openVaim Sens Finder \u2014 ${new Date(saved.at).toLocaleDateString()}`,
      `Recommended sensitivity: ${Core.formatSens(rec)} (${what})`,
      `Confidence: ${conf}${saved.margin ? `, ${Math.abs(numOr(saved.margin, 0)).toFixed(1)} points ahead of the next level` : ""}`,
      `eDPI: ${Math.round(Core.eDPI(rec, dpi))} at ${dpi} DPI \u00b7 ${Core.cm360(rec, dpi).toFixed(1)} cm/360\u00b0`,
      `Levels (score 0\u2013100): ${levels}`,
    ];
    if (peakParts.length) lines.push(`Task peaks: ${peakParts.join(" \u00b7 ")}`);
    return lines.join("\n");
  }
  function copySummary() {
    const saved = state.viewing;
    if (!saved) return;
    const text = summaryText(saved);
    const status = state.el.results.querySelector("[data-sf-status]");
    const say = (ok) => {
      if (!status) return;
      status.textContent = ok ? "Result summary copied to the clipboard." : "Couldn't reach the clipboard. Copy the numbers from the panel instead.";
      status.className = "sf-status " + (ok ? "is-good" : "is-bad");
    };
    const fallback = () => {
      try {
        const area = document.createElement("textarea");
        area.value = text; area.setAttribute("readonly", ""); area.style.position = "fixed"; area.style.opacity = "0";
        state.root.appendChild(area); area.select();
        const ok = document.execCommand("copy");
        area.remove();
        say(ok);
      } catch { say(false); }
    };
    try {
      const clip = navigator.clipboard;
      if (clip && typeof clip.writeText === "function") clip.writeText(text).then(() => say(true), fallback);
      else fallback();
    } catch { fallback(); }
  }

  function onApply() {
    const saved = state.viewing;
    if (!saved) return;
    const before = readCurrentSens();
    const ok = applySens(saved.recommendedSens);
    const status = state.el.results.querySelector("[data-sf-status]");
    if (ok) {
      state.lastSaved = Object.assign({}, saved, { applied: true });
      state.viewing = state.lastSaved;
      saveResult(state.lastSaved);
      // The Apply button turns into the "applied" note once the trainer is on this sensitivity.
      const slot = state.el.results.querySelector("[data-sf-apply-slot]");
      if (slot) slot.innerHTML = applySlotHtml(state.lastSaved);
      if (status) {
        const was = Math.abs(before - saved.recommendedSens) >= 0.0005 ? ` (was ${Core.formatSens(before)})` : "";
        status.textContent = `Trainer sensitivity set to ${Core.formatSens(saved.recommendedSens)}${was}.`;
        status.className = "sf-status is-good";
      }
    } else if (status) {
      status.textContent = "The trainer's sensitivity box was not available. Close the panel, open the lobby and try again.";
      status.className = "sf-status is-bad";
    }
  }

  // ---------- calibration flow ----------
  const currentItem = () => (state.session ? state.session.queue[state.session.qi] || null : null);
  function queueFor(candidates, stage) {
    const list = [];
    for (const c of candidates) {
      list.push({ task: "flick", mult: c.mult, sens: c.sens, stage });
      list.push({ task: "track", mult: c.mult, sens: c.sens, stage });
    }
    return list;
  }

  function startCalibration() {
    audioInit();
    state.currentSens = readCurrentSens();
    state.lastSaved = loadSaved();
    const stage1 = Core.stageOneCandidates(state.currentSens, state.rng);
    if (!stage1.length) return;
    state.viewing = null;
    state.session = { stage: 1, queue: queueFor(stage1, 1), qi: 0, row: null, rows: [], note: "" };
    state.effects = { hitAt: 0, missAt: 0, goAt: 0 };
    resizeCanvas();
    focusEl(state.canvas);
    lockPointer();
    beginCountdown(currentItem(), {});
  }

  function beginCountdown(item, opts) {
    if (!item) return;
    state.phase = "countdown";
    state.task = null;
    state.cam = { yaw: 0, pitch: 0 };
    const extra = (opts && opts.extra) || 0;
    const base = item.task === "flick" ? CFG.firstCountdown : CFG.nextCountdown;
    state.countdown = { left: base + extra, item, note: (opts && opts.note) || "", last: (opts && opts.last) || "" };
    state.lastCountNum = null;
    fillCountdown(item, state.countdown.note, state.countdown.last);
    refreshVisibility();
    updateHud();
    resizeCanvas();
    drawScene(performance.now());
  }

  function fillCountdown(item, note, last) {
    const el = state.el, mult = item.sens / state.currentSens;
    el.cdStage.textContent = note || (state.session.stage === 1 ? "Stage 1 of 2 \u00b7 Exploring your range" : "Stage 2 of 2 \u00b7 Refining around your best");
    el.cdSens.textContent = Core.formatSens(item.sens);
    el.cdMult.innerHTML = `<b>${multText(mult)}</b>${Math.abs(mult - 1) < 0.005 ? "" : " \u00b7 your current is " + Core.formatSens(state.currentSens)}`;
    el.cdTask.textContent = item.task === "flick" ? "Flick test" : "Tracking test";
    el.cdHint.textContent = item.task === "flick"
      ? "Targets appear around your crosshair. Flick onto each one and click."
      : "Keep your crosshair on the moving target until the timer runs out.";
    // What just happened: the flick score before a tracking trial, or the completed level's three scores.
    if (last) { el.cdLast.innerHTML = last; el.cdLast.hidden = false; }
    else { el.cdLast.innerHTML = ""; el.cdLast.hidden = true; }
    el.cdNum.textContent = "";
  }

  function updateCountdownNumber() {
    const left = state.countdown.left, n = Math.max(1, Math.ceil(left));
    if (n !== state.lastCountNum) {
      if (state.lastCountNum != null) sfx("tick");
      state.lastCountNum = n;
      state.el.cdNum.textContent = String(n);
    }
    const frac = left - Math.floor(left);
    if (state.el.cdNum) {
      const s = 0.86 + 0.24 * frac;
      state.el.cdNum.style.transform = `scale(${s.toFixed(3)})`;
      state.el.cdNum.style.opacity = (0.55 + 0.45 * frac).toFixed(2);
    }
  }

  function spawnFlickTarget() {
    const t = state.task; if (!t || t.kind !== "flick") return;
    const kind = t.kinds[t.index];
    const target = Core.createFlickTarget(state.rng, state.cam.yaw, state.cam.pitch, kind);
    const start = { yaw: state.cam.yaw, pitch: state.cam.pitch };
    const v = Core.tangentVector(start.yaw, start.pitch, target.yaw, target.pitch);
    const ux = v.length > 1e-6 ? v.x / v.length : 1, uy = v.length > 1e-6 ? v.y / v.length : 0;
    t.target = {
      kind: target.kind, yaw: target.yaw, pitch: target.pitch, radius: target.radius, distance: target.distance,
      start, ux, uy, spawnAt: state.trialTime, shots: 0, firstShot: null,
      path: 0, maxProgress: 0, prevX: 0, prevY: 0, born: performance.now(),
    };
  }

  function updateFlickProgress() {
    const t = state.task;
    if (!t || t.kind !== "flick" || !t.target) return;
    const tg = t.target;
    const cur = Core.tangentVector(tg.start.yaw, tg.start.pitch, state.cam.yaw, state.cam.pitch);
    tg.path += Math.hypot(cur.x - tg.prevX, cur.y - tg.prevY);
    tg.prevX = cur.x; tg.prevY = cur.y;
    const progress = cur.x * tg.ux + cur.y * tg.uy;
    if (progress > tg.maxProgress) tg.maxProgress = progress;
  }

  function flickRecord(tg, hit, timeMs) {
    return {
      hit, timeMs, shots: tg.shots, firstShotHit: hit && !!tg.firstShot,
      pathDeg: Math.max(tg.path, tg.distance), distanceDeg: Math.max(tg.distance, 0.001),
      overshootDeg: Math.max(0, tg.maxProgress - tg.distance),
    };
  }

  function shootFlick() {
    const t = state.task;
    if (!t || t.kind !== "flick" || !t.target) return;
    const tg = t.target;
    tg.shots++;
    const err = Core.angularDistance(state.cam.yaw, state.cam.pitch, tg.yaw, tg.pitch);
    const hit = err <= tg.radius + 0.03;
    if (tg.firstShot == null) tg.firstShot = hit;
    const now = trialNow();
    if (hit) {
      t.records.push(flickRecord(tg, true, Math.max(0, (now - tg.spawnAt) * 1000)));
      state.effects.hitAt = performance.now();
      sfx("hit");
      t.index++;
      if (t.index >= t.kinds.length) { finishTask(); return; }
      spawnFlickTarget();
    } else {
      state.effects.missAt = performance.now();
      sfx("miss");
    }
    updateHudProgress();
  }

  function beginTrial() {
    const item = currentItem(); if (!item) return;
    state.phase = "trial";
    state.trialTime = 0;
    state.lastTickNow = performance.now();
    state.cam = { yaw: 0, pitch: 0 };
    state.effects.goAt = performance.now();
    if (item.task === "flick") {
      const count = item.stage === 1 ? CFG.stage1FlickTargets : CFG.stage2FlickTargets;
      state.task = { kind: "flick", kinds: Core.flickKinds(count, state.rng), index: 0, records: [], target: null };
      if (!state.session.row) state.session.row = { mult: item.mult, sens: item.sens, stage: item.stage, flick: null, track: null };
      spawnFlickTarget();
    } else {
      const ms = item.stage === 1 ? CFG.stage1TrackMs : CFG.stage2TrackMs;
      const pattern = Core.createTrackingPattern(state.rng, ms);
      state.task = { kind: "track", pattern, frames: [], pos: Core.trackingAt(pattern, 0) };
      if (!state.session.row) state.session.row = { mult: item.mult, sens: item.sens, stage: item.stage, flick: null, track: null };
    }
    sfx("go");
    refreshVisibility();
    updateHud();
  }

  function trialNow() {
    if (!state.locked || state.phase !== "trial") return state.trialTime;
    const extra = state.lastTickNow ? Core.clamp((performance.now() - state.lastTickNow) / 1000, 0, 0.05) : 0;
    return state.trialTime + extra;
  }

  function finishTask() {
    const s = state.session, item = currentItem(), t = state.task;
    if (!s || !item || !t) return;
    if (!s.row) s.row = { mult: item.mult, sens: item.sens, stage: item.stage, flick: null, track: null };
    if (t.kind === "flick") {
      const f = s.row.flick = Core.scoreFlick(t.records);
      s.qi++;
      sfx("done");
      beginCountdown(currentItem(), { last: `Flick <i>${Math.round(f.score)}</i> \u00b7 ${f.hits} / ${f.targets} targets hit` });
      return;
    }
    s.row.track = Core.scoreTrack(t.frames, t.pattern.radius);
    const row = s.row;
    s.rows.push(row);
    s.row = null;
    const total = Core.combine(row.flick.score, row.track.score);
    const last = `Last level <b>${Core.formatSens(row.sens)}</b> (${Core.formatMult(row.sens / state.currentSens)}) \u2014 flick <b>${Math.round(row.flick.score)}</b> \u00b7 tracking <b>${Math.round(row.track.score)}</b> \u2192 <i>${Math.round(total)}</i>`;
    s.qi++;
    if (s.qi < s.queue.length) { sfx("done"); beginCountdown(currentItem(), { last }); return; }
    if (s.stage === 1) {
      const aggs = Core.aggregateTrials(s.rows, state.currentSens);
      const stage2 = Core.stageTwoCandidates(state.currentSens, aggs, state.rng);
      if (stage2.length) {
        s.stage = 2;
        s.queue = queueFor(stage2, 2);
        s.qi = 0;
        beginCountdown(currentItem(), { note: "Stage 1 complete \u00b7 Refining around your best levels", extra: CFG.stageBreakExtra, last });
        return;
      }
    }
    finishSession();
  }

  function finishSession() {
    const s = state.session; if (!s) return;
    const aggregates = Core.aggregateTrials(s.rows, state.currentSens);
    const rec = Core.recommend(aggregates, state.currentSens);
    if (!rec) { showIntro(); return; }
    const saved = {
      v: Core.VERSION, at: Date.now(), currentSens: state.currentSens, dpi: state.dpi,
      recommendedSens: rec.recommendedSens, recommendedMult: rec.recommendedMult,
      confidence: rec.confidence, margin: rec.margin, interpolated: rec.interpolated, keptCurrent: rec.keptCurrent, applied: false,
      aggregates: aggregates.map((a) => ({ mult: a.mult, sens: a.sens, trials: a.trials, flick: a.flick, track: a.track, total: a.total, breakdown: a.breakdown })),
    };
    state.lastSaved = saved;
    saveResult(saved);
    try { if (document.pointerLockElement === state.canvas) document.exitPointerLock?.(); } catch {}
    state.session = null;
    state.task = null;
    sfx("finish");
    showResults(saved, true);
  }

  // ---------- pointer lock & input ----------
  function lockPointer() {
    const c = state.canvas; if (!c) return;
    if (document.pointerLockElement === c) return;
    const settle = () => {
      if (state.phase === "closed") return;
      state.lockPending = false;
      clearTimeout(state.lockTimer);
      refreshVisibility();
    };
    // Ask for raw input first (no OS pointer acceleration); plain lock is the fallback when raw is refused.
    state.lockPending = true;
    clearTimeout(state.lockTimer);
    state.lockTimer = setTimeout(settle, 1200); // never leave the player on a frozen screen without the pause card
    refreshVisibility();
    const plain = () => {
      try {
        const p2 = c.requestPointerLock();
        if (p2 && typeof p2.then === "function") p2.then(settle, settle);
      } catch { settle(); }
    };
    try {
      const p = c.requestPointerLock({ unadjustedMovement: true });
      if (p && typeof p.then === "function") p.then(settle, plain);
    } catch { plain(); }
  }

  function onPointerLockChange() {
    const locked = document.pointerLockElement === state.canvas;
    if (locked) { state.lockPending = false; clearTimeout(state.lockTimer); }
    if (locked === state.locked) { refreshVisibility(); return; }
    state.locked = locked;
    if (!locked) state.lockPending = false;
    state.lastFrameNow = 0;
    if (locked) {
      state.lastTickNow = performance.now();
      focusEl(state.canvas); // keys stay inside the overlay (canvas is tabindex -1)
      if (state.phase === "trial") updateHud();
    }
    refreshVisibility();
  }
  function onPointerLockError() {
    state.lockPending = false;
    clearTimeout(state.lockTimer);
    refreshVisibility();
  }
  // Alt-tabbing or any focus loss must not let a trial run on without the player: release the mouse,
  // which pauses the timer and shows the pause card.
  function pauseOnFocusLoss() {
    if ((state.phase === "countdown" || state.phase === "trial") && document.pointerLockElement === state.canvas) {
      try { document.exitPointerLock?.(); } catch {}
    }
  }
  function onWindowBlur() { pauseOnFocusLoss(); }
  function onVisibilityChange() { if (document.visibilityState === "hidden") pauseOnFocusLoss(); }
  function onContextMenu(event) {
    if (state.phase === "countdown" || state.phase === "trial") event.preventDefault();
  }
  function inOverlay(target) { return !!(state.root && target && state.root.contains(target)); }
  // Everything a keyboard user can Tab to inside the open overlay (visible buttons, fields, links).
  function focusables() {
    if (!state.root) return [];
    return [...state.root.querySelectorAll('button, input, a[href], select, textarea, [tabindex]')]
      .filter((el) => el.tabIndex >= 0 && !el.disabled && !el.closest("[hidden]") && el.getClientRects().length > 0);
  }
  // Keep Tab inside the dialog: focus never wanders to the lobby behind the overlay.
  function trapTab(event) {
    const list = focusables();
    if (!list.length) { event.preventDefault(); return; }
    const idx = list.indexOf(document.activeElement);
    if (event.shiftKey) {
      if (idx <= 0) { event.preventDefault(); focusEl(list[list.length - 1]); }
    } else if (idx === -1 || idx >= list.length - 1) {
      event.preventDefault(); focusEl(list[0]);
    }
  }
  // Keyboard: the overlay must not trigger the lobby's own shortcuts. Keys typed inside the overlay
  // (buttons, the DPI field) reach their target first and are stopped at the root on the way up
  // (stopAtRoot). Keys aimed at the page itself are stopped here in the capture phase.
  function onKeyDown(event) {
    if (event.key === "Escape") {
      event.stopPropagation();
      if (state.phase === "intro" || state.phase === "results") { event.preventDefault(); close(); return; }
      if ((state.phase === "countdown" || state.phase === "trial") && !state.locked && !state.lockPending) { event.preventDefault(); close(); return; }
      return; // locked: Escape belongs to the browser's pointer-lock exit; pointerlockchange pauses the trial
    }
    if (event.key === "Tab") trapTab(event);
    if (!inOverlay(event.target)) event.stopPropagation();
  }
  function onKeyUp(event) {
    if (!inOverlay(event.target)) event.stopPropagation();
  }
  function onMouseMove(event) {
    if (!state.locked) return;
    if (state.phase !== "trial" && state.phase !== "countdown") return;
    const item = currentItem();
    const sens = item ? item.sens : state.currentSens;
    const dx = Core.clamp(Number(event.movementX) || 0, -1500, 1500);
    const dy = Core.clamp(Number(event.movementY) || 0, -1500, 1500);
    if (!dx && !dy) return;
    const k = sens * Core.YAW_PER_COUNT;
    state.cam.yaw = Core.wrapYaw(state.cam.yaw + dx * k);
    state.cam.pitch = Core.clampPitch(state.cam.pitch - dy * k); // standard Y: mouse down looks down
    if (state.phase === "trial" && state.task && state.task.kind === "flick") updateFlickProgress();
  }
  function onMouseDown(event) {
    if (!state.locked || event.button !== 0) return;
    if (state.phase === "trial" && state.task && state.task.kind === "flick") {
      event.preventDefault();
      shootFlick();
    }
  }

  // ---------- HUD ----------
  function updateHud() {
    const s = state.session, el = state.el, item = currentItem();
    if (!s || !item || !el.trial) return;
    const levels = Math.max(1, Math.round(s.queue.length / 2));
    const level = Math.min(levels, Math.floor(s.qi / 2) + 1);
    const label = `Stage ${s.stage} of 2 \u00b7 Level ${level} of ${levels}`;
    if (label !== state.lastHudLabel) { state.lastHudLabel = label; el.trial.textContent = label; }
    el.taskName.textContent = item.task === "flick" ? "Flick test" : "Tracking test";
    el.taskHint.textContent = item.task === "flick" ? "Move onto the red target and click" : "Keep the crosshair on the moving target";
    state.lastHudCount = "";
    updateHudProgress();
  }
  function updateHudProgress() {
    const s = state.session, el = state.el, item = currentItem();
    if (!s || !item) return;
    const t = state.task;
    let frac = 0, label = "";
    if (item.task === "flick") {
      const total = t && t.kinds ? t.kinds.length : (item.stage === 1 ? CFG.stage1FlickTargets : CFG.stage2FlickTargets);
      const done = t && t.records ? t.records.filter((r) => r.hit).length : 0;
      frac = total ? done / total : 0;
      label = `${done} / ${total} targets`;
    } else {
      const dur = (t && t.pattern ? t.pattern.durationMs : (item.stage === 1 ? CFG.stage1TrackMs : CFG.stage2TrackMs)) / 1000;
      const elapsed = state.phase === "trial" ? Math.min(dur, state.trialTime) : 0;
      frac = dur ? elapsed / dur : 0;
      label = `${Math.max(0, dur - elapsed).toFixed(1)} s`;
    }
    if (label !== state.lastHudCount) { state.lastHudCount = label; if (el.taskCount) el.taskCount.textContent = label; }
    if (el.bar) el.bar.style.width = (Core.clamp(frac, 0, 1) * 100).toFixed(1) + "%";
  }

  // ---------- tick loop ----------
  function tick(now) {
    if (state.phase === "closed") return;
    state.raf = requestAnimationFrame(tick);
    const dt = state.lastFrameNow ? Math.min(0.05, Math.max(0, (now - state.lastFrameNow) / 1000)) : 0;
    state.lastFrameNow = now;
    if (!state.locked) return; // paused: frozen timers, the canvas keeps its last frame
    if (state.phase === "countdown") {
      state.countdown.left = Math.max(0, state.countdown.left - dt);
      updateCountdownNumber();
      if (state.countdown.left <= 0) { beginTrial(); return; }
      drawScene(now);
      return;
    }
    if (state.phase !== "trial") return;
    state.trialTime += dt;
    state.lastTickNow = now;
    const t = state.task;
    if (t && t.kind === "flick") {
      const tg = t.target;
      if (tg && (state.trialTime - tg.spawnAt) * 1000 >= CFG.flickTimeoutMs) {
        t.records.push(flickRecord(tg, false, CFG.flickTimeoutMs));
        t.index++;
        if (t.index >= t.kinds.length) { finishTask(); return; }
        spawnFlickTarget();
      }
      updateHudProgress();
    } else if (t && t.kind === "track") {
      const pos = Core.trackingAt(t.pattern, state.trialTime * 1000);
      t.pos = pos;
      t.frames.push(Core.angularDistance(state.cam.yaw, state.cam.pitch, pos.yaw, pos.pitch));
      updateHudProgress();
      if (state.trialTime * 1000 >= t.pattern.durationMs) { finishTask(); return; }
    }
    if (state.phase === "trial") drawScene(now);
  }

  // ---------- canvas rendering ----------
  function resizeCanvas() {
    const c = state.canvas, root = state.root;
    if (!c || !root) return;
    const rect = root.getBoundingClientRect();
    const W = Math.max(1, Math.round(rect.width || window.innerWidth || 1280));
    const H = Math.max(1, Math.round(rect.height || window.innerHeight || 720));
    const dpr = Math.min(2, window.devicePixelRatio || 1);
    const bw = Math.round(W * dpr), bh = Math.round(H * dpr);
    if (c.width !== bw) c.width = bw;
    if (c.height !== bh) c.height = bh;
    state.w = W; state.h = H; state.dpr = dpr;
  }

  function makeCam(cam, W, H, focal) {
    const y = cam.yaw * RAD, p = cam.pitch * RAD;
    const sY = Math.sin(y), cY = Math.cos(y), sP = Math.sin(p), cP = Math.cos(p);
    return {
      focal,
      project(yaw, pitch) {
        const ya = yaw * RAD, pa = pitch * RAD, cp = Math.cos(pa);
        const vx = Math.sin(ya) * cp, vy = Math.sin(pa), vz = Math.cos(ya) * cp;
        const zc = vx * sY * cP + vy * sP + vz * cY * cP;
        if (zc <= 0.08) return null;
        const xc = vx * cY - vz * sY;
        const yc = vx * (-sY * sP) + vy * cP + vz * (-cY * sP);
        return { x: W / 2 + focal * xc / zc, y: H / 2 - focal * yc / zc, z: zc, xc, yc };
      },
    };
  }

  function drawGrid(ctx, cam) {
    const camYaw = state.cam.yaw;
    // Lines of constant yaw (vertical on screen) every 15 degrees; every 45 is brighter.
    const yawStart = Math.floor((camYaw - 70) / 15) * 15;
    for (let yaw = yawStart; yaw <= camYaw + 70; yaw += 15) {
      const major = ((yaw % 45) + 45) % 45 === 0;
      ctx.strokeStyle = major ? "rgba(150,172,205,0.20)" : "rgba(140,162,195,0.09)";
      ctx.lineWidth = 1;
      ctx.beginPath();
      let pen = false;
      for (let pitch = -42; pitch <= 42.001; pitch += 3.5) {
        const p = cam.project(yaw, pitch);
        if (!p) { pen = false; continue; }
        if (pen) ctx.lineTo(p.x, p.y); else { ctx.moveTo(p.x, p.y); pen = true; }
      }
      ctx.stroke();
    }
    // Lines of constant pitch (horizontal), every 10 degrees; the horizon (0) carries the red tint.
    for (let pitch = -40; pitch <= 40; pitch += 10) {
      const horizon = pitch === 0;
      ctx.strokeStyle = horizon ? "rgba(255,90,102,0.22)" : "rgba(140,162,195,0.09)";
      ctx.lineWidth = 1;
      ctx.beginPath();
      let pen = false;
      for (let yaw = camYaw - 66; yaw <= camYaw + 66; yaw += 3.5) {
        const p = cam.project(yaw, pitch);
        if (!p) { pen = false; continue; }
        if (pen) ctx.lineTo(p.x, p.y); else { ctx.moveTo(p.x, p.y); pen = true; }
      }
      ctx.stroke();
    }
  }

  function drawEdgeArrow(ctx, W, H, dx, dy, now, kind) {
    let len = Math.hypot(dx, dy), ux, uy;
    if (len < 1e-6) { ux = 0; uy = -1; } else { ux = dx / len; uy = dy / len; }
    const reach = Math.min(W * 0.43, H * 0.41);
    const x = W / 2 + ux * reach, y = H / 2 + uy * reach;
    ctx.save();
    ctx.translate(x, y);
    ctx.rotate(Math.atan2(uy, ux));
    ctx.globalAlpha = 0.72 + 0.28 * Math.sin(now / 140);
    ctx.fillStyle = kind === "track" ? "#ffb454" : "#ff4655";
    ctx.beginPath(); ctx.moveTo(17, 0); ctx.lineTo(-9, -10); ctx.lineTo(-3, 0); ctx.lineTo(-9, 10); ctx.closePath(); ctx.fill();
    ctx.restore();
  }

  function drawTarget(ctx, view, cam, W, H, now) {
    const pr = cam.project(view.yaw, view.pitch);
    const radiusPx = cam.focal * Math.tan(view.radius * RAD) / Math.max(0.15, pr ? pr.z : 0.2);
    if (!pr || pr.x < -radiusPx || pr.x > W + radiusPx || pr.y < -radiusPx || pr.y > H + radiusPx) {
      // Off screen: an arrow on the edge points the way. For targets behind the camera, use the
      // camera-space direction (right = +x, up = -y) worked out from the two angles.
      let dx, dy;
      if (pr) { dx = pr.x - W / 2; dy = pr.y - H / 2; } else {
        const yaw = view.yaw * RAD, pitch = view.pitch * RAD, camYaw = state.cam.yaw * RAD, camPitch = state.cam.pitch * RAD;
        const cp = Math.cos(pitch);
        const vx = Math.sin(yaw) * cp, vy = Math.sin(pitch), vz = Math.cos(yaw) * cp;
        dx = vx * Math.cos(camYaw) - vz * Math.sin(camYaw);
        dy = -(vx * (-Math.sin(camYaw) * Math.sin(camPitch)) + vy * Math.cos(camPitch) + vz * (-Math.cos(camYaw) * Math.sin(camPitch)));
      }
      drawEdgeArrow(ctx, W, H, dx, dy, now, view.kind);
      return;
    }
    const r = Math.max(3, radiusPx);
    ctx.save();
    ctx.globalAlpha = view.alpha;
    const grad = ctx.createRadialGradient(pr.x - r * 0.28, pr.y - r * 0.32, r * 0.08, pr.x, pr.y, r);
    if (view.kind === "track") {
      grad.addColorStop(0, "#ffe0bd"); grad.addColorStop(0.45, "#ff9c4f"); grad.addColorStop(1, "#dc5f1e");
      ctx.shadowColor = "rgba(255,150,70,0.55)";
    } else {
      grad.addColorStop(0, "#ffd6da"); grad.addColorStop(0.45, "#ff5c6a"); grad.addColorStop(1, "#d52133");
      ctx.shadowColor = "rgba(255,70,85,0.55)";
    }
    ctx.shadowBlur = Core.clamp(r * 1.25, 10, 42);
    ctx.beginPath(); ctx.arc(pr.x, pr.y, r, 0, Math.PI * 2); ctx.fillStyle = grad; ctx.fill();
    ctx.shadowBlur = 0;
    ctx.lineWidth = Math.max(1.2, r * 0.085);
    ctx.strokeStyle = "rgba(255,255,255,0.55)";
    ctx.beginPath(); ctx.arc(pr.x, pr.y, r * 0.95, 0, Math.PI * 2); ctx.stroke();
    ctx.beginPath(); ctx.arc(pr.x, pr.y, Math.max(1.4, r * 0.15), 0, Math.PI * 2);
    ctx.fillStyle = "rgba(255,255,255,0.93)"; ctx.fill();
    if (view.kind === "track") {
      const pulse = (now % 1050) / 1050;
      ctx.globalAlpha = (1 - pulse) * 0.55 * view.alpha;
      ctx.lineWidth = 1.6;
      ctx.strokeStyle = "#ffb454";
      ctx.beginPath(); ctx.arc(pr.x, pr.y, r * (1.12 + pulse * 0.75), 0, Math.PI * 2); ctx.stroke();
    }
    ctx.restore();
  }

  function drawCrosshair(ctx, W, H) {
    const cx = W / 2, cy = H / 2, gap = 4, len = 7;
    ctx.save();
    ctx.lineCap = "butt";
    for (let pass = 0; pass < 2; pass++) {
      ctx.strokeStyle = pass === 0 ? "rgba(0,0,0,0.74)" : "#3ff5e4";
      ctx.lineWidth = pass === 0 ? 4.6 : 2;
      ctx.beginPath();
      ctx.moveTo(cx - gap - len, cy); ctx.lineTo(cx - gap, cy);
      ctx.moveTo(cx + gap, cy); ctx.lineTo(cx + gap + len, cy);
      ctx.moveTo(cx, cy - gap - len); ctx.lineTo(cx, cy - gap);
      ctx.moveTo(cx, cy + gap); ctx.lineTo(cx, cy + gap + len);
      ctx.stroke();
    }
    ctx.fillStyle = "rgba(0,0,0,0.74)"; ctx.beginPath(); ctx.arc(cx, cy, 2.7, 0, Math.PI * 2); ctx.fill();
    ctx.fillStyle = "#3ff5e4"; ctx.beginPath(); ctx.arc(cx, cy, 1.25, 0, Math.PI * 2); ctx.fill();
    ctx.restore();
  }

  function drawEffects(ctx, W, H, now) {
    const cx = W / 2, cy = H / 2, fx = state.effects;
    const hitAge = now - fx.hitAt;
    if (fx.hitAt && hitAge < 190) {
      const t = hitAge / 190, a = 1 - t;
      ctx.save();
      ctx.lineCap = "round";
      ctx.strokeStyle = `rgba(255,255,255,${(a * 0.95).toFixed(3)})`;
      ctx.shadowColor = "rgba(63,245,228,0.9)"; ctx.shadowBlur = 10;
      ctx.lineWidth = 2.6;
      const inner = 7 + 3 * t, outer = 15 + 5 * t;
      ctx.beginPath();
      for (const [sx, sy] of [[1, 1], [1, -1], [-1, 1], [-1, -1]]) {
        ctx.moveTo(cx + sx * inner, cy + sy * inner);
        ctx.lineTo(cx + sx * outer, cy + sy * outer);
      }
      ctx.stroke();
      ctx.restore();
    }
    const missAge = now - fx.missAt;
    if (fx.missAt && missAge < 130) {
      const t = missAge / 130;
      ctx.save();
      ctx.globalAlpha = 1 - t;
      ctx.strokeStyle = "rgba(255,70,85,0.85)"; ctx.lineWidth = 2;
      ctx.beginPath(); ctx.arc(cx, cy, 12 + 8 * t, 0, Math.PI * 2); ctx.stroke();
      ctx.restore();
    }
    const goAge = now - fx.goAt;
    if (fx.goAt && goAge < 480) {
      const t = goAge / 480;
      ctx.save();
      ctx.globalAlpha = Math.max(0, 1 - t * t);
      ctx.font = '800 italic 46px "Bahnschrift", "DIN Alternate", "Segoe UI", sans-serif';
      ctx.textAlign = "center"; ctx.textBaseline = "middle";
      ctx.fillStyle = "#ff5c6a";
      ctx.fillText("GO", cx, cy - 86 - 10 * t);
      ctx.restore();
    }
  }

  function drawScene(now) {
    const ctx = state.ctx;
    if (!ctx || !state.root) return;
    if (!state.w || !state.h) resizeCanvas();
    const W = state.w, H = state.h, dpr = state.dpr;
    if (!W || !H) return;
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    // Backdrop
    const bg = ctx.createLinearGradient(0, 0, 0, H);
    bg.addColorStop(0, "#0d121b"); bg.addColorStop(0.55, "#0a0e15"); bg.addColorStop(1, "#070a0f");
    ctx.fillStyle = bg; ctx.fillRect(0, 0, W, H);
    const focal = (W / 2) / Math.tan(FOV_H * RAD / 2);
    const cam = makeCam(state.cam, W, H, focal);
    drawGrid(ctx, cam);

    const t = state.task;
    if (state.phase === "trial" && t) {
      if (t.kind === "flick" && t.target) {
        const tg = t.target, fade = Math.min(1, (now - tg.born) / 90);
        drawTarget(ctx, { yaw: tg.yaw, pitch: tg.pitch, radius: tg.radius * (0.62 + 0.38 * fade), kind: "flick", alpha: 0.3 + 0.7 * fade }, cam, W, H, now);
      } else if (t.kind === "track") {
        const p = t.pos || Core.trackingAt(t.pattern, state.trialTime * 1000);
        drawTarget(ctx, { yaw: p.yaw, pitch: p.pitch, radius: t.pattern.radius, kind: "track", alpha: 1 }, cam, W, H, now);
      }
    }
    drawEffects(ctx, W, H, now);
    drawCrosshair(ctx, W, H);
    const vg = ctx.createRadialGradient(W / 2, H / 2, Math.min(W, H) * 0.34, W / 2, H / 2, Math.max(W, H) * 0.74);
    vg.addColorStop(0, "rgba(0,0,0,0)"); vg.addColorStop(1, "rgba(0,0,0,0.5)");
    ctx.fillStyle = vg; ctx.fillRect(0, 0, W, H);
  }

  // ---------- public API ----------
  window.__aimSensFinder = {
    open, close,
    isOpen: () => state.phase !== "closed",
    // Test harness only: read-only snapshot of the current trial.
    _state: () => ({
      phase: state.phase, locked: state.locked, lockPending: state.lockPending, dpi: state.dpi, currentSens: state.currentSens,
      sens: (currentItem() || {}).sens || state.currentSens, stage: state.session?.stage || 0, qi: state.session?.qi || 0, queueLength: state.session?.queue?.length || 0,
      rows: state.session?.rows?.length || 0, rowComplete: !!(state.session?.row && state.session.row.track),
      countdownLeft: state.countdown?.left || 0, trialTime: state.trialTime, cam: { yaw: state.cam.yaw, pitch: state.cam.pitch },
      task: state.task ? (state.task.kind === "flick"
        ? { kind: "flick", count: state.task.kinds.length, index: state.task.index, hits: state.task.records.filter((r) => r.hit).length, target: state.task.target ? { yaw: state.task.target.yaw, pitch: state.task.target.pitch, radius: state.task.target.radius } : null }
        : { kind: "track", frames: state.task.frames.length, durationMs: state.task.pattern.durationMs, radius: state.task.pattern.radius, pos: state.task.pos }) : null,
    }),
  };
})();

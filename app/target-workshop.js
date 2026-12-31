// Target Workshop (lobby tab), rebuilt: design B "Gallery" (2-column cards) + full-page Tune screen.
// The lobby (ChJ6FlD4.js HallView, marker aim-target-workshop-rebuild) renders an empty
// <div class="tw-root"> and hands this file an API: state(), play, favorite, tunables, and the
// game's own 103-degree projection (project/draw). Every preview here is that projection, so a
// target drawn here has the same size and spacing, relative to the screen, as in a run.
(() => {
  if (window.__aimTargetWorkshop) return;

  // dots/rmpc-v1 TUI grammar: lavender (colour1) pane borders, gold (colour2) active/current/primary,
  // white text, lowercase mono labels, crisp 4px frames. Exposes the same DOM; only the skin changed.
  const STYLE = `
.tw-root,.tw-modal{--tw-line:rgba(167,139,250,.4);--tw-soft:rgba(167,139,250,.2);--tw-surface:#0d0b15;--tw-recess:#090810;--tw-gold:#fbbf24;--tw-lav:#a78bfa;--tw-lav-light:#c4b5fd;--tw-text:#f4f4f8;--tw-text2:#a19eb4;--tw-muted:#6c697e;--tw-mono:"JetBrains Mono","SFMono-Regular",Consolas,"Liberation Mono",Menlo,monospace;--tw-ui:"Inter",-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,system-ui,sans-serif}
.tw-root{position:relative;grid-column:1/-1;min-height:0;width:100%;height:100%;color:var(--tw-text);font:12px/1.45 var(--tw-ui)}
.tw-root *,.tw-modal *{box-sizing:border-box}
.tw-page{height:100%;min-height:0;padding:0;display:flex;flex-direction:column;gap:8px}
.tw-head{display:flex;justify-content:space-between;align-items:center;gap:8px 14px;flex-wrap:wrap;min-height:44px;padding:6px 10px;background:linear-gradient(90deg,rgba(139,92,246,.12),rgba(139,92,246,.01) 62%),var(--tw-surface);border:1px solid var(--tw-soft);border-radius:4px;box-shadow:inset 0 1px 0 rgba(255,255,255,.04)}
.tw-head>div:first-child{display:flex;align-items:baseline;gap:10px;min-width:0;flex-wrap:wrap}
.tw-title{order:-1;margin:0;font:800 15px/1 var(--tw-mono);letter-spacing:.08em;text-transform:lowercase;color:var(--tw-gold);display:inline-flex;align-items:center;gap:6px;white-space:nowrap}
.tw-title::before{content:"▸";font-size:12px;line-height:1;color:var(--tw-gold)}
.tw-kicker{font:600 8.5px/1.3 var(--tw-mono);letter-spacing:.05em;text-transform:lowercase;color:var(--tw-muted)}
.tw-chips{display:inline-flex;align-items:center;gap:0;border:0;border-left:1px solid var(--tw-soft);padding:0 0 0 6px}
.tw-chips button{all:unset;position:relative;cursor:pointer;padding:5px 8px 6px;font:600 10px/1 var(--tw-mono);letter-spacing:.04em;text-transform:lowercase;color:rgba(167,139,250,.72)}
.tw-chips button:hover{color:#fff}
.tw-chips button[aria-pressed="true"]{color:var(--tw-gold);font-weight:800}
.tw-chips button[aria-pressed="true"]::after{content:"";position:absolute;left:6px;right:6px;bottom:0;height:2px;background:var(--tw-gold);box-shadow:0 0 8px rgba(251,191,36,.4)}
.tw-chips button i{font-style:normal;margin-left:4px;font-weight:600;color:rgba(167,139,250,.65)}
.tw-chips button[aria-pressed="true"] i{color:var(--tw-gold)}
.tw-note{display:flex;gap:10px;align-items:center;margin:0;padding:0 2px;font:600 9.5px/1.4 var(--tw-mono);text-transform:lowercase;letter-spacing:.03em;color:var(--tw-text2)}
.tw-note button,.tw-link{all:unset;cursor:pointer;color:var(--tw-gold);font-weight:700}
.tw-note button:hover,.tw-link:hover{color:#fff}
.tw-grid{flex:1;min-height:0;display:grid;grid-template-columns:repeat(auto-fill,minmax(560px,1fr));grid-auto-rows:minmax(236px,1fr);gap:8px;align-content:stretch}
.tw-card{position:relative;display:grid;grid-template-columns:minmax(0,42%) 1fr;min-height:0;background:var(--tw-surface);border:1px solid var(--tw-line);border-radius:4px;cursor:pointer;overflow:hidden;box-shadow:inset 0 1px 0 rgba(255,255,255,.04);transition:border-color .12s,background .12s}
.tw-card:hover{border-color:var(--tw-lav);background:#100d1b}
.tw-card:focus-visible{outline:1px solid var(--tw-gold);outline-offset:-2px}
.tw-card.is-on{border-color:rgba(251,191,36,.78);box-shadow:inset 3px 0 0 var(--tw-gold),inset 0 1px 0 rgba(255,255,255,.04)}
.tw-card.is-on .tw-name h2{color:var(--tw-gold)}
.tw-card.is-on .tw-pv{border-right-color:rgba(251,191,36,.32)}
.tw-pv{position:relative;min-height:0;background:var(--tw-recess);overflow:hidden;border-right:1px solid var(--tw-soft)}
.tw-pv canvas{position:absolute;inset:0;width:100%;height:100%;display:block}
.tw-pv .tw-tag{position:absolute;left:8px;top:8px}
.tw-tag{display:inline-block;font:600 8.5px/1.3 var(--tw-mono);letter-spacing:.03em;text-transform:lowercase;color:var(--tw-lav-light);background:rgba(9,8,16,.86);border:1px solid var(--tw-soft);border-radius:3px;padding:2px 6px}
.tw-pv .tw-len{position:absolute;right:8px;bottom:8px;font:700 8.5px/1.3 var(--tw-mono);letter-spacing:.03em;text-transform:lowercase;background:rgba(9,8,16,.86);color:var(--tw-gold);border:1px solid rgba(251,191,36,.4);border-radius:3px;padding:2px 6px}
.tw-pv .tw-custom{position:absolute;left:8px;bottom:8px;font:800 8px/1.3 var(--tw-mono);letter-spacing:.05em;text-transform:lowercase;background:var(--tw-gold);color:#1c1305;border-radius:3px;padding:2px 6px}
.tw-body{padding:11px 12px 10px;display:flex;flex-direction:column;min-width:0;min-height:0}
.tw-name{display:flex;justify-content:space-between;gap:8px;align-items:flex-start}
.tw-name h2{margin:0;font:750 17px/1.15 var(--tw-ui);letter-spacing:-.01em;color:#fff}
.tw-fav{all:unset;cursor:pointer;color:var(--tw-muted);padding:1px;flex:none}
.tw-fav:hover{color:#fff}
.tw-fav.is-on{color:var(--tw-gold)}
.tw-fav svg{width:17px;height:17px;display:block}
.tw-desc{color:var(--tw-text2);font-size:11.5px;line-height:1.45;margin:5px 0 8px;display:-webkit-box;-webkit-line-clamp:2;-webkit-box-orient:vertical;overflow:hidden}
.tw-stats{display:flex;gap:0;margin-bottom:2px;padding:5px 0;border-top:1px solid var(--tw-soft);border-bottom:1px solid var(--tw-soft)}
.tw-stats div{display:flex;flex-direction:column;gap:2px;flex:1;min-width:0;padding:0 9px;border-left:1px solid var(--tw-soft)}
.tw-stats div:first-child{padding-left:0;border-left:0}
.tw-stats span{font:600 8px/1.2 var(--tw-mono);letter-spacing:.06em;text-transform:lowercase;color:var(--tw-lav)}
.tw-stats b{font:800 15px/1.1 var(--tw-mono);font-variant-numeric:tabular-nums;color:#fff}
.tw-stats div:first-child b:not(.is-none){color:var(--tw-gold)}
.tw-stats b.is-none{color:#4d4866}
.tw-trend{flex:1;min-height:34px;display:flex;align-items:center;padding:2px 0}
.tw-trend svg{width:100%;height:42px;display:block;overflow:visible}
.tw-trend p{margin:0;width:100%;text-align:center;color:var(--tw-muted);font:600 8.5px/1.35 var(--tw-mono);letter-spacing:.03em;text-transform:lowercase}
.tw-actions{display:flex;gap:6px;justify-content:flex-end;align-items:center;margin-top:6px}
.tw-btn{all:unset;cursor:pointer;white-space:nowrap;display:inline-flex;align-items:center;justify-content:center;gap:6px;font:800 10px/1.2 var(--tw-mono);letter-spacing:.06em;text-transform:uppercase;color:#1c1305;background:linear-gradient(90deg,#f59e0b,#fbbf24);border:1px solid rgba(253,224,71,.7);border-radius:4px;padding:7px 16px;box-shadow:inset 0 1px 0 rgba(255,255,255,.45),0 0 16px rgba(251,191,36,.16);transition:filter .12s,background .12s,border-color .12s,color .12s}
.tw-btn:hover{filter:brightness(1.08)}
.tw-btn.is-ghost{background:#12101c;color:var(--tw-lav-light);border:1px solid var(--tw-soft);box-shadow:none;font-weight:700;padding:7px 10px;letter-spacing:.04em;text-transform:lowercase}
.tw-btn.is-ghost:hover{border-color:var(--tw-gold);color:var(--tw-gold);background:rgba(251,191,36,.07);filter:none}
.tw-btn:disabled,.tw-btn[aria-disabled="true"]{opacity:.4;cursor:default;filter:none}
.tw-btn svg{width:9px;height:9px;flex:none}
.tw-empty{grid-column:1/-1;display:grid;place-items:center;color:var(--tw-muted);font:600 10px/1.4 var(--tw-mono);text-transform:lowercase;min-height:200px;border:1px dashed var(--tw-soft);border-radius:4px;background:rgba(13,11,21,.5)}
/* Tune screen */
.tw-tune{position:fixed;left:0;right:0;top:var(--tw-top,54px);bottom:var(--tw-bottom,48px);z-index:900;display:grid;grid-template-columns:minmax(0,1fr) 500px;background:#0b0910;color:var(--tw-text);font:12px/1.45 var(--tw-ui)}
.tw-stage{position:relative;display:flex;flex-direction:column;padding:16px 18px 12px;min-width:0;min-height:0;overflow:hidden;border-right:1px solid var(--tw-soft)}
.tw-back{all:unset;cursor:pointer;font:700 9.5px/1.3 var(--tw-mono);letter-spacing:.05em;text-transform:lowercase;color:var(--tw-lav-light)}
.tw-back:hover{color:var(--tw-gold)}
.tw-stage>.tw-tag{align-self:flex-start;margin-top:6px}
.tw-stage h1{margin:5px 0 0;font:800 20px/1.1 var(--tw-mono);letter-spacing:.04em;text-transform:lowercase;color:var(--tw-gold)}
.tw-screen-wrap{flex:1 1 0;position:relative;display:grid;place-items:center;min-height:0;overflow:hidden;margin-top:10px}
.tw-screen{position:relative;border-radius:4px;overflow:hidden;box-shadow:0 0 0 1px var(--tw-line),0 18px 50px rgba(0,0,0,.55)}
.tw-screen canvas{position:absolute;inset:0;width:100%;height:100%;display:block}
.tw-screen svg{position:absolute;inset:0;width:100%;height:100%;pointer-events:none}
.tw-screen-label{position:absolute;left:8px;top:8px;font:600 8.5px/1.3 var(--tw-mono);letter-spacing:.05em;text-transform:lowercase;color:var(--tw-lav-light);background:rgba(9,8,16,.86);border:1px solid var(--tw-soft);border-radius:3px;padding:2px 6px}
.tw-readout{display:flex;gap:0;margin-top:10px;padding-top:8px;border-top:1px solid var(--tw-soft)}
.tw-readout div{display:flex;flex-direction:column;gap:2px;padding:0 16px;border-left:1px solid var(--tw-soft)}
.tw-readout div:first-child{padding-left:0;border-left:0}
.tw-readout span{font:600 8.5px/1.2 var(--tw-mono);letter-spacing:.05em;text-transform:lowercase;color:var(--tw-lav)}
.tw-readout b{font:800 18px/1.1 var(--tw-mono);font-variant-numeric:tabular-nums;color:#fff}
.tw-readout b small{font-size:10px;color:var(--tw-text2);margin-left:2px}
.tw-side{background:var(--tw-surface);border-left:1px solid var(--tw-line);display:flex;flex-direction:column;min-height:0}
.tw-tabs{display:flex;gap:14px;border-bottom:1px solid var(--tw-soft);padding:8px 14px 0;background:linear-gradient(180deg,#151121,#0c0a13)}
.tw-tabs button{all:unset;position:relative;cursor:pointer;padding:5px 2px 7px;font:600 10px/1.2 var(--tw-mono);letter-spacing:.04em;text-transform:lowercase;color:rgba(167,139,250,.72)}
.tw-tabs button:hover{color:#fff}
.tw-tabs button[aria-selected="true"]{color:var(--tw-gold);font-weight:800;box-shadow:none}
.tw-tabs button[aria-selected="true"]::after{content:"";position:absolute;left:0;right:0;bottom:-1px;height:2px;background:var(--tw-gold);box-shadow:0 0 8px rgba(251,191,36,.4)}
.tw-panel{flex:1;overflow:auto;padding:12px 14px}
.tw-rows{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.tw-row{background:#110e1b;border:1px solid var(--tw-soft);border-left:2px solid var(--tw-soft);border-radius:3px;padding:9px 10px 8px;transition:border-color .12s,background .12s}
.tw-row:hover,.tw-row.is-active{background:#161226;border-left-color:var(--tw-lav)}
.tw-row.is-changed{border-left-color:var(--tw-gold);background:rgba(251,191,36,.05)}
.tw-row-top{display:flex;justify-content:space-between;align-items:center;gap:8px}
.tw-row-top span{color:var(--tw-text);font:600 10px/1.3 var(--tw-mono);text-transform:lowercase;letter-spacing:.02em}
.tw-val{display:flex;align-items:baseline;gap:3px}
.tw-val input{all:unset;width:58px;text-align:right;font:800 15px/1.2 var(--tw-mono) !important;font-variant-numeric:tabular-nums;color:#fff !important;background:transparent !important;border:0 !important;border-bottom:1px dashed transparent !important;border-radius:0 !important;padding:0 !important;box-shadow:none !important}
.tw-val input:hover,.tw-val input:focus{border-bottom-color:var(--tw-muted) !important}
.tw-val small{color:var(--tw-text2);font:600 9px var(--tw-mono);min-width:8px}
.tw-row input[type=range]{-webkit-appearance:none;appearance:none;width:100%;height:16px;margin:7px 0 2px;background:transparent;cursor:pointer}
.tw-row input[type=range]::-webkit-slider-runnable-track{height:4px;border-radius:2px;background:linear-gradient(90deg,var(--tw-lav) var(--p,0%),rgba(167,139,250,.18) var(--p,0%))}
.tw-row input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:14px;height:14px;margin-top:-5px;border-radius:50%;background:#fff;border:3px solid var(--tw-lav);box-shadow:none}
.tw-row-foot{display:flex;justify-content:space-between;gap:6px;font:600 8.5px/1.3 var(--tw-mono);color:var(--tw-muted)}
.tw-row-foot button{all:unset;cursor:pointer;color:var(--tw-gold);text-transform:lowercase}
.tw-row-foot button:hover{color:#fff}
.tw-sec{font:700 9.5px/1.3 var(--tw-mono);letter-spacing:.05em;text-transform:lowercase;color:var(--tw-gold);margin:18px 0 8px}
.tw-sec:first-child{margin-top:2px}
.tw-seg{display:inline-flex;border:1px solid var(--tw-soft);border-radius:3px;overflow:hidden}
.tw-seg button{all:unset;cursor:pointer;padding:6px 14px;font:600 10px/1.2 var(--tw-mono);letter-spacing:.03em;text-transform:lowercase;color:rgba(167,139,250,.72)}
.tw-seg button:hover{color:#fff}
.tw-seg button[aria-pressed="true"]{background:rgba(251,191,36,.1);color:var(--tw-gold);box-shadow:inset 0 -2px 0 var(--tw-gold)}
.tw-swatches{display:flex;flex-wrap:wrap;gap:6px;align-items:center}
.tw-sw{all:unset;cursor:pointer;width:26px;height:26px;border:2px solid transparent;border-radius:3px;box-shadow:inset 0 0 0 1px rgba(0,0,0,.28)}
.tw-sw[aria-pressed="true"]{border-color:var(--tw-gold);outline:1px solid var(--tw-gold);outline-offset:1px}
.tw-sw-auto{all:unset;cursor:pointer;height:26px;padding:0 10px;display:inline-flex;align-items:center;font:600 10px/1.2 var(--tw-mono);letter-spacing:.03em;text-transform:lowercase;color:var(--tw-lav-light);border:1px solid var(--tw-soft);border-radius:3px}
.tw-sw-auto:hover{border-color:var(--tw-lav);color:#fff}
.tw-sw-auto[aria-pressed="true"]{border-color:rgba(251,191,36,.5);color:var(--tw-gold);background:rgba(251,191,36,.1)}
.tw-hex{display:flex;align-items:center;gap:8px;margin-top:10px;color:var(--tw-text2);font:600 9px/1.3 var(--tw-mono);text-transform:lowercase}
.tw-hex input[type=color]{all:unset;width:26px;height:26px;cursor:pointer;border:1px solid var(--tw-soft);border-radius:3px;padding:0;background:transparent !important}
.tw-hex input[type=text]{all:unset;width:76px;padding:5px 7px;border:1px solid var(--tw-soft) !important;border-radius:3px !important;background:#090810 !important;color:#fff !important;font:600 10px var(--tw-mono) !important;text-transform:uppercase;box-shadow:none !important}
.tw-help{color:var(--tw-muted);font:500 10px/1.5 var(--tw-mono);margin:10px 0 0}
.tw-foot{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:10px 14px;border-top:1px solid var(--tw-soft);background:linear-gradient(180deg,#120f1d,var(--tw-surface))}
.tw-foot span{color:var(--tw-text2);font:600 9px/1.3 var(--tw-mono);text-transform:lowercase}
.tw-foot div{display:flex;gap:6px}
.tw-foot .tw-btn{padding:7px 14px}
@media (max-width:1180px){.tw-grid{grid-template-columns:1fr}.tw-tune{grid-template-columns:1fr 430px}.tw-rows{grid-template-columns:1fr}}
`;

  const ICON = {
    play: '<svg viewBox="0 0 12 12"><path d="M2 1l9 5-9 5z" fill="currentColor"/></svg>',
    tune: '<svg viewBox="0 0 16 16"><path d="M2 4h7M13 4h1M2 12h1M7 12h7M11 2v4M5 10v4" stroke="currentColor" stroke-width="2" fill="none"/></svg>',
    mark: '<svg viewBox="0 0 24 24"><path d="M6 3h12v18l-6-4.5L6 21z" fill="none" stroke="currentColor" stroke-width="2" stroke-linejoin="round"/></svg>',
    markOn: '<svg viewBox="0 0 24 24"><path d="M6 3h12v18l-6-4.5L6 21z" fill="currentColor" stroke="currentColor" stroke-width="2" stroke-linejoin="round"/></svg>',
  };
  const esc = (s) => String(s ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
  const num = (n) => (n == null ? "—" : Math.round(n).toLocaleString("en-US"));
  const FAV = "__fav";

  // In-round Parameters window: same Tune layout, as a centred box over the round.
  const MODAL_STYLE = `
.tw-modal{position:fixed;inset:0;z-index:2147482000;display:grid;place-items:center;background:rgba(4,3,7,.8);color:#f4f4f8;font:12px/1.45 "Inter",-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,system-ui,sans-serif}
.tw-modal *{box-sizing:border-box}
.tw-modal .tw-tune{position:relative;inset:auto;width:min(1520px,96vw);height:min(880px,94vh);border:1px solid var(--tw-line);border-radius:4px;overflow:hidden;box-shadow:0 30px 90px rgba(0,0,0,.82),0 0 0 1px rgba(0,0,0,.4)}
.tw-x{all:unset;cursor:pointer;position:absolute;right:12px;top:10px;width:30px;height:30px;display:grid;place-items:center;font:600 18px/1 var(--tw-mono);color:var(--tw-lav-light);background:#12101c;border:1px solid var(--tw-soft);border-radius:3px;z-index:2}
.tw-x:hover{color:var(--tw-gold);border-color:var(--tw-gold)}
.tw-warn{color:var(--tw-gold)!important}
`;
  let api = null, root = null, state = null;
  let filter = "all";
  let tune = null; // lobby Tune controller
  const requested = new Set();
  let resizeObs = null, drawQueued = 0;

  function injectCss() {
    if (document.getElementById("tw-style")) return;
    const st = document.createElement("style");
    st.id = "tw-style";
    st.textContent = STYLE + MODAL_STYLE;
    document.head.appendChild(st);
  }

  // ---- drawing (the game's own projection) -------------------------------------------------
  // project(values, w, h) gives the drill exactly as the game's 103-degree camera sees it on a
  // w x h screen. A canvas that is not 16:9 shows the middle of a 16:9 screen at true scale.
  function paint(canvas, project, draw, values, ballColor, backdrop) {
    const w = canvas.clientWidth, h = canvas.clientHeight;
    if (!w || !h) return null;
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    if (canvas.width !== Math.round(w * dpr)) canvas.width = Math.round(w * dpr);
    if (canvas.height !== Math.round(h * dpr)) canvas.height = Math.round(h * dpr);
    const ctx = canvas.getContext("2d");
    const sh = Math.max(h, w * 9 / 16), sw = sh * 16 / 9;
    const layout = project(values, sw, sh);
    if (!layout) return null;
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, w, h);
    ctx.save();
    ctx.translate(-(sw - w) / 2, -(sh - h) / 2);
    draw(ctx, layout, ballColor);
    ctx.restore();
    crosshair(ctx, w / 2, h / 2, backdrop === "white" ? "#111" : "#fff");
    // marks() works in canvas coordinates
    return { ...layout, ox: -(sw - w) / 2, oy: -(sh - h) / 2 };
  }
  function crosshair(ctx, x, y, color) {
    ctx.save(); ctx.strokeStyle = color; ctx.lineWidth = 2; ctx.globalAlpha = .85;
    ctx.beginPath(); ctx.moveTo(x - 7, y); ctx.lineTo(x - 2, y); ctx.moveTo(x + 2, y); ctx.lineTo(x + 7, y);
    ctx.moveTo(x, y - 7); ctx.lineTo(x, y - 2); ctx.moveTo(x, y + 2); ctx.lineTo(x, y + 7); ctx.stroke(); ctx.restore();
  }

  // ---- Tune screen (shared by the lobby and the in-round Parameters window) -----------------
  // o = { title, tag, rows, values, h (helpers: project, draw, clamp, format, label, colors,
  //       getBackdrop, setBackdrop), ballColor(), setBallColor(c), live(values|null) (save as you
  //       drag, or null), primary: {label, run(values), ready(values)}, note(values),
  //       back: {label, run} | null, close() | null }
  function createTune(host, o) {
    const t = { values: { ...o.values }, tab: "drill", active: null, timer: 0, raf: 0, ro: null };
    const H = o.h;
    const valueOf = (r) => t.values[r.key] ?? r.def;
    const isChanged = (r) => Math.abs(valueOf(r) - r.def) > 1e-9;
    const pct = (r, v) => { const span = r.tunable.max - r.tunable.min; return span > 0 ? Math.min(100, Math.max(0, (v - r.tunable.min) / span * 100)) : 0; };
    const out = () => { const v = {}; for (const r of o.rows) if (isChanged(r)) v[r.key] = valueOf(r); return v; };

    function flush() {
      clearTimeout(t.timer); t.timer = 0;
      o.live?.(out());
    }
    function setValue(r, v, now) {
      if (!Number.isFinite(v)) return;
      const c = H.clamp(r, v);
      if (Math.abs(c - r.def) > 1e-9) t.values[r.key] = c; else delete t.values[r.key];
      syncRow(r); syncFoot(); queue();
      if (o.live) { clearTimeout(t.timer); t.timer = setTimeout(flush, now ? 0 : 150); }
    }

    function rowHtml(r) {
      const v = valueOf(r), changed = isChanged(r), lab = H.label(r), u = r.unit || "";
      return `<div class="tw-row${changed ? " is-changed" : ""}" data-row="${esc(r.key)}" data-field="${esc(r.tunable.field)}">
        <div class="tw-row-top"><span>${esc(lab)}</span><label class="tw-val"><input type="text" inputmode="decimal" value="${esc(H.format(r, v))}" aria-label="${esc(lab)}"><small>${esc(u)}</small></label></div>
        <input type="range" min="${r.tunable.min}" max="${r.tunable.max}" step="${r.tunable.step}" value="${v}" style="--p:${pct(r, v)}%" aria-label="${esc(lab)} slider">
        <div class="tw-row-foot"><span>${esc(H.format(r, r.tunable.min))}${esc(u)}</span>${changed ? `<button type="button" data-act="reset-row">Reset to ${esc(H.format(r, r.def))}</button>` : ""}<span>${esc(H.format(r, r.tunable.max))}${esc(u)}</span></div></div>`;
    }
    function syncRow(r) {
      const el = host.querySelector(`.tw-row[data-row="${CSS.escape(r.key)}"]`);
      if (!el) return;
      const v = valueOf(r), changed = isChanged(r);
      el.classList.toggle("is-changed", changed);
      const text = el.querySelector('input[type="text"]');
      if (document.activeElement !== text) text.value = H.format(r, v);
      const range = el.querySelector('input[type="range"]');
      range.value = v; range.style.setProperty("--p", pct(r, v) + "%");
      const foot = el.querySelector(".tw-row-foot"), btn = foot.querySelector("button");
      if (changed && !btn) foot.children[0].insertAdjacentHTML("afterend", `<button type="button" data-act="reset-row">Reset to ${esc(H.format(r, r.def))}</button>`);
      if (!changed && btn) btn.remove();
    }
    function syncFoot() {
      const n = o.rows.filter(isChanged).length, el = host.querySelector(".tw-foot span");
      if (el) { const note = o.note?.(out(), n); el.textContent = note?.text ?? (n ? `${n} changed from default` : "All at default"); el.classList.toggle("tw-warn", !!note?.warn); }
      host.querySelector('[data-act="reset-all"]')?.setAttribute("aria-disabled", String(!n));
      const p = host.querySelector('[data-act="primary"]');
      if (p) p.setAttribute("aria-disabled", String(!(o.primary.ready?.(out()) ?? true)));
    }
    function lookHtml() {
      const bc = o.ballColor(), presets = H.colors || [], bd = H.getBackdrop();
      return `<div class="tw-sec">Background</div>
        <div class="tw-seg" role="group">${[["white", "White room"], ["black", "Dark room"]].map(([k, l]) => `<button type="button" data-bg="${k}" aria-pressed="${bd === k}">${l}</button>`).join("")}</div>
        <p class="tw-help">The room around the targets, in every Target Workshop drill.</p>
        <div class="tw-sec">Target colour</div>
        <div class="tw-swatches"><button type="button" class="tw-sw-auto" data-color="" aria-pressed="${bc == null}">Drill's own</button>
          ${presets.map((p) => `<button type="button" class="tw-sw" data-color="${esc(p.value)}" title="${esc(p.label)}" aria-pressed="${bc === p.value}" style="background:${esc(p.value)}"></button>`).join("")}</div>
        <div class="tw-hex">Custom <input type="color" value="${esc(bc || "#a78bfa")}" aria-label="Pick a custom colour"><input type="text" value="${esc((bc || "").toUpperCase())}" placeholder="#a78bfa" maxlength="7" aria-label="Colour code"></div>
        <p class="tw-help">Used for the targets in every Target Workshop drill.</p>`;
    }
    function render() {
      const drill = o.rows.length
        ? `<div class="tw-sec">${esc(o.title || "Drill")} · the preview follows every change</div><div class="tw-rows">${o.rows.map(rowHtml).join("")}</div>
           <p class="tw-help">Hover a setting to see what it changes on the screen.${o.help ? " " + esc(o.help) : ""}</p>`
        : `<p class="tw-help">This drill has no adjustable settings. The Look tab still applies.</p>`;
      host.innerHTML = `<div class="tw-tune">${o.close ? `<button type="button" class="tw-x" data-act="close" aria-label="Close">×</button>` : ""}
        <section class="tw-stage">${o.back ? `<button type="button" class="tw-back" data-act="back">← ${esc(o.back.label)}</button>` : `<span class="tw-back" style="cursor:default">Parameters</span>`}
          <h1>${esc(o.title || "")}</h1>${o.tag ? `<span class="tw-tag">${esc(o.tag)}</span>` : ""}
          <div class="tw-screen-wrap"><div class="tw-screen"><canvas></canvas><svg></svg><span class="tw-screen-label">Your screen · 103° FOV · true scale</span></div></div>
          <div class="tw-readout"></div></section>
        <aside class="tw-side"><div class="tw-tabs" role="tablist">${[["drill", "Drill"], ["look", "Look"]].map(([k, l]) => `<button type="button" role="tab" data-tab="${k}" aria-selected="${t.tab === k}">${l}</button>`).join("")}</div>
          <div class="tw-panel">${t.tab === "drill" ? drill : lookHtml()}</div>
          <div class="tw-foot"><span></span><div><button type="button" class="tw-btn is-ghost" data-act="reset-all">Reset</button><button type="button" class="tw-btn" data-act="primary">${ICON.play} ${esc(o.primary.label)}</button></div></div></aside></div>`;
      syncFoot(); fit(); queue();
    }
    function fit() {
      o.fitBars?.(host);
      const wrap = host.querySelector(".tw-screen-wrap"), scr = host.querySelector(".tw-screen");
      if (!wrap || !scr) return;
      const W = wrap.clientWidth, Hh = wrap.clientHeight;
      let w = W, h = W * 9 / 16;
      if (h > Hh) { h = Hh; w = Hh * 16 / 9; }
      scr.style.width = Math.floor(w) + "px"; scr.style.height = Math.floor(h) + "px";
    }
    function queue() { if (!t.raf) t.raf = requestAnimationFrame(() => { t.raf = 0; draw(); }); }
    function draw() {
      const scr = host.querySelector(".tw-screen");
      if (!scr) return;
      const cv = scr.querySelector("canvas"), svg = scr.querySelector("svg");
      const L = paint(cv, (v, w, h) => H.project(v, w, h), H.draw, t.values, o.ballColor(), H.getBackdrop());
      svg.setAttribute("viewBox", `0 0 ${cv.clientWidth} ${cv.clientHeight}`);
      svg.innerHTML = L ? `<g transform="translate(${L.ox} ${L.oy})">${marks(L)}</g>` : "";
      const f = L?.facts || {}, deg = (v) => (v == null ? null : v.toFixed(1) + "<small>°</small>");
      const dist = o.rows.find((r) => r.tunable.field === "distance");
      const items = [["Target size", deg(f.ballDeg)], ["Gap side to side", deg(f.stepDegX)], ["Gap up and down", deg(f.stepDegY)],
        ["Distance", f.distance == null ? null : (dist ? H.format(dist, f.distance) : f.distance.toFixed(1)) + "<small>m</small>"]].filter(([, v]) => v);
      const ro = host.querySelector(".tw-readout");
      if (ro) ro.innerHTML = items.map(([a, b]) => `<div><span>${a}</span><b>${b}</b></div>`).join("");
    }
    // Highlights for the setting under the mouse.
    function marks(L) {
      const field = t.active, s = [];
      if (!field || !L.focus) return "";
      const mine = L.targets.filter((x) => x.owner.kind === L.focus.kind && x.owner.id === L.focus.id), lit = mine.filter((x) => x.lit);
      const line = (x1, y1, x2, y2, dash) => s.push(`<line x1="${x1}" y1="${y1}" x2="${x2}" y2="${y2}" stroke="#fbbf24" stroke-width="2" ${dash ? 'stroke-dasharray="6 5"' : ""}/>`);
      const ring = (x) => s.push(`<circle cx="${x.center.x}" cy="${x.center.y}" r="${x.radius + 6}" fill="none" stroke="#fbbf24" stroke-width="2"/>`);
      const tag = (x, y, text) => s.push(`<g><rect x="${x - text.length * 3.6 - 8}" y="${y - 11}" width="${text.length * 7.2 + 16}" height="22" fill="#000c"/><text x="${x}" y="${y + 4}" fill="#fbbf24" font-size="12" font-weight="700" text-anchor="middle" font-family="Inter,Segoe UI">${esc(text)}</text></g>`);
      const row = o.rows.find((r) => r.tunable.field === field);
      const label = row ? `${H.format(row, valueOf(row))} ${row.unit || ""}`.trim() : "";
      const cell = (c, r) => mine.find((x) => x.cell?.col === c && x.cell?.row === r);
      const lastRow = Math.max(0, ...mine.map((x) => x.cell?.row ?? 0));
      if (field === "spacingX" || field === "spacing") {
        const a = cell(0, lastRow), b = cell(1, lastRow);
        if (a && b) { const y = Math.min(a.center.y, b.center.y) - a.radius - 18; line(a.center.x, y, b.center.x, y); line(a.center.x, y - 5, a.center.x, y + 5); line(b.center.x, y - 5, b.center.x, y + 5); tag((a.center.x + b.center.x) / 2, y - 16, `${label}  ${L.facts.stepDegX?.toFixed(1) ?? "—"}°`); }
      }
      if (field === "spacingY" || field === "spacing") {
        const a = cell(0, 0), b = cell(0, 1);
        if (a && b) { const x = a.center.x - a.radius - 20; line(x, a.center.y, x, b.center.y); line(x - 5, a.center.y, x + 5, a.center.y); line(x - 5, b.center.y, x + 5, b.center.y); tag(x - 62, (a.center.y + b.center.y) / 2, `${label}  ${L.facts.stepDegY?.toFixed(1) ?? "—"}°`); }
      } else if (field === "radius") {
        const sp = lit.filter((x) => x.shape === "sphere");
        sp.forEach(ring);
        const x = sp.sort((p, q) => q.center.x - p.center.x)[0];
        if (x) tag(x.center.x + x.radius + 70, x.center.y, `${label}${L.facts.ballDeg != null ? "  " + L.facts.ballDeg.toFixed(1) + "°" : ""}`);
      } else if (field === "distance") {
        const y = Math.max(...mine.map((x) => x.center.y + (x.shape === "sphere" ? x.radius : x.height * .38)));
        if (Number.isFinite(y)) { line(L.width / 2, L.height - 10, L.width / 2, y + 8, true); tag(L.width / 2, (L.height + y) / 2, label); }
      } else if (field === "width" || field === "height") {
        const r = L.regions?.[0];
        if (r) s.push(`<polygon points="${r.map((p) => `${p.x},${p.y}`).join(" ")}" fill="#fbbf2414" stroke="#fbbf24" stroke-width="2" stroke-dasharray="6 5"/>`);
      } else if (field !== "duration" && field !== "spacing") lit.forEach(ring);
      return s.join("");
    }
    function setColor(c) {
      o.setBallColor(c);
      if (t.tab === "look") { const p = host.querySelector(".tw-panel"); if (p) p.innerHTML = lookHtml(); }
      queue();
    }

    function onClick(e) {
      const b = e.target.closest("button");
      if (!b || !host.contains(b)) return;
      const act = b.dataset.act;
      if (b.dataset.tab) { t.tab = b.dataset.tab; render(); return; }
      if (b.dataset.bg) { H.setBackdrop(b.dataset.bg); host.querySelectorAll("[data-bg]").forEach((x) => x.setAttribute("aria-pressed", String(x.dataset.bg === H.getBackdrop()))); queue(); return; }
      if (b.dataset.color !== undefined) { setColor(b.dataset.color || null); return; }
      if (act === "reset-row") { const r = o.rows.find((x) => x.key === b.closest(".tw-row").dataset.row); r && setValue(r, r.def, true); return; }
      if (act === "reset-all") { if (!o.rows.some(isChanged)) return; t.values = {}; o.rows.forEach(syncRow); syncFoot(); queue(); if (o.live) flush(); return; }
      if (act === "primary") { if (b.getAttribute("aria-disabled") === "true") return; if (o.live) flush(); o.primary.run(out()); return; }
      if (act === "back") { if (o.live) flush(); o.back.run(); return; }
      if (act === "close") { o.close?.(); }
    }
    function onInput(e) {
      const el = e.target, rowEl = el.closest(".tw-row");
      if (rowEl && el.type === "range") { const r = o.rows.find((x) => x.key === rowEl.dataset.row); r && setValue(r, Number(el.value), false); }
      if (el.type === "color") setColor(el.value.toLowerCase());
    }
    function onChange(e) {
      const el = e.target, rowEl = el.closest(".tw-row");
      if (rowEl && el.type === "text") {
        const r = o.rows.find((x) => x.key === rowEl.dataset.row), v = Number(el.value.replace(",", "."));
        if (r) { if (el.value.trim() && Number.isFinite(v)) setValue(r, v, true); el.value = H.format(r, valueOf(r)); }
      }
      if (el.type === "range" && o.live) flush();
      if (el.type === "text" && el.closest(".tw-hex")) {
        const v = el.value.trim(), hex = (v.startsWith("#") ? v : "#" + v).toLowerCase();
        if (/^#[0-9a-f]{6}$/.test(hex)) setColor(hex); else el.value = (o.ballColor() || "").toUpperCase();
      }
    }
    function onKey(e) {
      if (!host.isConnected) return;
      if (e.key === "Escape") {
        e.preventDefault(); e.stopPropagation();
        if (o.back) { if (o.live) flush(); o.back.run(); } else o.close?.();
        return;
      }
      if (e.key === "Enter" && host.contains(e.target) && e.target.matches?.('input[type="text"]')) e.target.blur();
    }
    function onOver(e) {
      const rowEl = e.target.closest?.(".tw-row"), f = rowEl ? rowEl.dataset.field : null;
      if (f === t.active) return;
      host.querySelectorAll(".tw-row.is-active").forEach((x) => x.classList.remove("is-active"));
      rowEl?.classList.add("is-active");
      t.active = f; queue();
    }
    host.addEventListener("click", onClick);
    host.addEventListener("input", onInput);
    host.addEventListener("change", onChange);
    host.addEventListener("pointerover", onOver);
    window.addEventListener("keydown", onKey, true);
    t.ro = new ResizeObserver(() => { fit(); queue(); });
    t.ro.observe(host);
    render();
    return {
      redraw: queue,
      flush,
      setRows(rows, values) { o.rows = rows; if (values) t.values = { ...values }; render(); },
      refreshLook() { if (t.tab === "look") { const p = host.querySelector(".tw-panel"); if (p) p.innerHTML = lookHtml(); } syncFoot(); queue(); },
      destroy() {
        if (o.live && t.timer) flush();
        cancelAnimationFrame(t.raf);
        t.ro.disconnect();
        window.removeEventListener("keydown", onKey, true);
        host.removeEventListener("click", onClick);
        host.removeEventListener("input", onInput);
        host.removeEventListener("change", onChange);
        host.removeEventListener("pointerover", onOver);
        host.innerHTML = "";
      },
    };
  }

  // Lobby helpers for the Tune controller.
  const lobbyHelpers = (code) => ({
    project: (v, w, h) => api.project(code, v, w, h, api.getBackdrop()), draw: (x, l, bc) => api.draw(x, l, bc),
    clamp: (r, v) => api.clamp(r, v), format: (r, v) => api.format(r, v), label: (r) => api.label(r), colors: api.colors,
    getBackdrop: () => api.getBackdrop(), setBackdrop: (v) => { api.setBackdrop(v); state.backdrop = api.getBackdrop(); },
  });
  function fitBars(host) {
    const el = host.querySelector(".tw-tune");
    if (!el || !root) return;
    // Keep the Tune screen between the fixed rmpc tab strip and the bottom status/search bar.
    const bar = document.querySelector(".obs-tabbar");
    const barBottom = bar && !bar.hidden ? bar.getBoundingClientRect().bottom + 8 : 0;
    const top = Math.max(root.getBoundingClientRect().top, barBottom);
    const foot = [...document.querySelectorAll("footer, .hall-bottombar")].map((e) => e.getBoundingClientRect()).filter((r) => r.height > 20 && r.height < 120 && r.bottom >= window.innerHeight - 2);
    const bottom = foot.length ? window.innerHeight - Math.min(...foot.map((r) => r.top)) : 50;
    el.style.setProperty("--tw-top", Math.max(0, Math.round(top)) + "px");
    el.style.setProperty("--tw-bottom", Math.max(0, Math.round(bottom)) + "px");
  }

  // ---- list page ----------------------------------------------------------------------------
  function sparkline(scores) {
    if (scores.length < 2) return `<p>${scores.length ? "One run so far: your trend starts after the next" : "Play once to start your trend"}</p>`;
    const W = 400, Hh = 64, lo = Math.min(...scores) * .96, hi = Math.max(...scores) * 1.02 || 1;
    const pts = scores.map((v, i) => [4 + i * (W - 8) / (scores.length - 1), Hh - 6 - (v - lo) / (hi - lo || 1) * (Hh - 14)]);
    const best = Math.max(...scores), by = Hh - 6 - (best - lo) / (hi - lo || 1) * (Hh - 14), last = pts[pts.length - 1];
    const area = `M${pts[0][0]},${Hh} ` + pts.map((p) => `L${p[0]},${p[1]}`).join(" ") + ` L${last[0]},${Hh} Z`;
    return `<svg viewBox="0 0 ${W} ${Hh}" preserveAspectRatio="none" aria-label="Score trend, last ${scores.length} runs">
      <defs><linearGradient id="twg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fbbf24" stop-opacity=".22"/><stop offset="1" stop-color="#fbbf24" stop-opacity="0"/></linearGradient></defs>
      <line x1="0" x2="${W}" y1="${by}" y2="${by}" stroke="#ffffff22" stroke-dasharray="4 4" vector-effect="non-scaling-stroke"/>
      <path d="${area}" fill="url(#twg)"/>
      <polyline points="${pts.map((p) => p.join(",")).join(" ")}" fill="none" stroke="#fbbf24" stroke-width="1.8" vector-effect="non-scaling-stroke"/>
      <circle cx="${last[0]}" cy="${last[1]}" r="3.5" fill="#0d0b15" stroke="#fbbf24" stroke-width="2" vector-effect="non-scaling-stroke"/></svg>`;
  }
  function isCustom(code) {
    const t = api.tunables(code);
    return !!t && t.rows.some((r) => t.values[r.key] != null && Math.abs(t.values[r.key] - r.def) > 1e-9);
  }
  function visibleItems() {
    return state.items.filter((it) => it.match && (filter === "all" || (filter === FAV ? state.favorites.includes(it.shareCode) : it.facts?.skill === filter)));
  }
  function renderList() {
    const skills = [...new Set(state.items.map((it) => it.facts?.skill).filter(Boolean))];
    if (filter !== "all" && filter !== FAV && !skills.includes(filter)) filter = "all";
    const chip = (key, label, n) => `<button type="button" data-filter="${esc(key)}" aria-pressed="${filter === key}">${esc(label)}${n != null ? `<i>${n}</i>` : ""}</button>`;
    const items = visibleItems(), q = state.query.trim();
    let body;
    if (state.status === "loading") body = `<div class="tw-empty">Loading target tasks…</div>`;
    else if (state.status === "error") body = `<div class="tw-empty"><p class="tw-note">Could not load target tasks. <button type="button" data-act="retry">Try again</button></p></div>`;
    else if (!items.length) body = `<div class="tw-empty">${q ? "No matching target tasks." : filter === FAV ? "No favorites yet: click the bookmark on a task." : "No target tasks yet."}</div>`;
    else body = items.map(card).join("");
    root.innerHTML = `<div class="tw-page">
      <div class="tw-head"><div><div class="tw-kicker">Train the basics · precision, reactions, tracking</div><h1 class="tw-title">Target Workshop</h1></div>
        <div class="tw-chips" role="group" aria-label="Filter">${chip("all", "All", state.items.length)}${skills.map((s) => chip(s, s, state.items.filter((it) => it.facts?.skill === s).length)).join("")}${chip(FAV, "Favorites", state.favorites.filter((c) => state.items.some((it) => it.shareCode === c)).length)}</div></div>
      ${q ? `<p class="tw-note">Search "${esc(q)}" · ${items.length} tasks <button type="button" data-act="clear">Clear search</button></p>` : ""}
      <div class="tw-grid">${body}</div></div>`;
    queueDraw();
  }
  function card(it) {
    const f = it.facts, fav = state.favorites.includes(it.shareCode);
    const custom = it.doc === "ready" && isCustom(it.shareCode);
    return `<article class="tw-card${it.shareCode === state.selected ? " is-on" : ""}" data-code="${esc(it.shareCode)}" tabindex="0" aria-label="${esc(it.name)}">
      <div class="tw-pv"><canvas data-pv="${esc(it.shareCode)}"></canvas>
        ${f ? `<span class="tw-tag">${esc(f.skill)} / ${esc(f.form)}</span><span class="tw-len">${esc(f.length)}</span>` : ""}
        ${custom ? `<span class="tw-custom" title="You changed this drill's settings">Tuned</span>` : ""}</div>
      <div class="tw-body">
        <div class="tw-name"><h2>${esc(it.name)}</h2><button type="button" class="tw-fav${fav ? " is-on" : ""}" data-act="fav" title="${fav ? "Remove from favorites" : "Add to favorites"}" aria-pressed="${fav}">${fav ? ICON.markOn : ICON.mark}</button></div>
        <p class="tw-desc">${esc(it.description || f?.summary || "")}</p>
        <div class="tw-stats"><div><span>Best</span><b class="${it.best == null ? "is-none" : ""}">${num(it.best)}</b></div>
          <div><span>Accuracy</span><b class="${it.accuracy == null ? "is-none" : ""}">${it.accuracy == null ? "—" : Math.round(it.accuracy) + "%"}</b></div>
          <div><span>Runs</span><b>${it.attempts}</b></div></div>
        <div class="tw-trend">${sparkline(it.scores)}</div>
        <div class="tw-actions"><button type="button" class="tw-btn is-ghost" data-act="tune" ${it.doc === "ready" ? "" : 'aria-disabled="true"'}>${ICON.tune} Tune</button>
          <button type="button" class="tw-btn" data-act="play" ${state.paused ? 'aria-disabled="true"' : ""}>${ICON.play} Play</button></div>
      </div></article>`;
  }
  function queueDraw() {
    if (drawQueued) return;
    drawQueued = requestAnimationFrame(() => { drawQueued = 0; drawAll(); });
  }
  function drawAll() {
    if (!root || !state) return;
    if (tune) { tune.redraw(); return; }
    for (const cv of root.querySelectorAll("canvas[data-pv]")) {
      const code = cv.dataset.pv, it = state.items.find((x) => x.shareCode === code);
      if (!it || it.doc !== "ready") continue;
      const tn = api.tunables(code);
      paint(cv, (v, w, h) => api.project(code, v, w, h, state.backdrop), api.draw, tn ? tn.values : {}, state.ballColor, state.backdrop);
    }
  }

  // ---- lobby Tune page ----------------------------------------------------------------------
  function openTune(code) {
    const tn = api.tunables(code), it = state.items.find((x) => x.shareCode === code);
    if (!tn) return;
    api.select(code);
    root.innerHTML = "";
    const host = document.createElement("div");
    root.appendChild(host);
    tune = createTune(host, {
      title: it?.name, tag: it?.facts ? `${it.facts.skill} / ${it.facts.form} · ${it.facts.length}` : "",
      rows: tn.rows, values: tn.values, h: lobbyHelpers(code), fitBars,
      ballColor: () => state.ballColor, setBallColor: (c) => { api.setBallColor(c); state.ballColor = c; },
      live: (v) => api.tunables(code)?.set(v),
      help: "Runs with changed settings still go into Training History.",
      primary: { label: "Save & play", ready: () => !state.paused, run: () => { closeTune(); api.play(code); } },
      back: { label: "Back to Target Workshop", run: () => closeTune() },
      close: null,
    });
    tune.code = code;
  }
  function closeTune() {
    if (!tune) return;
    const t = tune; tune = null;
    t.destroy();
    if (root) renderList();
  }

  function onClick(e) {
    if (tune) return;
    const t = e.target.closest("button, [data-code]");
    if (!t || !root.contains(t)) return;
    if (t.matches("[data-filter]")) { filter = t.dataset.filter; renderList(); return; }
    const act = t.dataset.act;
    if (act === "retry") return api.retry();
    if (act === "clear") return api.clearQuery();
    const cardEl = t.closest("[data-code]");
    if (!cardEl) return;
    const code = cardEl.dataset.code;
    if (act === "fav") { api.favorite(code); return; }
    if (act === "tune") { if (t.getAttribute("aria-disabled") !== "true") openTune(code); return; }
    if (act === "play") { if (!state.paused) api.play(code); return; }
    if (code !== state.selected) api.select(code);
  }
  function onKey(e) {
    if (tune || !root?.isConnected) return;
    if (e.key === "Enter" && e.target.classList?.contains("tw-card") && root.contains(e.target)) api.play(e.target.dataset.code);
  }

  // ---- lifecycle ----------------------------------------------------------------------------
  function mount(el, a) {
    if (a) api = a;
    if (!el) { unmount(); return; }
    if (el === root) return;
    unmount();
    injectCss();
    root = el;
    root.addEventListener("click", onClick);
    window.addEventListener("keydown", onKey, true);
    resizeObs = new ResizeObserver(() => queueDraw());
    resizeObs.observe(root);
    update(api.state());
  }
  function unmount() {
    if (!root) return;
    if (tune) { const t = tune; tune = null; t.destroy(); }
    resizeObs?.disconnect(); resizeObs = null;
    window.removeEventListener("keydown", onKey, true);
    root.removeEventListener("click", onClick);
    root = null;
  }
  function update(s) {
    state = s;
    if (!root || !api) return;
    for (const it of s.items) if (!requested.has(it.shareCode)) { requested.add(it.shareCode); api.ensure(it.shareCode); }
    if (tune) {
      if (!s.items.some((it) => it.shareCode === tune.code)) closeTune();
      else tune.redraw();
      return;
    }
    renderList();
  }

  // ---- in-round Parameters window (the game's TunablesDialog, marker aim-tw-dialog) ----------
  // ctx = { props (rows, values, doc, mode "pause"|"start", localProgress, title, ballColor),
  //         emit(name, payload), helpers {project, draw, clamp, format, label, colors, getBackdrop, setBackdrop} }
  function dialog(el, ctx) {
    injectCss();
    const P = ctx.props, mode = P.mode;
    const same = (a, b) => {
      for (const x of new Set([...Object.keys(a || {}), ...Object.keys(b || {})])) {
        const p = a?.[x], q = b?.[x];
        if (p == null && q == null) continue;
        if (p == null || q == null || Math.abs(p - q) > 1e-9) return false;
      }
      return true;
    };
    const wrap = document.createElement("div");
    wrap.className = "tw-modal";
    wrap.setAttribute("role", "dialog"); wrap.setAttribute("aria-modal", "true"); wrap.dataset.role = "tunables-dialog"; wrap.dataset.mode = mode;
    el.appendChild(wrap);
    wrap.addEventListener("click", (e) => { if (e.target === wrap) ctx.emit("close"); });
    const ranked = !!P.localProgress;
    const c = createTune(wrap, {
      title: P.title, tag: "", rows: P.rows, values: P.values || {}, h: ctx.helpers,
      ballColor: () => ctx.props.ballColor ?? null,
      setBallColor: (col) => {
        // Saved colour (used when a drill loads) + the round's display setting (live). Worker Test's
        // game thread only sees the display setting through a forwarded storage event.
        ctx.helpers.setColor?.(col);
        ctx.emit("update:ballColor", col);
        setTimeout(() => window.__aimWorkerStorageEvent?.("al-display-settings-v1"), 30);
      },
      live: mode === "pause" ? null : (v) => ctx.emit("update", v),
      help: mode === "pause" ? "Changes apply when the drill restarts." : ranked ? "Runs with changed settings still go into Training History." : "",
      note: (v, n) => {
        if (mode === "pause") return same(v, ctx.props.values) ? { text: "Same as this run" } : { text: ranked ? "Restart to use the new settings" : "After restarting with these, the run is unranked", warn: !ranked && n > 0 };
        if (!ranked && n > 0) return { text: `${n} changed: this run is unranked`, warn: true };
        return null;
      },
      primary: mode === "pause"
        ? { label: "Restart with new settings", ready: (v) => !same(v, ctx.props.values), run: (v) => ctx.emit("apply", v) }
        : mode === "start" ? { label: "Start training", run: () => ctx.emit("start") }
        : { label: "Done", run: () => ctx.emit("close") },
      back: null,
      close: () => ctx.emit("close"),
    });
    return {
      refresh() { c.refreshLook(); },
      destroy() { c.destroy(); wrap.remove(); },
    };
  }

  window.__aimTargetWorkshop = { mount, update, dialog };
  // The lobby may have mounted the tab before this script ran.
  const late = document.querySelector(".tw-root");
  if (late && window.__aimTWApi) mount(late, window.__aimTWApi);
})();

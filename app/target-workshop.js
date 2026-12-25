// Target Workshop (lobby tab), rebuilt: r11 cinematic stage (one focal task + a rail of tasks) + full-page Tune screen.
// The lobby (ChJ6FlD4.js HallView, marker aim-target-workshop-rebuild) renders an empty
// <div class="tw-root"> and hands this file an API: state(), play, favorite, tunables, and the
// game's own 103-degree projection (project/draw). Every preview here is that projection, so a
// target drawn here has the same size and spacing, relative to the screen, as in a run.
(() => {
  if (window.__aimTargetWorkshop) return;

  const STYLE = `
.tw-root{position:relative;grid-column:1/-1;min-height:calc(100vh - 140px);width:100%;color:#f4f5f7;font:14px "Segoe UI",sans-serif}
.tw-root *{box-sizing:border-box}
.tw-page{padding:26px 32px 30px;display:flex;flex-direction:column;gap:18px;min-height:inherit}
.tw-head{display:flex;justify-content:space-between;align-items:flex-end;gap:20px;flex-wrap:wrap}
.tw-kicker{font:700 11px var(--es-head,"Bahnschrift");letter-spacing:.14em;text-transform:uppercase;color:#9aa1ae}
.tw-title{margin:4px 0 0;font:900 38px/1 var(--es-head,"Bahnschrift");letter-spacing:.02em;text-transform:uppercase;color:#fff}
/* Tune screen */
.tw-tune{position:fixed;left:0;right:0;top:var(--tw-top,64px);bottom:var(--tw-bottom,50px);z-index:900;display:grid;grid-template-columns:minmax(0,1fr) 520px;background:#090b0f}
.tw-stage{position:relative;display:flex;flex-direction:column;padding:24px 30px 20px;min-width:0;min-height:0;overflow:hidden}
.tw-back{all:unset;cursor:pointer;font:700 11px var(--es-head,"Bahnschrift");letter-spacing:.14em;text-transform:uppercase;color:#9aa1ae}.tw-back:hover{color:#fff}
.tw-stage>.tw-tag{align-self:flex-start}
.tw-stage h1{margin:8px 0 6px;font:900 38px/1 var(--es-head,"Bahnschrift");letter-spacing:.02em;text-transform:uppercase}
.tw-screen-wrap{flex:1 1 0;position:relative;display:grid;place-items:center;min-height:0;overflow:hidden;margin-top:14px}
.tw-screen{position:relative;box-shadow:0 0 0 1px #343b4a,0 20px 60px #0008}
.tw-screen canvas{position:absolute;inset:0;width:100%;height:100%;display:block}
.tw-screen svg{position:absolute;inset:0;width:100%;height:100%;pointer-events:none}
.tw-screen-label{position:absolute;left:10px;top:8px;font:700 10px var(--es-head,"Bahnschrift");letter-spacing:.14em;text-transform:uppercase;color:#fff;background:#000a;padding:3px 7px}
.tw-readout{display:flex;gap:30px;margin-top:16px}
.tw-readout div{display:flex;flex-direction:column;gap:2px}
.tw-readout span{font:700 10px var(--es-head,"Bahnschrift");letter-spacing:.14em;text-transform:uppercase;color:#9aa1ae}
.tw-readout b{font:800 26px/1 var(--es-head,"Bahnschrift");font-variant-numeric:tabular-nums}
.tw-readout b small{font-size:13px;color:#9aa1ae;margin-left:3px}
.tw-side{background:#10131a;border-left:3px solid #ff4655;display:flex;flex-direction:column;min-height:0}
.tw-tabs{display:flex;border-bottom:1px solid #272d39;padding:18px 26px 0}
.tw-tabs button{all:unset;cursor:pointer;padding:10px 18px;font:800 14px var(--es-head,"Bahnschrift");letter-spacing:.08em;text-transform:uppercase;color:#9aa1ae}
.tw-tabs button[aria-selected="true"]{color:#fff;box-shadow:inset 0 -3px 0 #ff4655}
.tw-panel{flex:1;overflow:auto;padding:18px 26px}
.tw-rows{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.tw-row{background:#171b23;border-left:2px solid #343b4a;padding:14px 16px 12px;transition:border-color .15s,background .15s}
.tw-row:hover,.tw-row.is-active{background:#1b2029;border-left-color:#ff4655}
.tw-row.is-changed{border-left-color:#ffd23d}
.tw-row-top{display:flex;justify-content:space-between;align-items:center;gap:8px}
.tw-row-top span{color:#d6d9df;font-weight:600;font-size:13px}
.tw-val{display:flex;align-items:baseline;gap:3px}
.tw-val input{all:unset;width:58px;text-align:right;font:800 20px var(--es-head,"Bahnschrift");font-variant-numeric:tabular-nums;color:#fff;border-bottom:1px dashed transparent}
.tw-val input:hover,.tw-val input:focus{border-bottom-color:#6b7280}
.tw-val small{color:#9aa1ae;font-size:12px;min-width:8px}
.tw-row input[type=range]{-webkit-appearance:none;appearance:none;width:100%;height:18px;margin:8px 0 2px;background:transparent;cursor:pointer}
.tw-row input[type=range]::-webkit-slider-runnable-track{height:4px;background:linear-gradient(90deg,#ff4655 var(--p,0%),#343b4a var(--p,0%))}
.tw-row input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:16px;height:16px;margin-top:-6px;border-radius:50%;background:#fff;border:3px solid #ff4655}
.tw-row-foot{display:flex;justify-content:space-between;font-size:11px;color:#6b7280}
.tw-row-foot button{all:unset;cursor:pointer;color:#ffd23d}
.tw-sec{font:700 11px var(--es-head,"Bahnschrift");letter-spacing:.14em;text-transform:uppercase;color:#9aa1ae;margin:22px 0 10px}
.tw-sec:first-child{margin-top:4px}
.tw-seg{display:inline-flex;border:1px solid #343b4a}
.tw-seg button{all:unset;cursor:pointer;padding:9px 20px;font:700 12px var(--es-head,"Bahnschrift");letter-spacing:.1em;text-transform:uppercase;color:#9aa1ae}
.tw-seg button[aria-pressed="true"]{background:#ff4655;color:#fff}
.tw-swatches{display:flex;flex-wrap:wrap;gap:8px;align-items:center}
.tw-sw{all:unset;cursor:pointer;width:30px;height:30px;border:2px solid transparent;box-shadow:inset 0 0 0 1px #0004}
.tw-sw[aria-pressed="true"]{border-color:#fff;outline:2px solid #ff4655}
.tw-sw-auto{all:unset;cursor:pointer;height:30px;padding:0 12px;display:inline-flex;align-items:center;font:700 12px var(--es-head,"Bahnschrift");letter-spacing:.06em;text-transform:uppercase;color:#d6d9df;border:1px solid #343b4a}
.tw-sw-auto[aria-pressed="true"]{border-color:#ff4655;color:#fff;background:#ff465524}
.tw-hex{display:flex;align-items:center;gap:8px;margin-top:12px;color:#9aa1ae;font-size:12px}
.tw-hex input[type=color]{all:unset;width:30px;height:30px;cursor:pointer}
.tw-hex input[type=text]{all:unset;width:80px;padding:6px 8px;border:1px solid #343b4a;color:#fff;font:600 13px Consolas,monospace;text-transform:uppercase}
.tw-help{color:#6b7280;font-size:12px;line-height:1.5;margin:14px 0 0}
.tw-foot{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:16px 26px;border-top:1px solid #272d39}
.tw-foot span{color:#9aa1ae;font-size:13px}.tw-foot div{display:flex;gap:10px}
@media (max-width:1300px){.tw-tune{grid-template-columns:1fr 440px}.tw-rows{grid-template-columns:1fr}}
`;

  // icons v1: the one vc-ui icon set (sprite from vc-ui/icons.js; <use> resolves once it is in)
  const VCI = (n, c = "") => `<svg class="vci vci-${n}${c ? " " + c : ""}" viewBox="0 0 24 24" aria-hidden="true" focusable="false"><use href="#vci-${n}"/></svg>`;
  const ICON = { play: VCI("play"), tune: VCI("tune"), mark: VCI("bookmark"), markOn: VCI("bookmark", "vci--fill"), close: VCI("close") };
  const esc = (s) => String(s ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
  const num = (n) => (n == null ? "—" : Math.round(n).toLocaleString("en-US"));
  const FAV = "__fav";

  // In-round Parameters window: same Tune layout, as a centred box over the round.
  const MODAL_STYLE = `
.tw-modal{position:fixed;inset:0;z-index:2147482000;display:grid;place-items:center;background:#000b;color:#f4f5f7;font:14px "Segoe UI",sans-serif}
.tw-modal *{box-sizing:border-box}
.tw-modal .tw-tune{position:relative;inset:auto;width:min(1560px,96vw);height:min(900px,94vh);box-shadow:0 30px 90px #000c;border-top:3px solid #ff4655}
.tw-x{all:unset;cursor:pointer;position:absolute;right:14px;top:12px;width:32px;height:32px;display:grid;place-items:center;font-size:22px;color:#9aa1ae;z-index:2}.tw-x:hover{color:#fff}
.tw-warn{color:#ffd23d!important}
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
        <div class="tw-seg vc-seg" role="group">${[["white", "White room"], ["black", "Dark room"]].map(([k, l]) => `<button type="button" data-bg="${k}" aria-pressed="${bd === k}">${l}</button>`).join("")}</div>
        <p class="tw-help">The room around the targets, in every Target Workshop drill.</p>
        <div class="tw-sec">Target colour</div>
        <div class="tw-swatches"><button type="button" class="tw-sw-auto" data-color="" aria-pressed="${bc == null}">Drill's own</button>
          ${presets.map((p) => `<button type="button" class="tw-sw" data-color="${esc(p.value)}" title="${esc(p.label)}" aria-pressed="${bc === p.value}" style="background:${esc(p.value)}"></button>`).join("")}</div>
        <div class="tw-hex">Custom <input type="color" value="${esc(bc || "#ff4655")}" aria-label="Pick a custom colour"><input type="text" value="${esc((bc || "").toUpperCase())}" placeholder="#FF4655" maxlength="7" aria-label="Colour code"></div>
        <p class="tw-help">Used for the targets in every Target Workshop drill.</p>`;
    }
    function render() {
      const drill = o.rows.length
        ? `<div class="tw-sec">${esc(o.title || "Drill")} · the preview follows every change</div><div class="tw-rows">${o.rows.map(rowHtml).join("")}</div>
           <p class="tw-help">Hover a setting to see what it changes on the screen.${o.help ? " " + esc(o.help) : ""}</p>
           <div class="tw-tune-keys"><span class="tw-tune-k">Keys</span><span><kbd class="vc-kbd">Enter</kbd>Confirm a typed value</span><span><kbd class="vc-kbd">Esc</kbd>Back</span></div>`
        : `<p class="tw-help">This drill has no adjustable settings. The Look tab still applies.</p>`;
      host.innerHTML = `<div class="tw-tune">${o.close ? `<button type="button" class="tw-x" data-act="close" aria-label="Close">${ICON.close}</button>` : ""}
        <section class="tw-stage">${o.back ? `<button type="button" class="tw-back vc-btn-text" data-act="back"><i class="vc-chev tw-chev-l"></i>${esc(o.back.label)}</button>` : `<span class="tw-back" style="cursor:default">Parameters</span>`}
          <h1>${esc(o.title || "")}</h1>${o.tag ? `<span class="tw-tag vc-edge-label">${esc(o.tag)}</span>` : ""}
          <div class="tw-screen-wrap"><div class="tw-screen"><canvas></canvas><svg></svg><span class="tw-screen-label">Your screen · 103° FOV · true scale</span><i class="tw-corners vc-corners" aria-hidden="true"></i></div></div>
          <div class="tw-readout"></div></section>
        <aside class="tw-side"><div class="tw-tabs vc-tabs" role="tablist">${[["drill", "Drill"], ["look", "Look"]].map(([k, l]) => `<button type="button" role="tab" class="vc-tab" data-tab="${k}" aria-selected="${t.tab === k}">${l}</button>`).join("")}</div>
          <div class="tw-panel">${t.tab === "drill" ? drill : lookHtml()}</div>
          <div class="tw-foot"><span></span><div><button type="button" class="tw-foot-btn vc-btn" data-act="reset-all">Reset</button><button type="button" class="tw-foot-btn vc-cta" data-act="primary"><span>${esc(o.primary.label)}</span></button></div></div></aside></div>`;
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
      const line = (x1, y1, x2, y2, dash) => s.push(`<line x1="${x1}" y1="${y1}" x2="${x2}" y2="${y2}" stroke="#ffd23d" stroke-width="2" ${dash ? 'stroke-dasharray="6 5"' : ""}/>`);
      const ring = (x) => s.push(`<circle cx="${x.center.x}" cy="${x.center.y}" r="${x.radius + 6}" fill="none" stroke="#ffd23d" stroke-width="2"/>`);
      const tag = (x, y, text) => s.push(`<g><rect x="${x - text.length * 3.6 - 8}" y="${y - 11}" width="${text.length * 7.2 + 16}" height="22" fill="#000c"/><text x="${x}" y="${y + 4}" fill="#ffd23d" font-size="12" font-weight="700" text-anchor="middle" font-family="Bahnschrift,Segoe UI">${esc(text)}</text></g>`);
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
        if (r) s.push(`<polygon points="${r.map((p) => `${p.x},${p.y}`).join(" ")}" fill="#ffd23d14" stroke="#ffd23d" stroke-width="2" stroke-dasharray="6 5"/>`);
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
    const top = root.getBoundingClientRect().top;
    const foot = [...document.querySelectorAll("footer, .hall-bottombar")].map((e) => e.getBoundingClientRect()).filter((r) => r.height > 20 && r.height < 120 && r.bottom >= window.innerHeight - 2);
    const bottom = foot.length ? window.innerHeight - Math.min(...foot.map((r) => r.top)) : 50;
    el.style.setProperty("--tw-top", Math.max(0, Math.round(top)) + "px");
    el.style.setProperty("--tw-bottom", Math.max(0, Math.round(bottom)) + "px");
  }

  // ---- list page ----------------------------------------------------------------------------
  function isCustom(code) {
    const t = api.tunables(code);
    return !!t && t.rows.some((r) => t.values[r.key] != null && Math.abs(t.values[r.key] - r.def) > 1e-9);
  }
  function visibleItems() {
    return state.items.filter((it) => it.match && (filter === "all" || (filter === FAV ? state.favorites.includes(it.shareCode) : it.facts?.skill === filter)));
  }
  // r11 (workshop-cinematic-v1): one focal task instead of a grid of cards. A slim rail on the left holds the filters
  // (All / skills / Saved, the bookmark filter) and the task list; the stage on the right shows the picked task: its live
  // preview (the game's own projection) as the focal image, one headline, a few big numbers, Play + Tune + bookmark.
  // Rail: click = pick, double click / Enter = play, Up/Down = pick the next one. Esc clears a filter before leaving.
  let heroCode = null;
  function focusItem(items) {
    return items.find((it) => it.shareCode === state.selected) || items[0] || null;
  }
  // the stage shows what you face (the live preview), what it trains and with which settings, and under both your progress
  // on it. Runs and layouts come from vc-ui/drillview.js; without it the page falls back to the lobby's own numbers.
  const V = () => window.__vcDrill;
  const recordOf = (it) => V()?.record([it.shareCode]) || null;
  const TRAINS = { Flicking: "Trains flicks and target switching", Tracking: "Trains smooth tracking", Precision: "Trains precise clicks", Reaction: "Trains reaction time", Switching: "Trains target switching" };
  function settingsHtml(it) { // the drill's own settings, the ones you changed in gold
    const t = it.doc === "ready" ? api.tunables(it.shareCode) : null;
    if (!t?.rows?.length) return "";
    const rows = t.rows.filter((r) => !/round length/i.test(api.label(r)) || Math.abs((t.values[r.key] ?? r.def) - r.def) > 1e-9).map((r) => { const v = t.values[r.key] ?? r.def, own = Math.abs(v - r.def) > 1e-9; return { own, html: `<div${own ? ` class="is-own" title="Default: ${esc(api.format(r, r.def))}"` : ""}><dt>${esc(api.label(r))}</dt><dd>${esc(api.format(r, v))}${r.unit ? " " + esc(r.unit) : ""}</dd></div>` }; });
    rows.sort((a, b) => b.own - a.own);
    return `<dl class="twh-set">${rows.slice(0, 6).map((r) => r.html).join("")}</dl>`;
  }
  function heroHtml(it, i, swap) {
    const f = it.facts, fav = state.favorites.includes(it.shareCode), custom = it.doc === "ready" && isCustom(it.shareCode), r = recordOf(it), runs = Math.max(Number(it.attempts) || 0, r?.n || 0);
    const big = (v, label, cls = "") => `<div class="twh-num ${cls}"><b>${v}</b><span>${label}</span></div>`;
    const best = r?.best ?? it.best, nums = [];
    if (best != null) nums.push(big(num(best), "Best", "is-best"));
    if (r?.last != null) nums.push(big(r.lastText + V().deltaHtml(r), `Last run, ${esc(V().ago(r.lastAt))}`));
    if (it.accuracy != null) nums.push(big(Math.round(it.accuracy) + "%", "Accuracy"));
    const secs = V()?.hours().codes[it.shareCode] || 0;
    if (runs) nums.push(big(runs, `${runs === 1 ? "Run" : "Runs"}${secs ? `, ${esc(V().span(secs))}` : ""}`));
    const chart = r ? V().chart(r) : "";
    return `<section class="twh-hero${swap ? " is-swap" : ""}" data-code="${esc(it.shareCode)}" aria-label="${esc(it.name)}">
      <div class="twh-top">
        ${custom || !V() ? `<div class="twh-pv"><canvas data-pv="${esc(it.shareCode)}"></canvas><span class="twh-live">What you face, at your field of view</span></div>` /* tuned: exactly as set */
          : `<div class="twh-pv is-range"><canvas data-plan="${esc(it.shareCode)}" data-hero></canvas></div>`}
        <i class="twh-slash" aria-hidden="true"></i>
        <div class="twh-info">
          <span class="twh-kick">${esc(f ? TRAINS[f.skill] || f.skill : "Target task")}</span>
          <h2 class="twh-title">${esc(it.name)}</h2>
          <p class="twh-desc">${esc(it.description || f?.summary || "")}</p>
          ${f ? `<p class="twh-facts"><span>${esc(f.length)}</span><span>${esc({ random: "Random spots", grid: "Fixed grid" }[String(f.form).toLowerCase()] || f.form)}</span>${custom ? `<span class="is-own">Your settings</span>` : ""}</p>` : ""}
          <div class="twh-acts"><button type="button" class="twh-play vc-cta" data-act="play" ${state.paused ? 'aria-disabled="true"' : ""}><span>Play</span><i class="vc-chev"></i></button>
            <button type="button" class="twh-tune vc-btn" data-act="tune" ${it.doc === "ready" ? "" : 'aria-disabled="true"'}>${ICON.tune}<span>Tune</span></button>
            <button type="button" class="twh-fav${fav ? " is-on" : ""}" data-act="fav" title="${fav ? "Remove from Saved" : "Save this task"}" aria-label="${fav ? "Remove from Saved" : "Save this task"}" aria-pressed="${fav}">${fav ? ICON.markOn : ICON.mark}</button>
            ${window.__aimPlaylist ? `<button type="button" class="twh-fav twh-pl" data-act="addpl" title="Add to playlist" aria-label="Add to playlist">${VCI("playlist-add")}</button>` : ""}</div>
          ${settingsHtml(it)}
        </div>
      </div>
      <div class="twh-prog${chart ? "" : " is-new"}">
        ${nums.length ? `<div class="twh-nums">${nums.join("")}</div>` : ""}
        ${chart || `<div class="twh-ghost" aria-hidden="true">${[.34, .42, .38, .52, .58, .5, .66, .72, .68, .8, .86, 1].map((h, i) => `<i style="--h:${h};--i:${i}"></i>`).join("")}</div><p class="twh-first"><b>${runs ? "One run so far" : "No runs yet"}</b>${runs ? "Your progress line starts with the next one." : "Play it once: your scores build a progress line here."}</p>`}
      </div></section>`;
  }
  function railItem(it, i, on) {
    const f = it.facts, fav = state.favorites.includes(it.shareCode), r = recordOf(it), custom = it.doc === "ready" && isCustom(it.shareCode), best = r?.best ?? it.best;
    return `<li style="--i:${i}"><button type="button" class="twh-item${on ? " is-on" : ""}" data-code="${esc(it.shareCode)}" aria-pressed="${on}">
      <span class="twh-item-p"><canvas data-plan="${esc(it.shareCode)}" aria-hidden="true"></canvas></span>
      <span class="twh-item-t"><b>${esc(it.name)}</b><small>${esc(r ? `${f ? f.skill + " · " : ""}${V().ago(r.lastAt)}` : f ? `${f.skill} · ${f.length}` : "Target task")}${custom ? `<em>Tuned</em>` : ""}</small></span>
      <span class="twh-item-s${best == null ? " is-none" : ""}">${best == null ? "New" : num(best)}${r && r.values.length > 1 ? V().barsHtml(r, 8) : ""}</span>${fav ? `<i class="twh-item-fav" title="Saved">${ICON.markOn}</i>` : ""}</button></li>`;
  }
  function totalsHtml() {
    if (!V()) return "";
    const rs = state.items.map(recordOf).filter(Boolean), secs = state.items.reduce((n, it) => n + (V().hours().codes[it.shareCode] || 0), 0);
    if (!rs.length) return "";
    const last = Math.max(...rs.map((r) => r.lastAt));
    return `<p class="twh-total"><b>${rs.reduce((n, r) => n + r.n, 0)}</b> runs on targets${secs ? `, <b>${esc(V().span(secs))}</b>` : ""}<br>${rs.length} of ${state.items.length} tasks played, last ${esc(V().ago(last))}</p>`;
  }
  function renderList() {
    const skills = [...new Set(state.items.map((it) => it.facts?.skill).filter(Boolean))];
    if (filter !== "all" && filter !== FAV && !skills.includes(filter)) filter = "all";
    const items = visibleItems(), q = state.query.trim();
    const favN = state.favorites.filter((c) => state.items.some((it) => it.shareCode === c)).length;
    const chip = (key, label, n) => `<button type="button" class="vc-tab${filter === key ? " is-on" : ""}" data-filter="${esc(key)}" aria-pressed="${filter === key}">${esc(label)}<i>${n}</i></button>`;
    const focus = state.status === "ready" || items.length ? focusItem(items) : null;
    let stage, list = "";
    if (state.status === "loading" && !items.length) stage = `<div class="twh-empty"><b>Loading</b><span>Target tasks are on their way</span></div>`;
    else if (state.status === "error") stage = `<div class="twh-empty"><b>Offline</b><span>Could not load target tasks.</span><button type="button" class="vc-btn" data-act="retry">Try again</button></div>`;
    else if (!focus) stage = `<div class="twh-empty"><b>${q ? "No match" : filter === FAV ? "Nothing saved" : "No tasks"}</b><span>${q ? "No target task matches your search." : filter === FAV ? "Bookmark a task to keep it here." : "No target tasks yet."}</span></div>`;
    else {
      const idx = items.indexOf(focus);
      stage = heroHtml(focus, idx, heroCode != null && heroCode !== focus.shareCode);
      list = items.map((it, i) => railItem(it, i, it === focus)).join("");
    }
    heroCode = focus?.shareCode ?? null;
    const keepRail = root.querySelector(".twh-list")?.scrollTop || 0;
    // Once screens.js has released the page (vcs-seen), a re-render (pick, bookmark, a late state update) must not replay
    // the entrance: only the first draw after the tab (or the Tune page) opens comes in in layers.
    const again = root.classList.contains("vcs-seen");
    root.innerHTML = `<div class="tw-page twh-page${again ? " is-re" : ""}">
      <header class="vc-sh tw-sh">
        <div class="vc-sh-row"><div class="vc-sh-main"><h1 class="vc-sh-title">Target Workshop</h1></div>
          <div class="vc-sh-meta tw-keys vc-sh-keys"><kbd class="vc-kbd">↑↓</kbd><span>Pick</span><kbd class="vc-kbd">Enter</kbd><span>Play</span><kbd class="vc-kbd">Esc</kbd><span>Back</span></div></div></header>
      <div class="twh-main">
        <aside class="twh-rail" aria-label="Target tasks">
          <div class="twh-filters vc-tabs" role="group" aria-label="Filter">${chip("all", "All", state.items.length)}${skills.map((s) => chip(s, s, state.items.filter((it) => it.facts?.skill === s).length)).join("")}</div>
          <button type="button" class="twh-saved${filter === FAV ? " is-on" : ""}" data-filter="${FAV}" aria-pressed="${filter === FAV}">${filter === FAV ? ICON.markOn : ICON.mark}<span>Saved</span><em>${favN}</em></button>
          ${q ? `<p class="twh-q">Search “${esc(q)}” · ${items.length} <button type="button" data-act="clear">Clear</button></p>` : ""}
          <ol class="twh-list">${list}</ol>
          ${filter !== "all" ? `<p class="twh-count">${items.length} of ${state.items.length} tasks <button type="button" data-filter="all">Show all</button></p>` : ""}${totalsHtml()}
        </aside>
        <div class="twh-stage">${stage}</div>
      </div></div>`;
    const rail = root.querySelector(".twh-list");
    if (rail && keepRail) rail.scrollTop = keepRail;
    for (const c of root.querySelectorAll("canvas[data-plan]")) V()?.mount(c, c.dataset.plan, "hero" in c.dataset ? { fw: 0.7, fh: 0.92, cx: 0.56, cy: 0.5 } : { fw: 0.96, fh: 0.94, cy: 0.52 });
    playHero();
    queueDraw();
  }
  // the stage plays the task: every moment the targets go and the next ones come up
  let heroTimer = 0, heroOn = false;
  function playHero() {
    clearInterval(heroTimer); heroOn = false;
    if (matchMedia("(prefers-reduced-motion: reduce)").matches || document.documentElement.dataset.vcMotion === "off") return;
    heroTimer = setInterval(() => {
      const c = root?.querySelector("canvas[data-hero]"); if (!c) { clearInterval(heroTimer); return; }
      if (!document.hidden && c.dataset.on) V()?.open(c, (heroOn = !heroOn));
    }, 1500);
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

  function pick(code) { if (code && code !== state.selected) api.select(code); }
  function onClick(e) {
    if (tune) return;
    const t = e.target.closest("button, [data-code]");
    if (!t || !root.contains(t)) return;
    if (t.matches("[data-filter]")) { filter = t.dataset.filter; renderList(); return; }
    const act = t.dataset.act;
    if (act === "retry") return api.retry();
    if (act === "clear") return api.clearQuery();
    const host = t.closest("[data-code]");
    if (!host) return;
    const code = host.dataset.code;
    if (act === "fav") { api.favorite(code); return; }
    if (act === "addpl") { window.__aimPlaylist?.add(code, t); return; } // playlist-mix-v1
    if (act === "tune") { if (t.getAttribute("aria-disabled") !== "true") openTune(code); return; }
    if (act === "play") { if (!state.paused && t.getAttribute("aria-disabled") !== "true") api.play(code); return; }
    if (host.classList.contains("twh-item")) { pick(code); if (code === heroCode) refocus(code); }
  }
  function onDbl(e) {
    if (tune || state?.paused) return;
    const it = e.target.closest?.(".twh-item");
    if (it && root.contains(it)) api.play(it.dataset.code);
  }
  // After a re-render the rail button is new: keep keyboard focus on the picked row.
  function refocus(code) { requestAnimationFrame(() => root?.querySelector(`.twh-item[data-code="${CSS.escape(code)}"]`)?.focus({ preventScroll: false })); }
  function onKey(e) {
    if (tune || !root?.isConnected || !root.querySelector(".twh-page")?.getClientRects().length) return;
    if (e.target.matches?.("input, textarea, select, [contenteditable]")) return;
    if (document.querySelector(".hall-dialog, .tw-modal, .al-trainer-shell.al-session-active")) return;
    const items = visibleItems(), cur = items.findIndex((it) => it.shareCode === heroCode);
    if (e.key === "ArrowDown" || e.key === "ArrowUp") {
      if (!items.length) return;
      e.preventDefault(); e.stopPropagation();
      const next = items[(Math.max(0, cur) + (e.key === "ArrowDown" ? 1 : items.length - 1)) % items.length];
      pick(next.shareCode); refocus(next.shareCode); return;
    }
    if (e.key === "Enter" && (e.target === document.body || e.target.classList?.contains("twh-item"))) {
      const code = e.target.classList?.contains("twh-item") ? e.target.dataset.code : heroCode;
      if (code && !state.paused) { e.preventDefault(); e.stopPropagation(); api.play(code); }
      return;
    }
    // Esc steps back one level: an active filter goes first, then the lobby takes it.
    if (e.key === "Escape" && filter !== "all") { e.preventDefault(); e.stopPropagation(); filter = "all"; renderList(); }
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
    root.addEventListener("dblclick", onDbl);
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
    root.removeEventListener("dblclick", onDbl);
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

  // other screens (the Drills browser) pick a task here, and can start it. Returns false until the tab has mounted.
  function show(code, start) {
    if (!root?.isConnected || !state || !api) return false;
    const it = state.items.find((x) => x.shareCode === code);
    if (!it) return false;
    if (!visibleItems().includes(it)) { filter = "all"; renderList(); }
    pick(code);
    if (start && !state.paused) api.play(code);
    return true;
  }
  window.__aimTargetWorkshop = { mount, update, dialog, show };
  // The lobby may have mounted the tab before this script ran.
  const late = document.querySelector(".tw-root");
  if (late && window.__aimTWApi) mount(late, window.__aimTWApi);
})();

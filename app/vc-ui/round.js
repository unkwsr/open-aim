// vc-ui round: everything around and in a round, rebuilt on the v2 design system.
// openVaim's in-round screens are Vue components (BuyMenu, PauseLayer, ResultOverlay/RunReport, WorkshopLoading,
// the scene-start cue). Their nodes, handlers and keyboard logic stay the game's own: this script never moves, removes
// or re-renders a Vue node. It (1) lays the buy menu out on a new VALORANT shop grid by giving each tile its own
// geometry vars, (2) adds new chrome next to the game's nodes (buy header, result headline, pause rail, the match-load
// cover with agent-card slots), and (3) mirrors the loading cover's data into its own DOM.
// Performance: no observer on the HUD. Only childList (no subtree) observers on body, the trainer shell and the stage
// wrap; work is rAF-batched and only touches the screen that just opened. Nothing here runs per frame in a round.
(() => {
  if (window.__vcRound) return;
  const D = document, H = D.documentElement;
  H.classList.add("vc-round-js");
  const motionOff = () => H.getAttribute("data-vc-motion") === "off" || !!(window.matchMedia && matchMedia("(prefers-reduced-motion: reduce)").matches);
  const el = (tag, cls, text) => { const e = D.createElement(tag); if (cls) e.className = cls; if (text != null) e.textContent = text; return e; };
  // "Easy-Ascent — A Main attack, pre-aim" -> "A Main attack, easy": the map and the kind stand beside it anyway
  const niceTitle = (t) => { const m = /^\s*(easy|hard)\s*[-–—]\s*(?:[A-Za-z]+\s*[—–]\s*)?(.+?)(?:,\s*pre-?aim)?\s*$/i.exec(t || ""); return m ? `${m[2]}, ${m[1].toLowerCase()}` : (t || "").trim(); };
  const txt = (root, sel) => { const n = root && root.querySelector(sel); return n ? n.textContent.trim() : ""; };
  const pct = (v) => `${+(v).toFixed(3)}%`;

  // ------------------------------------------------------------------ buy menu
  // openVaim places tiles on a 1116×677 stage with inline px; we read that geometry once (column by x, group by y),
  // then give every tile/head --vc-x/-y/-w/-h on our own grid: four weapon columns, a SHIELDS row under them and a
  // tall details panel on the right. Percentages of a fluid stage, so it fills any window.
  const BUY_W = 1600, BUY_H = 760;
  const BCOL = [[0, 228], [244, 284], [544, 306], [866, 284]]; // x, w for sidearms / smg+shotgun / rifles / snipers+mg
  const DET = [1180, 420];
  const TOP = 36, MAIN_END = 586, ARM_HEAD = 606, ARM_TOP = 640, GAP = 8;
  const COST = { classic: 0, shorty: 150, frenzy: 450, ghost: 500, bandit: 600, sheriff: 800, headhunter: 600, stinger: 1100, spectre: 1600, bucky: 850, judge: 1850, bulldog: 2050, guardian: 2250, warden: 1100, phantom: 2900, vandal: 2900, marshal: 950, outlaw: 2400, operator: 4700, tourdeforce: 2000, ares: 1600, odin: 3200, light: 400, regen: 650, heavy: 1000 };
  const idOf = (tile) => { const img = tile.querySelector(".al-buy-icon"); const m = img && /\/([a-z-]+)\.(?:png|webp)/.exec(img.getAttribute("src") || ""); return m ? m[1].replace(/-/g, "") : ""; };
  const geom = (n, x, y, w, h) => { n.style.setProperty("--vc-x", pct(x / BUY_W * 100)); n.style.setProperty("--vc-y", pct(y / BUY_H * 100)); n.style.setProperty("--vc-w", pct(w / BUY_W * 100)); n.style.setProperty("--vc-h", pct(h / BUY_H * 100)); };
  const buy = {
    cur: null, mo: null,
    mount(root) {
      const stage = root.querySelector(".al-buy-stage"); if (!stage) return;
      this.cur = root;
      const px = (n, k) => parseFloat(n.style[k]) || 0;
      const tiles = [...stage.querySelectorAll(":scope > .al-buy-tile")], heads = [...stage.querySelectorAll(":scope > .al-buy-head")];
      const xs = [...new Set([...tiles].map((t) => px(t, "left")))].sort((a, b) => a - b);
      const armorX = xs[xs.length - 1];
      // columns 0..3 = weapons, the last x = armor
      const byCol = xs.map((x) => tiles.filter((t) => px(t, "left") === x).sort((a, b) => px(a, "top") - px(b, "top")));
      const headsByCol = xs.map((x) => heads.filter((h) => px(h, "left") === x).sort((a, b) => px(a, "top") - px(b, "top")));
      byCol.forEach((col, ci) => {
        const hs = headsByCol[ci] || [];
        if (px(col[0], "left") === armorX) { // SHIELDS row
          const w = (BCOL[3][0] + BCOL[3][1] - GAP * 2 * (col.length - 1)) / col.length;
          col.forEach((t, k) => { geom(t, k * (w + GAP * 2), ARM_TOP, w, BUY_H - ARM_TOP); t.style.setProperty("--vc-c", 4); t.style.setProperty("--vc-k", k); t.dataset.vcBuy = "gear"; });
          if (hs[0]) { geom(hs[0], 0, ARM_HEAD, BCOL[3][0] + BCOL[3][1], 24); hs[0].style.setProperty("--vc-c", 4); }
          return;
        }
        const [x, w] = BCOL[Math.min(ci, 3)];
        const split = hs[1] ? px(hs[1], "top") : Infinity;
        const g1 = col.filter((t) => px(t, "top") < split), g2 = col.filter((t) => px(t, "top") >= split);
        const avail = MAIN_END - TOP - (g2.length ? 44 : 0);
        const h1 = g2.length ? avail * g1.length / col.length : avail;
        const lay = (g, y0, hh) => { const th = (hh - GAP * (g.length - 1)) / g.length; g.forEach((t, k) => { geom(t, x, y0 + k * (th + GAP), w, th); t.style.setProperty("--vc-c", ci); t.style.setProperty("--vc-k", k); }); };
        lay(g1, TOP, h1);
        if (g2.length) lay(g2, TOP + h1 + 44, avail - h1);
        if (hs[0]) { geom(hs[0], x, 0, w, 24); hs[0].style.setProperty("--vc-c", ci); }
        if (hs[1]) { geom(hs[1], x, TOP + h1 + 12, w, 24); hs[1].style.setProperty("--vc-c", ci); }
      });
      // icons v1: weapon-class icon on each column head (vc-ui/icons.js), by the head's own label
      const HIC = [[/side|pistol/i, "sidearm"], [/smg/i, "smg"], [/shot/i, "shotgun"], [/rifle/i, "rifle"], [/sniper/i, "sniper"], [/machine|heavy/i, "machinegun"], [/armor|shield/i, "shield"], [/detail/i, "info"], [/melee|knife/i, "melee"]];
      if (window.__vcIcon) for (const h of heads) if (!h.querySelector(":scope > .vc-buy-hic")) { const m = HIC.find(([re]) => re.test(h.textContent)); if (m) h.prepend(window.__vcIcon(m[1], "vc-buy-hic")); }
      // details head = the head that is in no tile column
      for (const h of heads) if (!xs.includes(px(h, "left"))) { geom(h, DET[0], 0, DET[1], 24); h.style.setProperty("--vc-c", 5); h.dataset.vcBuy = "dhead"; }
      const det = stage.querySelector(":scope > .al-buy-detail"); if (det) geom(det, DET[0], TOP, DET[1], BUY_H - TOP);
      for (const t of tiles) { const id = idOf(t); if (id in COST) t.style.setProperty("--vc-cost", `"${COST[id] ? COST[id].toLocaleString("en-US") : "FREE"}"`); }
      heads.forEach((h, i) => h.style.setProperty("--vc-idx", `"${String(i + 1).padStart(2, "0")}"`));
      // header chrome (outside the stage, so Vue never patches around it)
      const top = el("div", "vc-buy-top"); top.setAttribute("aria-hidden", "true");
      const left = el("div", "vc-buy-title");
      const kick = el("div", "vc-buy-kick"); kick.append(el("b", "", "02"), el("span", "", "//"), el("span", "", "Buy phase"), el("i"), el("span", "", "Arsenal"));
      left.append(kick, el("h2", "", "Arsenal"));
      const load = el("div", "vc-buy-load");
      this.slots = [el("div", "vc-buy-slot"), el("div", "vc-buy-slot")];
      this.slots.forEach((s, i) => { s.append(el("span", "vc-buy-slot-k", i ? "Shield" : "Primary"), el("img"), el("b")); load.append(s); });
      const cred = el("div", "vc-buy-cred"); cred.append(el("span", "vc-buy-cred-k", "Credits"), el("b", "", "∞")); load.append(cred);
      top.append(left, load);
      const deco = el("div", "vc-buy-deco"); deco.setAttribute("aria-hidden", "true");
      deco.append(el("i", "vc-buy-grid"), el("i", "vc-buy-plane is-a"), el("i", "vc-buy-plane is-b"), el("i", "vc-buy-shard"));
      const edgeL = el("div", "vc-buy-edgel"); edgeL.append(el("b", "", "openVaim"), el("i"), el("span", "", "Training economy"), el("i"), el("span", "", "Free buy · credits off"));
      deco.append(edgeL);
      root.append(deco, top); window.__vcScene?.stage("target", { tint: "#6f86a6" }).then((u) => { if (u && deco.isConnected) deco.style.setProperty("--map", `url(${u})`); });
      this.sync();
      // owned state / armor purchases re-render classes; watch the stage only while the menu is open (pointer is free)
      this.mo = new MutationObserver(() => { if (!this.raf) this.raf = requestAnimationFrame(() => { this.raf = 0; this.sync(); }); });
      this.mo.observe(stage, { attributes: true, attributeFilter: ["class"], subtree: true });
      // re-cut the details panel when the hovered tile changes (one shot, only while the menu is open)
      this.hov = null;
      this.onOver = (e) => {
        const t = e.target.closest && e.target.closest(".al-buy-tile"); if (!t || t === this.hov || motionOff()) { if (t) this.hov = t; return; }
        this.hov = t; const d = stage.querySelector(":scope > .al-buy-detail"); if (!d) return;
        d.classList.remove("vc-buy-swap"); requestAnimationFrame(() => d.classList.add("vc-buy-swap"));
      };
      stage.addEventListener("pointerover", this.onOver);
      this.stage = stage;
      root.classList.add("vc-buy-on");
    },
    sync() {
      const root = this.cur; if (!root) return;
      const owned = [...root.querySelectorAll(".al-buy-tile.is-owned")];
      const gun = owned.find((t) => !t.classList.contains("is-gear")), gear = owned.find((t) => t.classList.contains("is-gear"));
      const prev = this.prev || [gun, gear]; this.prev = [gun, gear];
      [gun, gear].forEach((t, i) => {
        const s = this.slots[i]; const img = s.querySelector("img"), b = s.querySelector("b");
        // a new purchase flashes the tile and its header slot once
        if (t && t !== prev[i] && !motionOff()) for (const n of [t, s]) { n.classList.remove("vc-buy-got"); void n.offsetWidth; n.classList.add("vc-buy-got"); clearTimeout(n.__vcGot); n.__vcGot = setTimeout(() => n.classList.remove("vc-buy-got"), 480); }
        const src = t ? t.querySelector(".al-buy-icon")?.getAttribute("src") : "";
        if (img.getAttribute("src") !== src) { if (src) img.setAttribute("src", src); else img.removeAttribute("src"); }
        b.textContent = t ? txt(t, ".al-buy-name") : "None";
        s.classList.toggle("is-empty", !t);
      });
    },
    unmount() { this.mo?.disconnect(); this.mo = null; this.stage?.removeEventListener("pointerover", this.onOver); this.stage = null; this.hov = null; this.prev = null; this.cur = null; },
  };

  // ------------------------------------------------------------------ pause menu
  // PauseLayer has two menus: a quick one (.al-pause-lite) whose "Open menu" row leads to the full one (.al-pause-overlay).
  // The full one holds everything the quick one does, so there is one menu (pause-one-menu-r13): the quick one is stepped
  // over before it paints. The game's rows stay Vue's own nodes with their own handlers. We only tag them; CSS sets the
  // two columns (what to do | options for this drill) by tag and `order`. Rows other scripts add land in the first column.
  const AGENT = () => { let id = "jett"; try { id = (window.__aimDrillLock && window.__aimDrillLock.agent) || localStorage.getItem("aim-agent") || id; } catch {} return id === "none" ? "No agent" : id[0].toUpperCase() + id.slice(1); };
  const agentKey = () => { try { const sv = JSON.parse(localStorage.getItem("al-keybinds-v1") || "null"); if (sv && Array.isArray(sv.agentPicker)) { const c = sv.agentPicker.find((x) => typeof x === "string"); return c ? c.replace(/^Key|^Digit/, "") : ""; } } catch {} return "N"; };
  // the drill's map, dark and a little out of focus, behind the pause menu and the buy menu (scene.js draws it once per map)
  const mapBehind = (node, dim) => { const map = lastDrill && lastDrill.map; if (window.__vcScene) window.__vcScene.mapArt(map && /^[a-z]+$/i.test(map) ? map : "ascent", { dim, blur: 2 }).then((u) => { if (u && node.isConnected) node.style.setProperty("--map", `url(${u})`); }); };
  let lastDrill = null; // what the match-load cover said about the drill; PauseLayer itself only has a fixed line
  const pause = {
    cur: null, on: null,
    mount(layer) {
      if (!layer.classList.contains("al-pause-overlay")) {
        // "Open menu" is the last row before Exit. Called from the observer itself, so Vue swaps the menus before the next paint.
        const next = layer.querySelector(".al-pause-act.is-exit")?.previousElementSibling;
        if (next?.matches("button.al-pause-act:not([data-action]):not(.es-change-skin)")) { next.click(); Promise.resolve().then(scan); }
        return;
      }
      this.cur = layer;
      const acts = layer.querySelector(".al-pause-acts"); if (!acts) return;
      const own = (n) => { n.dataset.vcOwn = "1"; return n; };
      // the start screen opens the same menu with Tab: there is no round to go back to yet
      const idle = !D.querySelector(".al-stage-wrap.is-paused");
      layer.classList.toggle("vc-pause-idle", idle);
      const rail = own(el("div", "vc-pause-rail")); rail.setAttribute("aria-hidden", "true"); rail.append(el("i", "vc-pause-art"), el("i", "vc-pause-shard")); requestAnimationFrame(() => mapBehind(rail, .8));
      const word = own(el("div", "vc-pause-word", idle ? "Menu" : "Paused")); word.setAttribute("role", "heading"); word.setAttribute("aria-level", "1");
      // tags: Restart, Settings, Crosshair are the game's plain rows, always in this order
      const tag = (n, k) => { if (n) n.dataset.vcAct = k; };
      tag(acts.querySelector(".al-pause-act.is-primary"), "resume");
      [...acts.querySelectorAll(":scope > button.is-second:not([data-action])")].forEach((n, i) => tag(n, ["restart", "settings", "crosshair"][i]));
      tag(acts.querySelector(".al-pause-act.is-exit"), "exit");
      if (window.__aimOpenAgentPicker) {
        const b = own(el("button", "al-pause-act vc-pause-agent", "Change agent")); b.type = "button"; b.dataset.vcAct = "agent";
        const locked = !!(window.__aimDrillLock && window.__aimDrillLock.agent), key = agentKey();
        b.append(el("span", "vc-pause-val", AGENT() + (locked ? ", set by this drill" : ""))); if (key && !locked) b.append(el("kbd", "", key));
        b.addEventListener("click", () => window.__aimOpenAgentPicker());
        acts.append(b);
      }
      const opt = own(el("div", "vc-pause-opt", "Options")); acts.append(opt);
      const keys = own(el("div", "vc-pause-keys")); keys.setAttribute("aria-hidden", "true");
      for (const [k, label] of [["↑ ↓ ← →", "Move"], ["Enter", "Select"], ...(idle ? [] : [["Esc", "Resume"]])]) { const r = el("span"); r.append(el("kbd", "", k), el("span", "", label)); keys.append(r); }
      const h1 = layer.querySelector(".al-pause-id h1"); if (h1) h1.dataset.nice = niceTitle(h1.textContent);
      const about = own(el("p", "vc-pause-about", lastDrill && lastDrill.title === txt(layer, ".al-pause-id h1") ? lastDrill.about : ""));
      layer.append(rail, word, about, keys);
      // the round as it stands, on the game's side (the HUD scoreboard's chips, read once: the round is frozen)
      if (!idle) {
        const row = own(el("div", "vc-pause-stats"));
        for (const c of D.querySelectorAll(".al-hud-top .al-hud-chip")) { const v = txt(c, "b"), l = txt(c, "span"); if (!v) continue; const s = el("div", "vc-pause-stat"); if (c.classList.contains("is-timer-paused")) s.classList.add("is-gold"); s.append(el("b", "", v), el("span", "", l)); row.append(s); }
        if (row.children.length) { layer.append(row); layer.classList.add("vc-has-stats"); H.classList.add("vc-paused"); }
      }
      layer.addEventListener("focusin", (e) => { const n = e.target.closest(".al-pause-act,.al-pause-sens"); if (n) this.on = n; });
      // the pointer carries the highlight, so mouse and keys never light two rows
      layer.addEventListener("pointermove", (e) => { const n = e.target.closest(".al-pause-act"); if (n && n !== D.activeElement && !D.activeElement?.closest?.(".al-pause-sens")) n.focus({ preventScroll: true, focusVisible: false }); }, { passive: true });
      this.on = acts.querySelector(".is-primary");
      this.on?.focus({ preventScroll: true });
    },
    // rows as they are seen: column by column, top to bottom
    rows() {
      return [...this.cur.querySelectorAll(".al-pause-act,.al-pause-sens input")].map((n) => { const r = n.getBoundingClientRect(); return { n, x: r.left, y: r.top + r.height / 2, w: r.width, h: r.height }; }).filter((r) => r.w && !r.n.disabled);
    },
    key(e) {
      const layer = this.cur; if (!layer?.isConnected || e.defaultPrevented || e.ctrlKey || e.metaKey || e.altKey) return;
      const active = D.activeElement, inside = layer.contains(active);
      // a key still held down from the round (jump on Space) must not press Resume
      if (e.repeat && inside && (e.key === " " || e.key === "Enter")) { e.preventDefault(); return; }
      const onTop = () => { const r = layer.querySelector(".al-pause-act.is-primary")?.getBoundingClientRect(); return !!r && layer.contains(D.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2)); };
      // the web engine listens for the restart key while paused; the native one only sees keys in its own window
      const restart = layer.querySelector('[data-vc-act="restart"]'), cap = txt(restart, "kbd");
      if (!e.repeat && cap && cap.toLowerCase() === e.key.toLowerCase() && window.__aimNativeEngine?.state() === "paused" && !active?.matches?.("input,textarea") && onTop()) { e.preventDefault(); e.stopPropagation(); restart.click(); return; }
      const dir = { ArrowUp: [0, -1], ArrowDown: [0, 1], ArrowLeft: [-1, 0], ArrowRight: [1, 0] }[e.key]; if (!dir) return;
      if (!inside && !onTop()) return; // Settings, the aids sheet, the agent picker or a dialog covers the menu
      const rows = this.rows(), mid = Math.min(...rows.map((r) => r.x)) + 40;
      const cols = [rows.filter((r) => r.x < mid), rows.filter((r) => r.x >= mid)].map((c) => c.sort((a, b) => a.y - b.y));
      const here = inside ? active : this.on, cur = rows.find((r) => r.n === here || (here && here.contains(r.n)));
      e.preventDefault(); e.stopPropagation();
      let to = cols[0][0];
      if (cur && !inside) to = cur;
      else if (cur) {
        const c = cols[0].includes(cur) ? 0 : 1, col = cols[c];
        if (dir[1]) to = col[(col.indexOf(cur) + dir[1] + col.length) % col.length];
        else { const other = cols[dir[0] > 0 ? 1 : 0]; to = other === col || !other.length ? cur : other.reduce((a, b) => (Math.abs(b.y - cur.y) < Math.abs(a.y - cur.y) ? b : a)); }
      }
      to?.n.focus({ focusVisible: true }); if (to?.n.matches("input")) to.n.select();
    },
    unmount() { this.cur = null; this.on = null; H.classList.remove("vc-paused"); },
  };
  window.addEventListener("keydown", (e) => { if (pause.cur) pause.key(e); }, true);

  // ------------------------------------------------------------------ results (VALORANT end-of-game screen)
  // ResultOverlay keeps every node and handler. We turn the overlay into a fixed 1920×1080 canvas (zoomed to fit) and play an
  // end-of-match cut over it, one version per outcome (the game's endReason: cleared / died / time):
  //   all:     diamond tiles close over the round, the line frame opens with bots down / left, folds into one line where the word
  //            belongs, and the line parts: the word stands between its halves, the two numbers beside it, the agent steps in;
  //   record:  the same cut in gold: the letters are liquid (metal.js) and drip, a gold plate carries the old best → the new score;
  //   failed:  the same cut in red, then the word shakes and is cut in two;
  //   no fail: drills without a bot count (tracking, score attack) end on time by design: COMPLETE, in the win version.
  // Then the word moves to the top left and one Overview screen answers the player: score against your own runs → what went
  // well / what to fix → the run on its clock, with the agent as the hit diagram. The other tabs only add depth: the game's
  // Pre-aim review, and Full stats (trend + every number against your average, best and last run). ≈3 s, skippable
  // (Enter / Esc / click / arrows). ←/→ switch tabs, Esc goes back to Overview, then the game's Back.
  // Our buttons click the game's. Data is read from the DOM and, read-only, from the RunReport/ResultOverlay component state
  // (lastResult, lastOutcome.kills, lastWorkshop/lastPw.prior). No data = the part is left out.
  const MODE = { aim: "Pre-aim", preaim: "Pre-aim", hold: "Hold angle", flash: "Flash peek" };
  const fmt = (n) => (typeof n === "number" && isFinite(n) ? Math.round(n).toLocaleString("en-US") : String(n ?? ""));
  const vueRoot = () => { const c = D.querySelector("[data-v-app]") || [...D.body.children].find((e) => e.__vue_app__); return c && (c._vnode || (c.__vue_app__ && c.__vue_app__._instance && c.__vue_app__._instance.subTree)); };
  const findComps = (names) => {
    const out = {}, root = vueRoot(); if (!root) return out;
    const stack = [root]; let n = 0;
    while (stack.length && n++ < 20000) {
      const vn = stack.pop(); if (!vn) continue;
      if (vn.component) { const c = vn.component, nm = c.type && (c.type.__name || c.type.name); if (names.includes(nm) && !out[nm]) out[nm] = c; stack.push(c.subTree); continue; }
      if (Array.isArray(vn.children)) for (const ch of vn.children) if (ch && typeof ch === "object") stack.push(ch);
      if (vn.suspense) stack.push(vn.suspense.activeBranch);
    }
    return out;
  };
  const storeOf = (inst) => { let p = inst && inst.provides; const seen = new Set(); while (p) { for (const k of Reflect.ownKeys(p)) { const v = p[k]; if (v && typeof v === "object" && !seen.has(v) && "lastResult" in v && "lastOutcome" in v) return v; seen.add(v); } p = Object.getPrototypeOf(p); } return null; };
  const val = (r) => (r && typeof r === "object" && "value" in r ? r.value : r);
  const isN = (x) => x != null && x !== "" && isFinite(+x);
  const mean = (a) => a.reduce((x, y) => x + y, 0) / a.length;
  const runsW = (n) => `${n} ${n === 1 ? "run" : "runs"}`;
  // the status line, from the drill's own history. m: score, prior (scores before this run), oldBest, low (lower is better), show()
  const statusOf = (m) => {
    const { s, score, prior, oldBest, low, show } = m;
    if (!s) return null;
    if (m.noHist) return { word: "Practice run", sub: m.noHist, cls: "is-plain" };
    if (m.unscored) return { word: "Not cleared", sub: oldBest != null ? `Clear it to get a time. Your best is ${show(oldBest)}` : "Clear it to set your first time", cls: "is-down" };
    if (!prior.length && oldBest == null) return { word: "First run", sub: "This is the score to beat next time", cls: "is-first" };
    if (score == null) return null;
    const diff = oldBest != null ? (low ? oldBest - score : score - oldBest) : 0;
    if (s.isBest && oldBest != null) return diff > 0 ? { word: "New record", sub: `${show(diff)} better than your old best`, cls: "is-best" } : { word: "Record matched", sub: `Level with your best, ${show(oldBest)}`, cls: "is-up" };
    const short = oldBest != null ? `${show(Math.abs(diff))} ${low ? "slower than" : "short of"} your best` : "";
    if (!prior.length) return { word: "Recorded", sub: short, cls: "is-plain" };
    const avg = mean(prior), r = !avg ? 1 : low ? (score ? avg / score : 1) : score / avg;
    return { word: r >= 1.05 ? "Above average" : r <= .95 ? "Below average" : "Average", sub: short, cls: r >= 1.05 ? "is-up" : r <= .95 ? "is-down" : "is-avg" };
  };
  // "8,420" / "72.4%" / "412ms" / "9 / 14" → parts for the count-up
  const numParts = (v) => { const m = /^(\D*?)(-?[\d,]*\.?\d+)(.*)$/.exec(String(v).trim()); if (!m) return null; const n = parseFloat(m[2].replace(/,/g, "")); if (!isFinite(n)) return null; const dec = (m[2].split(".")[1] || "").length; return { pre: m[1], n, dec, comma: m[2].includes(",") || (n >= 10000 && !dec), post: m[3] }; };
  const numText = (p, k) => { const x = p.n * k; const s = p.dec ? x.toFixed(p.dec) : p.comma ? Math.round(x).toLocaleString("en-US") : String(Math.round(x)); return p.pre + s + p.post; };
  const SVGNS = "http://www.w3.org/2000/svg";
  const sv = (tag, attrs, cls) => { const e = D.createElementNS(SVGNS, tag); if (attrs) for (const k in attrs) e.setAttribute(k, attrs[k]); if (cls) e.setAttribute("class", cls); return e; };
  const secs = (x) => (x >= 10 ? x.toFixed(1) : x.toFixed(2));
  const s1 = (x) => (Math.round(x * 10) / 10).toFixed(1);
  // tabs: Overview answers everything; the others only exist when they add something
  const TABS = [["summary", "Overview"], ["preaim", "Pre-aim review"], ["stats", "Bots left"]];
  // the numbers worth coaching on. dir: 1 = higher is better. tiers = openVaim's own good / great / elite lines.
  // bad / tip: what a weak number means and what to do about it (fixed texts)
  const pc = (d) => (x) => `${(+x).toFixed(d)}%`;
  // The end screen's trim, in the shapes of a tournament broadcast, drawn from scratch: heavy corner brackets with stepped notches,
  // hairlines that fork at a small wedge, strips of chevrons cut at 45 degrees
  const svgBox = (cls) => { const s = D.createElementNS(SVGNS, "svg"); s.setAttribute("class", cls); s.setAttribute("viewBox", "0 0 1920 1080"); s.setAttribute("aria-hidden", "true"); return s; };
  const svgPath = (s, d, c, i) => { const q = D.createElementNS(SVGNS, "path"); q.setAttribute("d", d); q.setAttribute("class", c); if (i != null) q.style.setProperty("--i", String(i)); s.append(q); };
  // a line that ends at x,y, coming from the other side, splits in two: k = which way the branches run, v = up or down for the long one
  const fork = (s, x, y, k, v, len = 1, i) => {
    svgPath(s, `M${x} ${y}L${x + 30 * k} ${y + 17 * v}Q${x + 74 * k * len} ${y + 40 * v} ${x + 150 * k * len} ${y + 43 * v}`, "is-t", i); svgPath(s, `M${x} ${y}L${x + 26 * k} ${y - 13 * v}H${x + 118 * k * len}`, "is-t", i);
    svgPath(s, `M${x - 46 * k} ${y - 1}L${x} ${y - 3}L${x + 24 * k} ${y - 14 * v}L${x + 12 * k} ${y}L${x + 32 * k} ${y + 19 * v}L${x - 2 * k} ${y + 3}L${x - 46 * k} ${y + 1}Z`, "is-c", i);
  };
  const chev = (x, y, r, w) => `M${x - r} ${y}L${x} ${y + r}L${x + r} ${y}V${y + w}L${x} ${y + r + w}L${x - r} ${y + w}Z`;
  // a new record's stage: two spotlights, the frame, one line of light. The word itself is real metal (metal.js)
  function recordStage() {
    const svg = svgBox("vc-eog-pay-fr");
    for (const [sx, sy] of [[1, 1], [-1, 1], [1, -1], [-1, -1]]) {
      const P = (...a) => { let o = ""; for (let i = 0; i < a.length; i += 2) o += `${i ? "L" : "M"}${960 + sx * (a[i] - 960)} ${540 + sy * (a[i + 1] - 540)}`; return o + "Z"; };
      svgPath(svg, P(54, 196, 54, 150, 48, 144, 48, 112, 54, 106, 54, 76, 76, 54, 118, 54, 124, 48, 176, 48, 182, 54, 262, 54, 254, 66, 170, 66, 164, 60, 134, 60, 128, 66, 96, 66, 70, 92, 70, 128, 64, 134, 64, 140, 70, 146, 70, 178), "is-c");
      svgPath(svg, `M${960 + sx * (54 - 960)} ${540 + sy * (196 - 540)}L${960 + sx * (84 - 960)} ${540 + sy * (232 - 540)}V${540 + sy * (356 - 540)}`, "is-t");
      fork(svg, 960 + sx * (560 - 960), 540 + sy * (88 - 540), -sx, sy);
      svgPath(svg, `M${960 + sx * (560 - 960)} ${540 + sy * (88 - 540)}H${960 + sx * (770 - 960)}`, "is-t");
    }
    return [el("i", "vc-eog-pay-beam is-l"), el("i", "vc-eog-pay-beam is-r"), svg, el("i", "vc-eog-pay-ln")];
  }
  // the same shapes on the stats, in the colour of the result: the header's edge forks towards the agent, chevrons run down the blade
  function trim() {
    const svg = svgBox("vc-e2-trim");
    fork(svg, 1120, 178, 1, -1, 1.25, 0); for (let i = 0; i < 5; i++) svgPath(svg, chev(1770 - i * 7, 22 + i * 30, 17, 12), "is-d", i);
    return svg;
  }
  const METRICS = [
    { k: "accuracy", label: "Hit rate", dir: 1, show: pc(1), unit: "points", tiers: [45, 60, 75], bad: "Too many misses.", tip: "Settle on the bot before you click." },
    { k: "headshot", label: "Headshots", dir: 1, show: pc(1), unit: "points", tiers: [15, 25, 35], bad: "Hits land on the body.", tip: "Keep the crosshair at head height." },
    { k: "firstShotHitRate", label: "First-shot hits", dir: 1, show: pc(0), unit: "points", tiers: [50, 70, 85], bad: "First bullets miss.", tip: "Stop the crosshair, then click." },
    { k: "avgKillTime", label: "Time per kill", dir: -1, show: (x) => `${Math.round(x)} ms`, unit: "ms", tiers: null, bad: "Bots stay up too long.", tip: "Start closer to where they appear." },
    { k: "overshootRatio", label: "Overflicks", dir: -1, show: pc(0), unit: "points", tiers: [45, 30, 18], bad: "Flicks fly past the bot.", tip: "Slow down the end of the move." },
    { k: "undershootRatio", label: "Short flicks", dir: -1, show: pc(0), unit: "points", tiers: null, only: 35, bad: "Flicks stop before the bot.", tip: "Commit to the full move." },
    { k: "movingShotRatio", label: "Shots on the move", dir: -1, show: pc(0), unit: "points", tiers: [25, 12, 5], only: 12, bad: "You fire while moving.", tip: "Counter-strafe to a stop first." },
  ];
  const METRICS_TRACK = [
    { k: "coverage", label: "Time on target", dir: 1, show: pc(0), unit: "points", tiers: null, bad: "The crosshair drifts off.", tip: "Match the target's speed first." },
    { k: "smoothness", label: "Steadiness", dir: 1, show: pc(0), unit: "points", tiers: null, bad: "Your tracking is jerky.", tip: "Make smaller corrections." },
  ];
  const TIER = ["Below the good range", "Good", "Great", "Elite"];
  const tierOf = (d, v) => (d.tiers ? d.tiers.filter((t) => (d.dir > 0 ? v >= t : v <= t)).length : null);
  const result = {
    cur: null, mo: null, raf: 0, own: [], comps: null, onResize: null, count: null, tab: "summary",
    mount(ov) {
      this.cur = ov; this.t0 = performance.now();
      if (ov.classList.contains("is-moment")) return; // the moment/clear view keeps its own layout
      ov.classList.add("vc-eog");
      const mk = (tag, cls, text) => { const e = el(tag, cls, text); e.dataset.vcOwn = "1"; return e; };
      const svg = (w, h, paths) => { const s = sv("svg", { viewBox: `0 0 ${w} ${h}`, preserveAspectRatio: "none" }); for (const [d, c] of paths) s.append(sv("path", { d }, c)); return s; };
      // stage after the intro: the map, dimmed and graded in the tone, a faint diamond lattice, vertical light streaks
      const bg = mk("div", "vc-eog-bg"); bg.setAttribute("aria-hidden", "true");
      const streaks = el("div", "vc-eog-streaks");
      // x (px of 1920), height (px), top (px), width, strength: hand-placed around the word like VALORANT's light rain
      for (const [x, h, t, w, o] of [[560, 520, 150, 5, .9], [612, 300, 340, 3, .6], [690, 640, 60, 8, .75], [742, 220, 480, 3, .5], [830, 420, 520, 4, .55], [905, 300, 100, 3, .5], [968, 700, 200, 10, .55], [1040, 260, 560, 3, .55], [1118, 520, 80, 6, .7], [1196, 340, 470, 3, .5], [1262, 600, 150, 7, .85], [1330, 280, 360, 3, .55], [1384, 460, 260, 5, .7], [470, 300, 420, 3, .45], [1460, 340, 120, 3, .45], [96, 220, 600, 2, .3], [1824, 260, 140, 2, .3]]) {
        const i = el("i"); i.style.cssText = `left:${x}px;top:${t}px;width:${w}px;height:${h}px;--o:${o};--d:${Math.round(Math.abs(x - 960) * .25)}ms`; streaks.append(i);
      }
      bg.append(el("img", "vc-eog-map"), el("i", "vc-eog-grade"), el("i", "vc-eog-lat"), streaks, el("i", "vc-eog-vig"));
      // the intro, VALORANT's end-of-match cut: diamond tiles close over the round → hexagonal line frame with the score
      // → the frame folds into one line, which parts and leaves the headline, the score moving to its sides. Only lives for the intro (≈1.6 s), then hidden.
      const intro = mk("div", "vc-eog-intro"); intro.setAttribute("aria-hidden", "true");
      const tiles = el("div", "vc-eog-tiles");
      const S = 192, R = S / Math.SQRT2;
      const tile = (cx, cy) => { const t = el("i"); const d = Math.min(1, Math.hypot((cx - 960) / 960, (cy - 540) / 540) / Math.SQRT2); t.style.cssText = `left:${(cx - R / 2).toFixed(1)}px;top:${(cy - R / 2).toFixed(1)}px;--d:${Math.round((1 - d) * 300)}ms`; tiles.append(t); };
      // the lattice covers the canvas plus any letterbox (ultrawide / tall windows); 137 tiles at 16:9
      const W0 = innerWidth, H0 = innerHeight, z0 = Math.min(W0 / 1920, H0 / 1080), ox = (W0 - 1920 * z0) / 2 / z0, oy = (H0 - 1080 * z0) / 2 / z0;
      const x0 = -Math.ceil(ox / S), x1 = Math.ceil((1920 + ox) / S), y0 = -Math.ceil(oy / S), y1 = Math.ceil((1080 + oy) / S);
      for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) { tile(x * S, y * S); if (x < x1 && y < y1) tile(x * S + S / 2, y * S + S / 2); }
      const hex = el("div", "vc-eog-hex");
      const T = 170, B = 910, t2 = 330, b2 = 750; // outer / inner y of the top and bottom rails
      // the frame in two halves (they slip apart on a failed run): main line, a thinner one inside it, joints, bright dashes
      const half = (cls, yo, yi, s) => {
        const g = sv("g", null, "vc-eog-hex-half " + cls);
        g.append(sv("path", { d: `M-900 ${yo}H330L520 ${yi}H1400L1590 ${yo}H2820` }, "vc-eog-hex-line"),
          sv("path", { d: `M-900 ${yo + 34 * s}H316L506 ${yi + 34 * s}H760M1160 ${yi + 34 * s}H1414L1604 ${yo + 34 * s}H2820` }, "vc-eog-hex-thin"),
          sv("path", { d: `M560 ${yi}H900M1020 ${yi}H1360` }, "vc-eog-hex-hi"),
          sv("path", { d: [[330, yo], [520, yi], [1400, yi], [1590, yo]].map(([x, y]) => `M${x} ${y - 9}l9 9l-9 9l-9-9z`).join("") }, "vc-eog-hex-dot"));
        return g;
      };
      const hs = sv("svg", { viewBox: "0 0 1920 1080" }); hs.append(half("is-top", T, t2, 1), half("is-bot", B, b2, -1));
      // the opening figure: two big interlocked diamonds around the core
      const pair = sv("svg", { viewBox: "0 0 1920 1080" }, "vc-eog-hex-pair");
      for (const [cx, c] of [[790, "is-l"], [1130, "is-r"]]) pair.append(sv("path", { d: `M${cx} 300l240 240l-240 240l-240-240z` }, c));
      hex.append(el("i", "vc-eog-hex-glow"), hs, pair);
      const hd = el("div", "vc-eog-hex-dia"); hd.append(el("i", "is-f"), el("i", "is-d"), el("i", "is-l"), el("i", "is-r"), el("i", "is-t"), el("i", "is-b"), el("i", "is-x"), el("i", "is-y"));
      const hsL = el("div", "vc-eog-hs is-l"); hsL.append(el("span"), el("b"));
      const hsR = el("div", "vc-eog-hs is-r"); hsR.append(el("b"), el("span"));
      hex.append(hd, hsL, hsR);
      const flood = el("div", "vc-eog-flood"); flood.append(el("i", "vc-eog-flood-lat"));
      // the payoff of a new record: rays, three rings and one short-lived canvas of gold shards behind the word
      const pay = el("div", "vc-eog-pay"); const burst = D.createElement("canvas"); burst.width = 960; burst.height = 540;
      pay.append(...recordStage(), burst);
      bg.append(pay);
      intro.append(hex, tiles, flood);
      // the rail on top during the cut (VALORANT's "COMPETITIVE" line): drill mode · map
      const rail = mk("div", "vc-eog-rail"); rail.setAttribute("aria-hidden", "true");
      const railT = el("span"); rail.append(el("i"), railT, el("i"));
      // headline: reason · drill, the word with the two side numbers, the gold status line. After the cut the word
      // travels to the top left (the client's results header) and the lines under it hand over to the Summary tab.
      const hero = mk("div", "vc-eog-hero");
      const kick = el("p", "vc-eog-kick");
      const head = el("div", "vc-eog-head");
      const word = el("h1", "vc-eog-word"); word.append(el("span", "vc-eog-w"), el("span", "vc-eog-g"), el("span", "vc-eog-c"));
      for (const x of word.children) x.setAttribute("aria-hidden", "true");
      const flL = el("b", "vc-eog-fl is-l"), flR = el("b", "vc-eog-fl is-r");
      head.append(flL, word, flR);
      const gold = el("div", "vc-eog-gold"); gold.append(el("i", "vc-eog-gold-rule is-l"), el("b"), el("i", "vc-eog-gold-rule is-r"));
      const goldSub = el("p", "vc-eog-gold-sub");
      hero.append(kick, head, gold, goldSub);
      // the client's tab row: Overview (+ Pre-aim review, Full stats), mode · map on the right
      const tabs = mk("nav", "vc-eog-tabs"); tabs.setAttribute("aria-label", "Run results");
      const tabRow = el("div", "vc-eog-tabrow"); tabRow.setAttribute("role", "tablist");
      const tabBtn = {};
      for (const [id, label] of TABS) {
        const b = el("button", "vc-eog-tab"); b.type = "button"; b.dataset.tab = id; b.setAttribute("role", "tab"); b.setAttribute("aria-selected", "false");
        b.append(el("span", "", label));
        b.addEventListener("click", () => this.setTab(id, true));
        tabBtn[id] = b; tabRow.append(b);
      }
      const tabMeta = el("div", "vc-eog-tabmeta"); const tabMetaT = el("span"); tabMeta.append(tabMetaT);
      const tabKeys = el("span", "vc-eog-tabkeys"); tabKeys.append(el("span", "vc-kbd", "←"), el("span", "vc-kbd", "→"));
      tabs.append(el("span", "vc-eog-tabk", "Results"), tabRow, tabKeys, tabMeta);
      // the panes
      const pane = (id) => { const p = mk("section", "vc-eog-pane is-" + id); p.dataset.tab = id; p.setAttribute("role", "tabpanel"); return p; };
      const pSum = pane("summary"), pStat = pane("stats");
      const agent = mk("img", "vc-eog-agent"); agent.alt = ""; agent.decoding = "async"; agent.setAttribute("aria-hidden", "true");
      agent.addEventListener("error", () => { agent.hidden = true; });
      agent.addEventListener("load", () => { agent.hidden = false; });
      agent.hidden = true;
      const back = mk("div", "vc-e2-back"); back.setAttribute("aria-hidden", "true");
      const foot = mk("div", "vc-eog-foot");
      const hints = el("div", "vc-eog-hints");
      const acts = el("div", "vc-eog-acts");
      foot.append(hints, acts);
      this.ui = { back, bg, intro, burst, hsL, hsR, rail, railT, hero, kick, head, word, flL, flR, gold, goldSub, tabs, tabBtn, tabMetaT, pSum, pStat, agent, foot, hints, acts };
      this.own = [bg, back, hero, agent, rail, tabs, pSum, pStat, foot, intro];
      ov.prepend(...this.own);
      this.tab = "summary"; ov.dataset.vcTab = "summary"; tabBtn.summary.setAttribute("aria-selected", "true");
      this.fit();
      this.onResize = () => this.fit();
      window.addEventListener("resize", this.onResize);
      // keys: Enter/Esc during the intro jump it to its end; then Enter = Play again, ←/→ = tabs,
      // Esc = back to Overview from any other tab, then the game's Back
      this.onKey = (e) => {
        if (e.defaultPrevented || e.repeat || e.altKey || e.ctrlKey || e.metaKey || !this.cur || !this.cur.isConnected) return;
        const t = e.target, inField = t && t.closest && t.closest("input,textarea,select,[contenteditable=true]");
        if (inField) return;
        const cap = e.eventPhase === Event.CAPTURING_PHASE;
        if (cap && (e.key === "Enter" || e.key === "Escape") && this.skip()) { e.preventDefault(); e.stopImmediatePropagation(); return; }
        const pick = (cls) => this.cur.querySelector(".al-run-actions ." + cls);
        if (cap && this.pl()) { // in a playlist: Enter / Space = on, R = this drill again, N = skip its other rounds, Esc = leave
          const how = { Enter: "next", " ": "next", r: "again", n: "skip", Escape: this.tab === "summary" ? "leave" : "" }[e.key.length > 1 ? e.key : e.key.toLowerCase()];
          const own = t && t.closest && t.closest(".vc-eog-plb");
          if (how) { e.preventDefault(); e.stopImmediatePropagation(); if (how === "next" && own) own.click(); else { this.stopAuto(); window.__aimPlaylist.go(how); } return; }
        }
        if (cap && (e.key === "ArrowLeft" || e.key === "ArrowRight")) { if (this.step(e.key === "ArrowRight" ? 1 : -1)) { e.preventDefault(); e.stopImmediatePropagation(); } return; }
        if (e.key === "Escape" && cap && this.tab !== "summary") { e.preventDefault(); e.stopImmediatePropagation(); this.setTab("summary", true); return; }
        if (e.key === "Escape" && !cap) { const b = pick("al-secondary-btn"); if (b && !b.disabled) { e.preventDefault(); b.click(); } }
        else if (e.key === "Enter" && cap) {
          // a focused button gets Enter itself: the game's window handler cancels the native activation, so click it here
          // (tabs switch on click and arrows; Enter on a focused tab still means Play again)
          const own = t && t.closest && t.closest("button:not([role=tab]),a,[role=button]");
          const b = own && this.cur.contains(own) ? own : own ? null : pick("al-primary-btn");
          if (b && !b.disabled) { e.preventDefault(); b.click(); }
        }
      };
      window.addEventListener("keydown", this.onKey, true); window.addEventListener("keydown", this.onKey);
      // a click during the intro skips it (and does not reach a button underneath)
      this.onDown = (e) => { if (e.button === 0 && this.skip()) { e.preventDefault(); e.stopPropagation(); this.swallow = true; } };
      this.onClick = (e) => { if (this.swallow) { this.swallow = false; e.preventDefault(); e.stopPropagation(); } };
      this.held = false; this.onHold = (e) => { if (!this.intro().length && !e.target.closest?.(".vc-eog-foot")) this.held = true; };
      for (const n of ["pointerdown", "wheel"]) ov.addEventListener(n, this.onHold, { passive: true });
      ov.addEventListener("pointerdown", this.onDown, true); ov.addEventListener("click", this.onClick, true);
      if (motionOff()) ov.classList.add("vc-static");
      this.sync(true);
      this.mo = new MutationObserver((recs) => {
        if (recs.every((r) => { const t = r.target.nodeType === 1 ? r.target : r.target.parentElement; return t && t.closest && t.closest("[data-vc-own]"); })) return;
        if (!this.raf) this.raf = requestAnimationFrame(() => { this.raf = 0; this.sync(false); });
      });
      this.mo.observe(ov, { subtree: true, childList: true, characterData: true, attributes: true, attributeFilter: ["class"] });
    },
    // the intro's animations (ours, inside the overlay) that are still running
    intro() { const ov = this.cur; if (!ov || !ov.getAnimations) return []; return ov.getAnimations({ subtree: true }).filter((a) => a.playState !== "finished" && (a === (this.count && this.count.anim) || (typeof a.animationName === "string" && a.animationName.startsWith("vc-r-")))); },
    skip() { const run = this.intro(); if (!run.length || this.cur.classList.contains("vc-eog-skipped")) return false; this.cur.classList.add("vc-eog-skipped"); for (const a of run) { try { a.finish(); } catch {} } this.tick(true); return true; },
    tabsOn() { const u = this.ui; return u ? TABS.map(([id]) => id).filter((id) => !u.tabBtn[id].hidden) : []; },
    step(d) { const on = this.tabsOn(); if (on.length < 2) return false; const i = on.indexOf(this.tab); this.setTab(on[(i + d + on.length) % on.length], true); return true; },
    setTab(id, user) {
      const ov = this.cur, u = this.ui; if (!ov || !u || !u.tabBtn[id] || u.tabBtn[id].hidden) return;
      if (user) { this.skip(); ov.classList.add("vc-eog-tabbed"); }
      if (this.tab === id && ov.dataset.vcTab === id) return;
      this.tab = id; ov.dataset.vcTab = id;
      for (const [k, b] of Object.entries(u.tabBtn)) { b.setAttribute("aria-selected", String(k === id)); b.tabIndex = k === id ? 0 : -1; }
      ov.classList.toggle("vc-eog-open", id === "stats" || id === "preaim");
      if (user) { try { u.tabBtn[id].focus({ preventScroll: true }); } catch {} }
    },
    // the old Details drawer's API: open = the pre-aim review (or Full stats), close = Overview
    toggle(force) {
      const u = this.ui; if (!u) return;
      const tgt = !u.tabBtn.preaim.hidden ? "preaim" : "stats";
      const on = force == null ? this.tab === "summary" : !!force;
      this.setTab(on ? tgt : "summary", true);
    },
    fit() {
      const ov = this.cur; if (!ov) return;
      const W = innerWidth, Hh = innerHeight, z = Math.min(W / 1920, Hh / 1080);
      ov.style.setProperty("--vc-z", String(z));
      ov.style.setProperty("--vc-ox", `${((W - 1920 * z) / 2 / z).toFixed(2)}px`);
      ov.style.setProperty("--vc-oy", `${((Hh - 1080 * z) / 2 / z).toFixed(2)}px`);
    },
    // where the headline goes after the cut: the word's left edge to x 96, its top to y 108, scaled (canvas px, no zoom)
    place() {
      const u = this.ui; if (!u) return;
      const h = u.head, w = u.word; if (!h.offsetWidth) return;
      const k = Math.min(.56, 760 / Math.max(1, w.offsetWidth)), dx = w.offsetLeft - (w.offsetParent === h ? 0 : h.offsetLeft);
      h.style.setProperty("--hs", k.toFixed(3));
      h.style.setProperty("--hx", `${(96 - h.offsetLeft - dx * k).toFixed(1)}px`);
      this.cur.style.setProperty("--ww", `${(96 + w.offsetWidth * k).toFixed(0)}px`); // the drill's name starts where the word ends
      // the status plate flies from the agent's chest to its place in the score card
      const from = u.gold.querySelector("b"), to = u.pSum.querySelector(".vc-e2-st>b"), xy = (e) => { let x = 0, y = 0; for (; e && e !== this.cur; e = e.offsetParent) { x += e.offsetLeft; y += e.offsetTop; } return [x, y]; };
      if (from && to && from.offsetWidth && to.offsetWidth) { const [ax, ay] = xy(from), [bx, by] = xy(to); u.gold.style.setProperty("--g", `translate(${bx - ax}px,${by - ay}px) scale(${(to.offsetWidth / from.offsetWidth).toFixed(4)},${(to.offsetHeight / from.offsetHeight).toFixed(4)})`); }
      // where the word stands in the cut: the frame folds onto its middle, the two numbers go to its sides
      this.cur.style.setProperty("--wc", `${(xy(w)[1] + w.offsetHeight / 2).toFixed(1)}px`);
      for (const side of ["is-l", "is-r"]) {
        const a = this.cur.querySelector(`.vc-eog-hs.${side}`), b = this.cur.querySelector(`.vc-eog-fl.${side}`), n = a && a.querySelector("b"); if (!n || !b || !n.offsetWidth || !b.offsetWidth) continue;
        const [ax] = xy(n), [bx, by] = xy(b), mid = ax + n.offsetWidth / 2; a.style.transformOrigin = `${n.offsetLeft + n.offsetWidth / 2}px 50%`;
        a.style.setProperty("--tx", `${(bx + b.offsetWidth / 2 - mid).toFixed(1)}px`); a.style.setProperty("--ty", `${(by + b.offsetHeight / 2 - 540).toFixed(1)}px`);
      }
      h.style.setProperty("--hy", `${(52 - u.hero.offsetTop - h.offsetTop).toFixed(1)}px`);
    },
    data() {
      if (!this.comps || !this.comps.RunReport || this.comps.RunReport.isUnmounted) this.comps = findComps(["RunReport", "ResultOverlay"]);
      const rr = this.comps.RunReport, ro = this.comps.ResultOverlay;
      return { props: rr && rr.props, st: storeOf(ro || rr) };
    },
    // count-up: driven by a WAAPI timing on the score, so skipping (finish) or stepping currentTime lands every number
    tick(once) {
      const c = this.count; if (!c) return;
      const t = c.anim && c.anim.effect ? c.anim.effect.getComputedTiming().progress : 1;
      const k = c.anim && c.anim.playState === "finished" ? 1 : t == null ? (c.anim && c.anim.currentTime > 0 ? 1 : 0) : t;
      for (const it of c.items) { const s = numText(it.p, k); if (it.node.textContent !== s) it.node.textContent = s; }
      this.drawStage();
      if (once || !this.cur) return;
      if (k < 1 || (c.anim && c.anim.playState !== "finished")) { if (performance.now() - c.t0 < 120000) c.raf = requestAnimationFrame(() => this.tick()); }
    },
    // ---------- one model of the run, from the store (read-only) with the DOM as fallback
    model(first) {
      const ov = this.cur;
      let d = {}; try { d = this.data(); } catch (e) { d = {}; }
      const p = d.props || null, s = (p && p.summary) || null, st = d.st;
      const v = ov.querySelector(".al-result-verdict, .al-result-verdict-splash");
      const run = (st && val(st.lastResult)) || null, out = (st && val(st.lastOutcome)) || null;
      const brief = st && val(st.sceneBrief), mapId = st && val(st.sceneMapId);
      const facts = txt(ov, ".al-result-sub");
      const stats = s && Array.isArray(s.stats) ? s.stats.map((x) => ({ label: x.label, value: String(x.value).trim() }))
        : [...ov.querySelectorAll(".al-run-strip > div")].map((t) => { const b = t.querySelector("b"); return { label: txt(t, "span"), value: b ? (b.firstChild && b.firstChild.nodeType === 3 ? b.firstChild.textContent : b.textContent).trim() : "" }; });
      let killed = out && out.targetsKilled, total = out && out.targetsTotal;
      const hasKt = isN(killed) && isN(total) && +total > 0;
      // outcome: the game's endReason. Time running out only fails a drill that had bots left to kill
      const kind = (out && out.endReason) || (v ? ([...v.classList].find((c) => c.startsWith("is-")) || "").slice(3) : "");
      const outcome = kind === "cleared" ? "win" : kind === "died" ? "died" : kind === "time" && hasKt && +killed < +total ? "time" : "done";
      const tm = /Time\s+([\d.]+)\s*s/i.exec(facts);
      const dur = run && +run.duration > 0 ? +run.duration : tm ? +tm[1] : null;
      const kills = out && Array.isArray(out.kills) ? out.kills.filter((k) => k && isN(k.at)).map((k) => ({ at: +k.at, hs: !!k.headshot })).sort((a, b) => a.at - b.at) : [];
      const tracking = !!(run && run.scoring === "tracking");
      // score: points, or seconds on a clear-time drill ("9 / 14" bots when it was not cleared)
      const low = !!(s && s.lowerBetter), unit = (s && s.unit) || "pts";
      const score = s && isN(s.score) ? +s.score : !s && run && isN(run.score) ? +run.score : null;
      const num = (x) => (low ? (+x).toFixed(2) : fmt(+x)), show = (x) => `${num(x)} ${low ? "s" : unit}`;
      const unscored = !!s && score == null;
      const scoreTxt = score != null ? num(score) : s && s.score != null ? String(s.score).replace(/\s+/g, " ") : (txt(ov, ".al-big-score").match(/[\d,.]+/) || [""])[0];
      // history: the report's last runs (this run is the last one) + the raw rows behind it (more fields, the all-time best)
      const rows = s && Array.isArray(s.recent) ? s.recent : [];
      const lw = st && ((val(st.lastWorkshop)) || (val(st.lastPw))) || null;
      const raw = lw && lw.prior && Array.isArray(lw.prior.recent) ? lw.prior.recent : [];
      const failed = new Set(raw.filter((x) => low && x && x.end && x.end !== "cleared").map((x) => x.id));
      const past = rows.slice(0, -1).filter((x) => x && isN(x.score) && (!low || +x.score > 0) && !failed.has(x.id));
      const prior = past.map((x) => +x.score);
      const allBest = lw && lw.prior && lw.prior.summary && lw.prior.summary.best;
      const bs = prior.slice(); if (allBest && isN(low ? allBest.seconds : allBest.score) && !(low && allBest.end && allBest.end !== "cleared")) bs.push(+(low ? allBest.seconds : allBest.score));
      if (s && !s.isBest && isN(s.best) && +s.best > 0) bs.push(+s.best);
      const oldBest = bs.length ? (low ? Math.min(...bs) : Math.max(...bs)) : null;
      const m = {
        p, s, st, run, out, kind, outcome, won: outcome === "win", lost: outcome === "died" || outcome === "time", stats, hasKt, killed: hasKt ? +killed : null, total: hasKt ? +total : null, dur, kills, tracking,
        low, unit, score, scoreTxt, num, show, unscored, prior, past, oldBest, rows, raw, noHist: p && p.history === false ? p.noHistoryNote || "Not recorded in training history" : "",
        vDet: v ? txt(v, "span") : "", name: txt(ov, ".al-result-head h2"),
        wtype: brief && brief.workshop && brief.workshop.type,
        mapName: (load.lastMap && load.lastMap !== "Training" ? load.lastMap : "") || (typeof mapId === "string" && mapId ? mapId.replace(/[-_]/g, " ") : ""),
        art: load.lastArt || (typeof mapId === "string" && /^[a-z]+$/.test(mapId) ? `/images/map-splash/${mapId}.webp` : ""),
        first,
      };
      m.status = statusOf(m);
      m.record = !!(m.status && m.status.cls === "is-best" && !m.lost);
      // the coaching numbers: this run, your average / best / last run where the history has the field
      m.nums = [];
      if (run) for (const def of tracking ? METRICS_TRACK : METRICS) {
        const get = (r) => (def.k === "headshot" ? (+r.humanoidHits > 0 && isN(r.headshots) ? +r.headshots / +r.humanoidHits * 100 : null) : isN(r[def.k]) ? +r[def.k] : null);
        const x = get(run);
        if (x == null || (!tracking && !(+run.shots > 0)) || (def.k === "avgKillTime" && !(x > 0))) continue;
        let h = raw.map(get), hr = past.map(get);
        h = (hr.some((q) => q != null) ? hr : h).filter((q) => q != null && (def.k !== "avgKillTime" || q > 0));
        m.nums.push({ def, v: x, avg: h.length ? mean(h) : null, best: h.length ? (def.dir > 0 ? Math.max(...h) : Math.min(...h)) : null, last: h.length ? h[h.length - 1] : null, n: h.length, tier: tierOf(def, x) });
      }
      // the splits: time to the first kill, then between kills
      m.gaps = kills.map((k, i) => k.at - (i ? kills[i - 1].at : 0));
      const mid = m.gaps.slice(1).sort((a, b) => a - b); m.gapMid = mid.length ? mid[mid.length >> 1] : null;
      m.slow = m.fast = -1;
      m.gaps.forEach((g, i) => { if (!i) return; if (m.slow < 0 || g > m.gaps[m.slow]) m.slow = i; if (m.fast < 0 || g < m.gaps[m.fast]) m.fast = i; });
      if (mid.length < 2) m.slow = m.fast = -1;
      // the game's pre-aim points, read from its own panel
      m.pre = [...ov.querySelectorAll(".al-ps-tile")].map((t) => ({ n: t.dataset.n, place: txt(t, ".al-ps-place"), deg: parseFloat(txt(t, ".al-ps-deg")), killer: !!t.querySelector(".al-ps-killer") })).filter((t) => isFinite(t.deg));
      return m;
    },
    // what went well / what to fix: every number is rated by openVaim's own range and by the distance to your average;
    // the best and the worst ones are said in words
    verdicts(m) {
      const good = [], bad = [];
      for (const q of m.nums) {
        const { def } = q, d = q.avg != null ? (q.v - q.avg) * def.dir : null;
        const rel = q.avg ? Math.max(-1, Math.min(1, d / Math.abs(q.avg) * 4)) : 0;
        if (def.only && q.v < def.only) continue; // only worth saying when it is a problem
        const rate = (q.tier != null ? (q.tier - 1.5) * .55 : 0) + rel;
        const close = d == null || Math.abs(d) < (def.unit === "ms" ? 8 : 1);
        const step = def.unit === "ms" ? Math.round(Math.abs(d || 0)) : +Math.abs(d || 0).toFixed(1);
        const cmp = d == null ? "" : close ? `level with your average` : `${step} ${def.unit} ${def.unit === "ms" ? (d > 0 ? "faster than" : "slower than") : def.dir > 0 ? (d > 0 ? "above" : "below") : (d > 0 ? "fewer than" : "more than")} your average`;
        const cap = (t) => t.charAt(0).toUpperCase() + t.slice(1);
        const next = def.tiers && q.tier < 3 ? def.tiers[q.tier] : null;
        const range = q.tier != null && q.tier > 0 ? `${TIER[q.tier]} range` : "";
        good.push({ rate: rate + (def.only ? -9 : 0), num: def.show(q.v), title: def.label, short: cmp && !close ? cap(cmp.replace(" your average", " average")) : range || cap(cmp), text: [range, cmp].filter(Boolean).map((t, i) => (i ? t : cap(t))).join(", ") });
        bad.push({ rate, num: def.show(q.v), title: def.label, text: `${q.tier === 0 || rel < -.2 ? def.bad : q.tier > 0 ? `${TIER[q.tier]} already.` : "Near your average."} ${def.tip}`, goal: next != null ? `Aim for ${next}% or ${def.dir > 0 ? "more" : "less"}` : cmp && !close ? cap(cmp) : "" });
      }
      const worst = m.pre.slice().sort((a, b) => b.deg - a.deg)[0];
      if (worst && worst.deg > 3) bad.push({ rate: worst.deg > 8 || worst.killer ? -1.3 : -.4, num: `${worst.deg.toFixed(1)}°`, title: `Crosshair off at ${worst.place || "point " + worst.n}`, text: worst.killer ? "This bot killed you. Aim at its spot before you peek." : "Your worst pre-aim. Aim at that spot before you peek.", tab: "preaim", goal: "See it on the map" });
      if (m.slow > 0 && m.gaps[m.slow] > m.gapMid * 1.6) bad.push({ rate: -.75, num: `${secs(m.gaps[m.slow])} s`, title: `Slow between kills ${m.slow} and ${m.slow + 1}`, text: `Usually ${secs(m.gapMid)} s. Know your next angle before you move on.` });
      const kb = m.run && Array.isArray(m.run.killsByMisses) ? m.run.killsByMisses.map((x) => +x || 0) : [], kt = kb.reduce((a, c) => a + c, 0);
      if (kt > 3 && kb[0] / kt >= .55) good.push({ rate: .25 + kb[0] / kt - .5, num: `${kb[0]} of ${kt}`, title: "Kills without a miss", text: "The first shots did the job" });
      if (m.outcome === "win" && m.hasKt && m.killed >= m.total && m.run && !(+m.run.damageTaken > 0) && +m.run.enemyShotsFaced > 0) good.push({ rate: .9, num: "0", title: "Damage taken", text: `${m.run.enemyShotsFaced} shots came your way, none hit` });
      if (m.lost && m.hasKt && !m.killed && m.dur != null) bad.push({ rate: -2, num: `${s1(m.dur)} s`, title: "No kill this run", text: m.outcome === "died" ? "You died before the first kill. Take the first angle slower." : "Time ran out before the first kill. Head straight for the first bot." });
      good.sort((a, b) => b.rate - a.rate); bad.sort((a, b) => a.rate - b.rate);
      const fix = bad.slice(0, 2).filter((x, i) => !i || x.rate < .15);
      const used = new Set(fix.map((x) => x.title));
      const well = good.filter((x) => x.rate > .1 && !used.has(x.title)).slice(0, 2);
      return { well, fix };
    },
    sync(first) {
      const ov = this.cur, u = this.ui; if (!ov || !u) return;
      const m = this.model(first); this.m = m;
      ov.dataset.vcKind = m.lost ? "loss" : "win"; ov.dataset.vcEnd = m.outcome;
      ov.classList.toggle("vc-eog-rec", m.record);
      const pm = !!ov.querySelector(":scope > .al-pm"), ps = !!ov.querySelector(".al-ps"), bots = !!ov.querySelector(":scope > .al-bots-card");
      ov.classList.toggle("vc-eog-pm", pm); ov.classList.toggle("vc-eog-ps", ps); ov.classList.toggle("vc-eog-bots", bots);
      const setImg = (img, src) => { if (src && img.getAttribute("src") !== src) img.setAttribute("src", src); };
      const setT = (n, t) => { if (n.textContent !== t) n.textContent = t; };
      setImg(u.bg.querySelector(".vc-eog-map"), m.art);
      u.bg.classList.toggle("no-map", !m.art);
      // the player's agent, full art: stands in front of the word, and carries the head / body numbers on the Overview
      const port = load.lastAgent || (D.querySelector(".al-wk-hero-agent") || {}).src || "";
      const agentSrc = /agent-portraits\//.test(port) ? port.replace("agent-portraits/", "agent-art/") : /agent-art\//.test(port) ? port : "";
      if (agentSrc) setImg(u.agent, agentSrc); else u.agent.hidden = true;
      const W = { win: "Victory", died: "Eliminated", time: "Time up", done: "Complete" }[m.outcome];
      if (u.word.dataset.w !== W) { u.word.dataset.w = W; u.word.setAttribute("aria-label", W); u.word.querySelectorAll("span").forEach((x) => setT(x, W)); }
      const ksig = [m.vDet, m.name].join("|");
      if (u.kick.dataset.sig !== ksig) {
        u.kick.dataset.sig = ksig; u.kick.textContent = "";
        if (m.vDet) u.kick.append(el("b", "", m.vDet));
        if (m.name) u.kick.append(el("span", "", m.name));
      }
      const railTxt = [m.wtype && MODE[m.wtype], m.mapName].filter(Boolean).join(" · ") || "Training";
      setT(u.railT, railTxt); setT(u.tabMetaT, railTxt);
      const status = m.status;
      u.gold.hidden = u.goldSub.hidden = !status;
      if (status) { setT(u.gold.querySelector("b"), status.word); u.gold.className = "vc-eog-gold " + status.cls; setT(u.goldSub, m.record ? `${m.num(m.oldBest)} → ${m.show(m.score)}` : status.sub); }
      // the two side numbers (VALORANT's ALLIES 13 / 6 ENEMIES): bots down / bots left
      const left = m.hasKt ? Math.max(0, m.total - m.killed) : null;
      setT(u.flL, m.hasKt ? String(m.killed) : ""); setT(u.flR, m.hasKt ? String(left) : "");
      u.flL.hidden = u.flR.hidden = !m.hasKt;
      setT(u.hsL.querySelector("span"), m.hasKt ? "Bots down" : "Score"); setT(u.hsL.querySelector("b"), m.hasKt ? String(m.killed) : m.scoreTxt || "—");
      setT(u.hsR.querySelector("b"), m.hasKt ? String(left) : m.dur != null ? s1(m.dur) : ""); setT(u.hsR.querySelector("span"), m.hasKt ? "Left" : "Seconds");
      u.hsR.hidden = !m.hasKt && m.dur == null;
      // which tabs exist
      const has = { summary: true, preaim: pm || ps, stats: bots };
      for (const [id] of TABS) u.tabBtn[id].hidden = !has[id];
      setT(u.tabBtn.preaim.querySelector("span"), pm ? "Pre-aim review" : "Pre-aim");
      if (!has[this.tab]) this.setTab("summary");
      // panes (each re-renders only when its data signature changes)
      const sig = JSON.stringify([m.outcome, m.scoreTxt, m.status, m.vDet, m.name, m.mapName, m.killed, m.total, m.dur, m.kills, m.stats, m.prior, m.oldBest, m.nums.map((q) => [q.def.k, q.v, q.avg]), m.pre, m.run && [m.run.shots, m.run.hits, m.run.headshots, m.run.killsByMisses], bots]);
      if (u.pSum.dataset.sig !== sig) {
        u.pSum.dataset.sig = u.pStat.dataset.sig = sig;
        // late data (after the intro's own timing) lands without replaying the intro's delays
        u.pSum.classList.toggle("is-re", !m.first && performance.now() - (this.t0 || 0) > 1500);
        this.renderSummary(m);
      }
      // actions
      const gb = [...ov.querySelectorAll(".al-run-actions button")];
      const asig = gb.map((b) => b.className + ":" + b.textContent.trim() + ":" + b.disabled).join("|");
      const pl = this.pl(), psig = pl ? JSON.stringify(pl) : "";
      if (u.acts.dataset.sig !== asig + psig) {
        u.acts.dataset.sig = asig + psig; u.acts.textContent = u.hints.textContent = "";
        ov.classList.toggle("vc-eog-pl", !!pl);
        if (pl) this.playlistActs(pl);
        else gb.sort((a, b) => (a.classList.contains("al-primary-btn") ? 1 : 0) - (b.classList.contains("al-primary-btn") ? 1 : 0)).forEach((b) => {
          const prim = b.classList.contains("al-primary-btn");
          const nb = el("button", prim ? "vc-cta vc-eog-cta" : "vc-eog-back");
          nb.type = "button"; nb.disabled = b.disabled;
          if (!prim) nb.append(el("i", "vc-eog-backchev"));
          nb.append(el("span", "", b.textContent.trim()));
          if (prim) nb.append(el("i", "vc-chev"));
          nb.addEventListener("click", () => { if (b.isConnected) b.click(); });
          u.acts.append(nb);
        });
      }
      if (!u.hints.childElementCount && !pl) for (const [k, t] of [["Enter", "Play again"], ["Esc", "Back"]]) { const r = el("span"); r.append(el("span", "vc-kbd", k), el("span", "", t)); u.hints.append(r); }
      this.place();
      if (first) {
        const pr = u.acts.querySelector(".vc-eog-cta"); if (pr) requestAnimationFrame(() => { try { pr.focus({ preventScroll: true }); } catch {} });
        const go = () => this.place(); requestAnimationFrame(go);
        if (D.fonts && D.fonts.ready) D.fonts.ready.then(go).catch(() => {});
      }
    },
    // ---------- a drill of a playlist: the same screen, but it goes on instead of starting over ----------
    pl() { try { return window.__aimPlaylist?.result?.() || null; } catch { return null; } },
    playlistActs(pl) {
      const u = this.ui, go = (how) => { this.stopAuto(); window.__aimPlaylist.go(how); };
      const again = pl.what === "again", done = pl.what === "done", key = (k, t, how) => { const b = el("button", "vc-eog-plb"); b.type = "button"; b.append(el("span", "vc-kbd", k), el("span", "", t)); b.addEventListener("click", () => go(how)); return b; };
      // where you are: one step per drill, the one just played lit up to the round you are at
      const bar = el("div", "vc-eog-plbar"), steps = el("div", "vc-eog-plsteps");
      pl.steps.forEach((s) => { const i = el("i", s && "is-" + s); if (s === "now") i.style.setProperty("--f", String(pl.part)); steps.append(i); });
      const t = el("p"); t.append(el("b", "", pl.name), el("span", "", `Drill ${pl.i + 1} of ${pl.n}${pl.rounds > 1 ? `, round ${pl.round} of ${pl.rounds}` : ""}`)); bar.append(t, steps);
      const cta = el("button", "vc-cta vc-eog-cta vc-eog-plnext"); cta.type = "button";
      const txt = el("span", "vc-eog-pltxt"), kick = el("small", "", again ? "Same drill" : done ? "That was the last one" : `Next drill, ${pl.next.at + 1} of ${pl.n}`);
      txt.append(kick, el("strong", "", again ? `Round ${pl.round + 1} of ${pl.rounds}` : done ? "Playlist results" : pl.next.name));
      if (!again && !done) { const p = pl.next.pic?.() || window.__aimPlaylist.result()?.next?.pic?.(); if (p) { p.classList.add("vc-eog-plpic"); cta.append(p); } }
      cta.append(txt, el("i", "vc-chev"), el("i", "vc-eog-pltime"));
      cta.addEventListener("click", () => go("next"));
      u.hints.append(key("Esc", "Leave", "leave"));
      if (again) u.hints.append(key("N", pl.next ? "Next drill" : "Finish", "skip"));
      u.hints.append(key("R", "Play again", "again"));
      u.acts.append(bar, cta);
      if (pl.auto && !this.held) this.startAuto(kick, cta);
    },
    // Auto next: 8 seconds once the numbers have landed. Any click, tab or scroll on the results stops it.
    startAuto(kick, cta) {
      clearInterval(this.auto); const text = kick.textContent; let left = 8;
      this.auto = setInterval(() => {
        if (!this.cur || !cta.isConnected) return this.stopAuto();
        if (this.held) { kick.textContent = text; cta.classList.remove("is-auto"); return this.stopAuto(); }
        if (performance.now() - this.t0 < 3500 && this.intro().length) return;
        cta.classList.add("is-auto"); kick.textContent = `${text}, starts in ${left}`;
        if (left-- <= 0) { this.stopAuto(); window.__aimPlaylist.go("next"); }
      }, 1000);
    },
    stopAuto() { clearInterval(this.auto); this.auto = 0; },
    layer(cls, i) { const e = el("div", "vc-eog-l " + cls); e.style.setProperty("--l", String(i)); return e; },
    // ---------- the stats, one screen: the word lands in the header, then result and score → the numbers that matter →
    // what to work on → the details and the run. Every block has its own entrance (endscreen.css), any key jumps to the end.
    renderSummary(m) {
      const P = this.ui.pSum, L = this.layer, st = m.status, counts = []; P.textContent = "";
      const count = (node, text) => { const p = numParts(text); if (p) counts.push({ node, p }); return node; };
      const top = L("vc-e2-top", 0), fold = el("i", "vc-e2-fold"), who = el("div", "vc-e2-who"), facts = el("p");
      if (m.name) who.append(el("b", "", m.name));
      const railT = this.ui.railT.textContent;
      for (const t of [railT !== "Training" && railT, m.outcome === "done" ? "Run finished" : m.vDet, m.dur != null && `${s1(m.dur)} s`, !m.lost && m.run && +m.run.damageTaken > 0 && `${Math.round(+m.run.damageTaken)} damage taken`]) if (t) facts.append(el("span", "", t));
      who.append(facts); top.append(who); P.append(top);
      // behind the word and the agent: the folded tone, its edge, the plane the agent stands on
      const back = this.ui.back; if (!back.childElementCount) back.append(fold, el("i", "vc-e2-top-l"), el("i", "vc-e2-plane"), trim());
      // the score, what it means, and your last runs as bars with this one last
      const sc = L("vc-e2-p vc-e2-score", 1), scV = el("b", "vc-e2-sc"), scN = el("span", "", m.scoreTxt || "—");
      count(scN, m.scoreTxt); scV.append(scN, el("small", "", m.low && m.score != null ? "s" : m.unit)); sc.append(scV);
      if (st) { const w = el("div", "vc-e2-st " + st.cls); w.append(el("b", "", st.word)); if (st.sub) w.append(el("span", "", st.sub)); sc.append(w); }
      P.append(sc);
      // your last runs against your average: the first thing next to the score. Bars = score, dashed line = average, thin line = hit rate
      const ch = L("vc-e2-runs", 1), hd = el("div", "vc-e2-runs-h"), row = el("div", "vc-e2-bars-r"); hd.append(el("h2", "", m.prior.length ? `Last ${Math.min(m.prior.length, 15) + (m.score != null ? 1 : 0)} runs` : "Your runs")); ch.append(hd);
      if (m.prior.length) {
        const pts = [...m.prior.slice(-15).map((v) => ({ v })), ...(m.score != null ? [{ v: m.score, me: true }] : [])], avg = mean(m.prior), best = m.oldBest;
        const all = [...pts.map((x) => x.v), best, avg], lo = Math.min(...all), hi = Math.max(...all), span = hi - lo || 1, hgt = (v) => { const k = (v - lo) / span; return 22 + (m.low ? 1 - k : k) * 63; };
        if (m.score != null && m.prior.length > 1) {
          const up = (m.score - avg) * (m.low ? -1 : 1), pct = Math.round(Math.abs(m.score - avg) / Math.abs(avg || 1) * 100), place = 1 + m.prior.filter((v) => (m.low ? v < m.score : v > m.score)).length;
          const f1 = el("p", up >= 0 ? "is-up" : "is-down"), f2 = el("p");
          f1.append(el("b", "", `${pct}%`), el("span", "", m.low ? (up >= 0 ? "faster than average" : "slower than average") : up >= 0 ? "above average" : "below average"));
          f2.append(el("b", "", `#${place}`), el("span", "", `of ${m.prior.length + 1}`)); hd.append(f1, f2);
        }
        const dense = pts.length > 11;
        pts.forEach((x, i) => { const good = (x.v - avg) * (m.low ? -1 : 1) >= 0, c = el("span", (x.me ? "is-me" : "") + (good ? " is-over" : "")), f = el("i"); c.style.setProperty("--i", String(i)); f.style.height = `${hgt(x.v).toFixed(1)}%`; if (!dense || x.me) f.append(el("b", "", x.me && !m.low ? "Now" : m.low ? s1(x.v) : x.v >= 1000 ? (x.v / 1000).toFixed(1) + "k" : fmt(x.v))); c.title = m.show(x.v); c.append(f); row.append(c); });
        const line = (cls, v, k) => { const e = el("div", "vc-e2-line " + cls); e.style.bottom = `${hgt(v).toFixed(1)}%`; const t = el("span"); t.append(k + " ", el("b", "", m.num(v))); e.append(t); row.append(e); };
        if (Math.abs(hgt(avg) - hgt(best)) > 12) line("is-avg", avg, "Average");
        line("is-best", best, m.record ? "Old best" : "Best");
        const hits = [...m.past.slice(-15).map((r) => (isN(r.accuracy) ? +r.accuracy : null)), ...(m.score != null ? [m.run && isN(m.run.accuracy) ? +m.run.accuracy : null] : [])];
        if (!m.tracking && hits.length === pts.length && hits.every((v) => v != null) && hits.length > 2) {
          const a = Math.min(...hits), z = Math.max(...hits), sv = D.createElementNS("http://www.w3.org/2000/svg", "svg"), pl = D.createElementNS("http://www.w3.org/2000/svg", "polyline");
          sv.setAttribute("viewBox", "0 0 100 100"); sv.setAttribute("preserveAspectRatio", "none"); sv.setAttribute("class", "vc-e2-hr"); sv.setAttribute("aria-label", "Hit rate");
          pl.setAttribute("points", hits.map((v, i) => `${((i + .5) / hits.length * 100).toFixed(2)},${(78 - (z === a ? .5 : (v - a) / (z - a)) * 56).toFixed(2)}`).join(" ")); pl.setAttribute("pathLength", "1"); sv.append(pl); row.append(sv);
          const lg = el("p", "is-hr"); lg.append(el("i"), el("span", "", "Hit rate")); hd.append(lg);
        }
      } else { for (let i = 0; i < 8; i++) { const c = el("span", "is-ghost" + (i === 7 ? " is-me" : "")), f = el("i"); c.style.setProperty("--i", String(i)); f.style.height = `${30 + i * 8}%`; if (i === 7) f.append(el("b", "", "Now")); c.append(f); row.append(c); } hd.append(el("p", "vc-e2-none", m.noHist || "Play it again and your runs line up here.")); }
      ch.append(row); P.append(ch);
      // the numbers that matter most, each on openVaim's own Good / Great / Elite scale; the rest is the details list
      const mainN = m.nums.slice(0, 4), rest = m.nums.slice(4);
      const grid = L("vc-e2-tiles is-n" + mainN.length, 2);
      const better = (q) => (q.avg == null ? 0 : (q.v - q.avg) * q.def.dir), near = (q) => Math.abs(better(q)) < (q.def.unit === "ms" ? 8 : 1);
      mainN.forEach((q, i) => {
        const { def } = q, t = el("div", "vc-e2-p vc-e2-tile" + (q.tier != null ? " is-t" + q.tier : "")); t.style.setProperty("--i", String(i));
        const top2 = el("div", "vc-e2-tile-h"); top2.append(el("span", "", def.label));
        if (q.tier != null) top2.append(el("em", "", q.tier ? TIER[q.tier] : "Low"));
        const txtV = def.show(q.v), v = el("b", "vc-e2-tile-v" + (txtV.length > 5 ? " is-long" : "")), num = el("span", "", txtV); count(num, txtV); v.append(num);
        const d = el("p", "vc-e2-d " + (q.avg == null ? "" : near(q) ? "is-eq" : better(q) > 0 ? "is-up" : "is-down"));
        if (q.avg != null) { const diff = q.v - q.avg, n = def.unit === "ms" ? `${Math.round(Math.abs(diff))} ms` : Math.abs(diff).toFixed(1); if (!near(q)) d.append(el("i", diff > 0 ? "" : "is-dn"), el("b", "", n)); else d.append(el("b", "", "Same")); d.append(el("span", "", `average ${def.show(q.avg)}`)); }
        // the scale: three marks for the ranges, or your own best and average when the number has no ranges
        const g = el("div", "vc-e2-g"), ts = def.tiers, edge = ts ? (def.dir > 0 ? [0, Math.min(100, Math.max(ts[2] * 1.25, q.v))] : [Math.max(ts[0] * 1.4, q.v), 0]) : [Math.max(q.v, q.avg || 0) * 1.15, Math.min(q.v, q.best || q.v) * .85];
        const at = (x) => Math.max(0, Math.min(100, (x - edge[0]) / ((edge[1] - edge[0]) || 1) * 100));
        const f = el("i", "vc-e2-g-f"); f.style.width = `${at(q.v).toFixed(1)}%`; g.append(f);
        if (ts) ts.forEach((x) => { const k = el("i", "vc-e2-g-k"); k.style.left = `${at(x).toFixed(1)}%`; g.append(k); });
        if (q.avg != null) { const k = el("i", "vc-e2-g-a"); k.style.left = `${at(q.avg).toFixed(1)}%`; k.title = `Your average: ${def.show(q.avg)}`; g.append(k); }
        const ft = el("p", "vc-e2-ft"), beat = q.best != null && (q.v - q.best) * def.dir > 0 && def.show(q.v) !== def.show(q.best), nx = ts ? (q.tier < 3 ? q.tier : -1) : -1;
        if (q.best != null) ft.append(el("span", beat ? "is-new" : "", beat ? `New best, was ${def.show(q.best)}` : `Best ${def.show(q.best)}`));
        if (nx >= 0) ft.append(el("span", "", `${TIER[nx + 1]} ${def.dir > 0 ? "from" : "under"} ${ts[nx]}${def.unit === "ms" ? " ms" : "%"}`));
        t.append(top2, v, d, g, ft); grid.append(t);
      });
      if (mainN.length) P.append(grid);
      // what to work on, then what went well
      const vd = this.verdicts(m);
      const col = (cls, i, head, list) => {
        if (!list.length) return null;
        const c = L("vc-e2-p vc-e2-say " + cls, i), box = el("div", "vc-e2-say-l is-n" + list.length); c.append(el("h2", "", head), box);
        for (const x of list) {
          const r = el("div", "vc-e2-say-r"), t = el("p"); r.append(el("b", "", x.num));
          t.append(el("strong", "", x.title), el("span", "", cls === "is-well" ? x.short || x.text : x.text));
          if (x.tab) { const b = el("button", "vc-eog-say-go", x.goal); b.type = "button"; b.addEventListener("click", () => this.setTab(x.tab, true)); t.append(b); }
          else if (x.goal) t.append(el("em", "", x.goal));
          r.append(t); box.append(r);
        }
        P.append(c); return c;
      };
      const f = col("is-fix", 3, "Work on this", vd.fix), w = col("is-well", 4, "Going well", vd.well);
      if (f && !w) f.classList.add("is-alone"); if (w && !f) w.classList.add("is-alone");
      // the agent as the hit diagram: head and body share, tied to the art
      const r = m.run;
      if (r && +r.humanoidHits > 0 && isN(r.headshots)) {
        const hh = +r.headshots, all = +r.humanoidHits, hp = Math.round(hh / all * 100);
        const mk = (cls, k, v, sub) => { const d = L("vc-eog-hit " + cls, 3); const b = el("b"), n = el("span", "", String(v)); count(n, String(v)); b.append(n, el("small", "", "%")); d.append(el("i"), el("span", "vc-eog-hit-k", k), b, el("span", "vc-eog-hit-s", sub)); P.append(d); };
        // where the two lines start on this agent's art, in % of the picture: right edge of the head, height of the head, right edge of the body
        const AT = { astra: [53, 20, 52], breach: [52.5, 18, 57], brimstone: [53, 16, 56], clove: [53, 18, 50], deadlock: [48, 19, 52], gekko: [49, 18, 56], jett: [54, 18, 52], neon: [53, 20, 53], omen: [53, 19, 56], raze: [51.5, 20, 52], reyna: [52.5, 20, 53], skye: [52, 21, 55], sova: [53, 17, 55], tejo: [51, 17, 54], veto: [53.5, 13, 54], vyse: [51, 16, 55], waylay: [51.5, 22, 53], yoru: [54, 18, 57] };
        const at = AT[(/([\w-]+)\.\w+(?:\?|$)/.exec(this.ui.agent.getAttribute("src") || "") || [])[1]] || [53, 19, 54];
        ["--hit-hx", "--hit-hy", "--hit-bx"].forEach((k, i) => P.style.setProperty(k, at[i]));
        mk("is-head", "Head", hp, `${hh} of ${all} hits`); mk("is-body", "Body", 100 - hp, `${all - hh} of ${all} hits`);
        if (all <= 60) { const hs = L("vc-e2-hits", 3); for (let i = 0; i < all; i++) { const x = el("i", i < hh ? "is-h" : ""); x.style.setProperty("--i", String(i)); hs.append(x); } P.append(hs); } // one mark per hit
      }
      const det = rest.slice(0, 3).map((q) => [q.def.label, q.def.show(q.v), q.avg != null ? `average ${q.def.show(q.avg)}` : "", near(q) ? "" : better(q) > 0 ? "is-up" : "is-down"]);
      const kb = r && Array.isArray(r.killsByMisses) ? r.killsByMisses.map((x) => +x || 0) : [], kt = kb.reduce((a, c) => a + c, 0);
      if (kt) det.push(["Kills without a miss", `${kb[0]} of ${kt}`, "", ""]);
      if (r && +r.shots > 0) det.push(["Shots hit", `${r.hits} of ${r.shots}`, "", ""]);
      if (det.length) { const d = L("vc-e2-p vc-e2-det", 4); det.slice(0, 4).forEach((x, i) => { const e = el("div", x[3]); e.style.setProperty("--i", String(i)); e.append(el("span", "", x[0]), el("em", "", x[2]), el("b", "", x[1])); d.append(e); }); P.append(d); }
      this.renderRun(m, P);
      // the raw counts, bottom left next to the actions
      const fk = m.kills.length ? m.kills[0].at : null, raw = [];
      if (r && +r.shots > 0) raw.push(["Shots", fmt(+r.shots)], ["Hits", fmt(+r.hits)]);
      if (fk != null) raw.push(["First kill", `${s1(fk)} s`]);
      if (m.kills.length > 1 && m.dur > 0) raw.push(["Kills a minute", (m.kills.length / m.dur * 60).toFixed(1)]);
      if (r && isN(r.damageTaken)) raw.push(["Damage taken", String(Math.round(+r.damageTaken))]);
      if (raw.length > 1) { const box = L("vc-e2-raw", 5); raw.forEach(([k, v], i) => { const e = el("div"); e.style.setProperty("--i", String(i)); e.append(el("b", "", v), el("span", "", k)); box.append(e); }); P.append(box); }
      // one clock for every number that counts up, and for the record's light
      if (this.count) cancelAnimationFrame(this.count.raf);
      const moving = m.first && !this.cur.classList.contains("vc-static"), S = m.record ? 2700 : 1900;
      let anim = null; this.stage = null;
      if (counts.length && moving && scV.animate) anim = scV.animate(null, { duration: 800, delay: S + 260, easing: "cubic-bezier(.2,.75,.25,1)", fill: "both" });
      this.count = { items: counts, anim, t0: performance.now(), raf: 0 };
      this.scoreEl = scN; if (m.record) this.forge(); else this.unforge();
      if (m.record && moving && anim) this.stage = this.makeDust(); else if (m.record) { this.forgeScore(); if (moving) this.flow(); }
      this.tick();
    },
    // NEW RECORD: the word becomes a piece of gold, lit by the stage. Drawn over the text (which stays for readers and as a fallback)
    forge(retry) {
      const u = this.ui, w = u && u.word; if (!w || !window.__vcMetal || !w.offsetWidth) return;
      const text = (w.dataset.w || "").toUpperCase(), cs = getComputedStyle(w), size = parseFloat(cs.fontSize), key = `${text} ${size} ${w.offsetWidth}`, font = `${cs.fontWeight} ${size}px ${cs.fontFamily}`;
      if (!retry && !D.fonts.check(font, text)) { D.fonts.load(font, text).then(() => { if (this.ui === u) this.forge(true); }, () => {}); return; }
      if (this.metal && this.metal.key === key) { if (!this.metal.m.canvas.isConnected) w.append(this.metal.m.canvas); return; }
      this.unforge(); if (this.cur) { const sh = window.__vcMetal.sheet(520, 120); if (sh) this.cur.style.setProperty("--sheet", `url(${sh})`); }
      let m = null; const fw = w.offsetWidth, fh = w.offsetHeight, X = 70, T = 150, B = 320, w0 = fw + X * 2; // room for the gold that runs below
      try {
        m = window.__vcMetal.word({ w: w0, h: fh + T + B, top: T - 20, bottom: T + fh + 20, scale: Math.min(1.6, 1700 / w0), size: size / 250,
          draw: (x) => { x.font = new String(font); if ("letterSpacing" in x && cs.letterSpacing !== "normal") x.letterSpacing = cs.letterSpacing; const f = x.measureText(text), A = f.fontBoundingBoxAscent, Z = f.fontBoundingBoxDescent; x.fillText(text, X, T + (fh - A - Z) / 2 + A); } });
      } catch (e) { m = null; }
      if (!m || !m.draw(.2, 5, 32, 0)) return;
      m.canvas.className = "vc-eog-metal"; m.canvas.setAttribute("aria-hidden", "true"); m.canvas.style.margin = `${-T}px ${-X}px ${-B}px`;
      w.append(m.canvas); w.classList.add("is-metal"); this.metal = { key, m };
    },
    // the score in the same gold, laid over its text once the stage is calm (casting the figures takes a moment)
    forgeScore() {
      const n = this.scoreEl, M = this.metal; if (!n || !M || M.num || M.noNum || !n.isConnected) return; M.noNum = true;
      const cs = getComputedStyle(n), px = parseFloat(cs.fontSize), font = `${cs.fontWeight} ${px}px ${cs.fontFamily}`; let num = null;
      try { num = window.__vcMetal.number({ font, px }); } catch (e) { num = null; }
      if (!num || !num.can(n.textContent)) { num?.free(); return; }
      const x = D.createElement("canvas").getContext("2d"); x.font = new String(font); const f = x.measureText("0"), base = (n.offsetHeight - f.fontBoundingBoxAscent - f.fontBoundingBoxDescent) / 2 + f.fontBoundingBoxAscent;
      num.canvas.className = "vc-e2-metal"; num.canvas.setAttribute("aria-hidden", "true"); num.canvas.style.margin = `${(n.offsetTop + base - num.base).toFixed(1)}px 0 0 ${n.offsetLeft - num.pad}px`; n.parentNode.append(num.canvas); n.parentNode.classList.add("is-metal"); M.num = num;
      this.score();
    },
    score() { const M = this.metal; if (!M || !M.num || !this.scoreEl) return; M.num.set(this.scoreEl.textContent); },
    // after the entrance the metal keeps flowing, slowly, 30 times a second, for as long as the screen is looked at
    flow() {
      const M = this.metal; if (!M || M.raf) return; let last = 0; const t0 = performance.now() - (M.t || 0) * 1000;
      const step = (now) => {
        if (this.metal !== M) return; M.raf = requestAnimationFrame(step); if (now - last < 32 || D.hidden) return; last = now;
        const t = (performance.now() - t0) / 1000, l = .2 + .16 * Math.sin((t - (M.at || 0)) * .5);
        if (!M.m.draw(l, t, 32, 26)) { cancelAnimationFrame(M.raf); return; } if (M.num) M.num.draw(l, t, 15, 14);
      };
      M.at = M.t || 0; M.raf = requestAnimationFrame(step);
    },
    unforge() { const M = this.metal; if (!M) return; cancelAnimationFrame(M.raf); M.m.canvas.remove(); M.m.free(); if (M.num) { M.num.canvas.parentNode?.classList.remove("is-metal"); M.num.canvas.remove(); M.num.free(); } this.metal = null; if (this.ui) this.ui.word.classList.remove("is-metal"); },
    // gold dust in the light. Closed form over the intro's clock, so skip / stepping just works
    makeDust() {
      const out = []; let seed = 11; const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
      for (let i = 0; i < 150; i++) { const near = rnd() < .14; out.push({ x: 90 + rnd() * 780, y: 60 + rnd() * 400, vx: (rnd() - .5) * 46, vy: -(10 + rnd() * 44) * (near ? 1.8 : 1), s: near ? 5 + rnd() * 9 : .8 + rnd() * 1.9, a: near ? .13 : .35 + rnd() * .65, d: rnd() * 900, l: 900 + rnd() * 1300, f: 3 + rnd() * 9, p: rnd() * 6 }); }
      const dot = D.createElement("canvas"); dot.width = dot.height = 32; const g = dot.getContext("2d"), r = g.createRadialGradient(16, 16, 0, 16, 16, 16);
      r.addColorStop(0, "#fff6e2"); r.addColorStop(.3, "rgba(255,206,136,.8)"); r.addColorStop(1, "rgba(214,140,60,0)"); g.fillStyle = r; g.fillRect(0, 0, 32, 32);
      return { out, dot };
    },
    drawStage() {
      const an = this.count && this.count.anim, st = this.stage; if (!st || !an) return;
      const over = an.playState === "finished", t = over ? 1e5 : an.currentTime || 0, M = this.metal && this.metal.m, cv = this.ui && this.ui.burst;
      // the light crosses the word once out of the dark, and glides back while the word travels to its place
      const E = (q) => (q < 0 ? 0 : q > 1 ? 1 : q * q * (3 - 2 * q));
      if (M) { // the gold starts to run the moment the word opens, the light crosses it once
        const s = over ? 5 : t / 1000, a = (t - 1420) / 900, small = E((t - 2580) / 560); this.metal.t = s;
        M.draw(a < 0 ? -.3 : a < 1 ? a * 1.35 - .1 : 1.25 - 1.05 * E((t - 2600) / 1100), s, t < 1100 ? 0 : 230 * E((t - 1100) / 700) * (1 - small) + 32 * small, t < 1100 ? 0 : t < 1750 ? 900 : 26 + 420 * (1 - E((t - 1750) / 900)));
        if (t > 2350) this.forgeScore();
        const num = this.metal.num; if (num) { this.score(); num.draw(1.25 - 1.05 * E((t - 3000) / 1100), s, 15 * E((t - 3200) / 900), 26); }
      }
      if (cv) {
        const g = cv.getContext("2d"); g.clearRect(0, 0, 960, 540);
        const out = 1 - E((t - 2700) / 600);
        if (t > 1300 && out > 0) { g.globalCompositeOperation = "lighter"; for (const p of st.out) {
          const q = t - 1300 - p.d; if (q <= 0 || q >= p.l) continue;
          const k = q / 1000, a = Math.sin(q / p.l * Math.PI) * p.a * (.65 + .35 * Math.sin(k * p.f + p.p)) * out, z = p.s * 2;
          g.globalAlpha = Math.max(0, a); g.drawImage(st.dot, p.x + p.vx * k - z, p.y + p.vy * k - z, z * 2, z * 2);
        } }
      }
      if (over || t > 4100) { if (M) { M.draw(.2, this.metal.t, 32, 26); this.score(); this.metal.num?.draw(.2, this.metal.t, 15, 24); this.flow(); } this.stage = null; }
    },
    // ---------- the run on its own clock, along the bottom: kills as diamonds, the waits between them as the line
    renderRun(m, P) {
      const L = this.layer, r = m.run || {};
      const XW = 1728, n = m.kills.length;
      const head = (t, sub) => { const h = el("div", "vc-eog-run-h"); h.append(el("b", "", t)); if (sub) h.append(el("span", "", sub)); return h; };
      if (m.tracking && isN(r.coverage)) {
        // tracking: how much of the time the crosshair was on the target, and how steady the hand was
        const box = L("vc-eog-run is-track", 5);
        const on = m.dur != null ? +r.coverage / 100 * m.dur : null;
        const bar = (k, v, sub, cls) => { const d = el("div", "vc-eog-tk " + cls); const b = el("b"); b.append(el("span", "", String(Math.round(v))), el("small", "", "%")); const t = el("div", "vc-eog-tk-t"); const f = el("i"); f.style.width = `${Math.max(0, Math.min(100, v)).toFixed(1)}%`; t.append(f); d.append(el("span", "vc-eog-tk-k", k), b, t, el("span", "vc-eog-tk-s", sub)); box.append(d); };
        bar("On target", +r.coverage, on != null ? `${s1(on)} s of ${s1(m.dur)} s with the crosshair on the target` : "of the run with the crosshair on the target", "is-on");
        if (isN(r.smoothness)) bar("Steady", +r.smoothness, "of your mouse movement was smooth, the rest was correction", "is-st");
        P.append(box); return;
      }
      if (!n && !m.hasKt) return;
      const box = L("vc-eog-run", 5);
      const hsN = m.kills.filter((k) => k.hs).length;
      box.append(head("Your run", n ? `${n}${m.total ? ` of ${m.total}` : ""} bots down, ${hsN} by headshot${m.gapMid != null ? `. Usual wait between kills: ${secs(m.gapMid)} s` : ""}` : `${m.killed} of ${m.total} bots down`));
      if (n) { const leg = el("div", "vc-eog-run-leg"); for (const [c, t] of [["is-hs", "Headshot"], ["", "Body kill"], ["is-left", "Bot left"]]) { if (c === "is-hs" ? !hsN : c === "" ? hsN === n : !(m.total > n)) continue; const s = el("span"); s.append(el("i", "vc-eog-k " + c), document.createTextNode(t)); leg.append(s); } box.append(leg); }
      const tl = el("div", "vc-eog-tl"); box.append(tl); P.append(box);
      const leftN = m.total != null ? Math.max(0, m.total - Math.max(n, m.killed || 0)) : 0;
      const endMark = (px, t) => { const e = el("span", "vc-eog-end is-" + m.outcome); e.append(el("b", "", { win: "Cleared", died: "Killed", time: "Time up", done: "End" }[m.outcome]), el("span", "", `${s1(t)} s`)); e.style.left = `${px}px`; tl.append(e); };
      if (!n) { // no per-kill times: one mark per bot
        const c = Math.min(m.total, 60); for (let i = 0; i < c; i++) { const k = el("i", "vc-eog-k" + (i < m.killed ? "" : " is-left")); k.style.left = `${12 + i * Math.min(44, 1500 / c)}px`; tl.append(k); } if (m.dur != null) endMark(40 + c * Math.min(44, 1500 / c), m.dur); return;
      }
      const end = Math.max(m.dur || 0, m.kills[n - 1].at) || 1;
      const plot = XW - 190 - (leftN ? Math.min(leftN, 8) * 26 + 24 : 0), x = (t) => 10 + t / end * plot;
      // where the "slowest" / "fastest" labels sit (120 px wide): a plain label never runs into them
      const isSlow = (i) => i === m.slow && m.gaps[i] > m.gapMid * 1.35, at = (i) => (i < 0 ? 10 : x(m.kills[i].at)), cx = (i) => (at(i - 1) + at(i)) / 2;
      const tags = m.kills.map((_, i) => i).filter((i) => i === m.fast || isSlow(i)).map(cx);
      m.kills.forEach((k, i) => {
        const a = at(i - 1), b = at(i), w = b - a, slow = isSlow(i), fast = !slow && i === m.fast;
        const sg = el("i", "vc-eog-seg" + (slow ? " is-slow" : fast ? " is-fast" : "")); sg.style.left = `${a.toFixed(1)}px`; sg.style.width = `${w.toFixed(1)}px`; sg.style.setProperty("--i", String(i)); tl.append(sg);
        const kk = el("i", "vc-eog-k" + (k.hs ? " is-hs" : "")); kk.style.left = `${b.toFixed(1)}px`; kk.style.setProperty("--i", String(i)); kk.title = `Kill ${i + 1} at ${s1(k.at)} s, ${k.hs ? "headshot" : "body"}, after ${secs(m.gaps[i])} s`; tl.append(kk);
        if (slow || fast) { const t = el("span", "vc-eog-seg-tag " + (slow ? "is-slow" : "is-fast")); t.append(el("b", "", `${secs(m.gaps[i])} s`), document.createTextNode(slow ? " slowest" : " fastest")); t.style.left = `${cx(i).toFixed(1)}px`; tl.append(t); }
        else if (w > 56 && tags.every((q) => Math.abs(q - cx(i)) > 88)) { const t = el("span", "vc-eog-seg-t", `${secs(m.gaps[i])} s`); t.style.left = `${cx(i).toFixed(1)}px`; tl.append(t); }
        if (!i || w > 26) { const no = el("span", "vc-eog-k-n", String(i + 1)); no.style.left = `${b.toFixed(1)}px`; tl.append(no); }
      });
      const lastX = x(m.kills[n - 1].at), ex = x(end);
      const tail = el("i", "vc-eog-seg is-tail"); tail.style.left = `${lastX}px`; tail.style.width = `${Math.max(0, ex - lastX)}px`; tail.style.setProperty("--i", String(n)); tl.append(tail);
      endMark(ex, end);
      for (let i = 0; i < Math.min(leftN, 8); i++) { const k = el("i", "vc-eog-k is-left"); k.style.left = `${ex + 142 + i * 26}px`; tl.append(k); }
      if (leftN) { const t = el("span", "vc-eog-left", `${leftN} left`); t.style.left = `${ex + 130}px`; tl.append(t); }
    },
    unmount() {
      this.mo?.disconnect(); this.mo = null; cancelAnimationFrame(this.raf); this.raf = 0;
      if (this.count) cancelAnimationFrame(this.count.raf); this.count = null;
      this.stopAuto();
      if (this.onResize) window.removeEventListener("resize", this.onResize); this.onResize = null;
      if (this.onKey) { window.removeEventListener("keydown", this.onKey, true); window.removeEventListener("keydown", this.onKey); } this.onKey = null;
      if (this.cur && this.onDown) { this.cur.removeEventListener("pointerdown", this.onDown, true); this.cur.removeEventListener("click", this.onClick, true); } this.onDown = this.onClick = null; this.swallow = false;
      this.unforge(); for (const n of this.own) n.remove(); this.own = []; this.ui = null; this.comps = null; this.stage = null;
      if (this.cur) { this.cur.classList.remove("vc-eog", "vc-eog-open", "vc-eog-skipped", "vc-eog-tabbed"); delete this.cur.dataset.vcTab; }
      this.cur = null; this.tab = "summary";
    },
  };

  // ------------------------------------------------------------------ match-load cover
  // WorkshopLoading (.al-wkload, teleported to body) gets VALORANT's map-load banner on top: full-bleed map art under
  // letterbox bars, the giant map word on a light band with diamond line art, the mode label, the drill title, a LOADING
  // mark, the minimap and a FIND-MATCH-style progress bar. Data is mirrored from the game's node (rAF-batched observer
  // on it, only while it exists). The game's own Back/exit buttons stay clickable: the cover forwards to them.
  const load = {
    cur: null, mo: null, raf: 0, ui: null,
    mount(sec) {
      this.cur = sec;
      const c = el("div", "vc-load"); c.setAttribute("role", "presentation");
      const art = el("div", "vc-load-art"); art.append(el("img"));
      const shade = el("i", "vc-load-shade");
      const top = el("div", "vc-load-top");
      const kick = el("div", "vc-load-kick"); kick.append(el("b", "", "01"), el("span", "", "//"), el("span", "", "Match loading"), el("i"), el("span", "vc-load-kind", ""));
      top.append(kick, el("div", "vc-load-map"), el("h1", "vc-load-title"), el("div", "vc-load-sub"));
      const mini = el("div", "vc-load-mini"); mini.append(el("div", "vc-load-mini-box"), el("div", "vc-load-mini-k"));
      const slots = el("div", "vc-load-slots");
      for (let i = 0; i < 5; i++) {
        const s = el("div", "vc-load-slot" + (i === 2 ? " is-you" : "")); s.style.setProperty("--i", String(Math.abs(i - 2)));
        if (i === 2) { const a = el("div", "vc-load-agent"); a.append(el("img")); s.append(a, el("span", "vc-load-hex", "YOU"), el("b", "vc-load-slot-n", "You")); }
        else { s.append(el("i", "vc-load-plus"), el("b", "vc-load-slot-n", i < 2 ? `Target 0${i + 1}` : `Target 0${i}`)); }
        slots.append(s);
      }
      const bar = el("div", "vc-load-bar");
      const lab = el("div", "vc-load-label"); lab.append(el("b", "vc-load-stage"), el("span", "vc-load-stagesub"));
      const pctEl = el("div", "vc-load-pct"); pctEl.append(el("b"), el("small", "", "%"));
      const track = el("div", "vc-load-track"); track.append(el("i"));
      const steps = el("div", "vc-load-steps");
      bar.append(lab, pctEl, track, steps);
      const back = el("button", "vc-load-back"); back.type = "button"; back.append(el("i", "vc-chev"), el("span"));
      back.addEventListener("click", () => { const b = sec.querySelector(".al-wkload-back"); if (b) b.click(); });
      const fail = el("div", "vc-load-fail"); fail.append(el("p"));
      const edge = el("div", "vc-load-edge"); edge.append(el("span", "", "openVaim"), el("i"), el("span", "", "Local only"), el("i"), el("span", "", "Track · flick · switch"));
      // VALORANT's map-load banner: the map word on a light band across the middle, diamond line art around it, the mode
      // label right of the word, letterbox bars, a LOADING mark (the old agent-card row is gone; progress stays at the bottom)
      const bn = el("div", "vc-load-bn"); bn.setAttribute("aria-hidden", "true");
      const sv = D.createElementNS("http://www.w3.org/2000/svg", "svg"); sv.setAttribute("viewBox", "0 0 1000 600"); sv.setAttribute("class", "vc-load-bn-art");
      for (const [d, c] of [["M500 0L830 300L500 600L170 300Z", "is-a"], ["M420 70L670 300L420 530L170 300Z", "is-b"], ["M580 70L830 300L580 530L330 300Z", "is-b"], ["M500 150L660 300L500 450L340 300Z", "is-c"]]) { const pa = D.createElementNS("http://www.w3.org/2000/svg", "path"); pa.setAttribute("d", d); pa.setAttribute("class", c); sv.append(pa); }
      for (const [cx, cy] of [[500, 0], [500, 600], [170, 300], [830, 300]]) { const ci = D.createElementNS("http://www.w3.org/2000/svg", "rect"); ci.setAttribute("x", cx - 5); ci.setAttribute("y", cy - 5); ci.setAttribute("width", 10); ci.setAttribute("height", 10); ci.setAttribute("transform", `rotate(45 ${cx} ${cy})`); sv.append(ci); }
      const bw = el("div", "vc-load-bn-w"); const mode = el("span", "vc-load-bn-mode"); mode.append(el("i"), el("b"));
      bw.append(el("h1", "vc-load-bn-map"));
      bn.append(el("i", "vc-load-bn-band"), sv, bw, mode, el("p", "vc-load-bn-title"), el("p", "vc-load-bn-sub"));
      const ld = el("div", "vc-load-ld"); ld.append(el("i"), el("span", "", "Loading"));
      c.append(art, shade, el("i", "vc-load-lb is-t"), el("i", "vc-load-lb is-b"), bn, ld, el("i", "vc-load-grid"), el("span", "vc-load-ghost"), el("i", "vc-load-plane"), el("i", "vc-load-ruler is-t"), el("i", "vc-load-ruler is-b"), el("i", "vc-load-ruler-v"), el("i", "vc-load-circ"), el("i", "vc-load-stripes"), el("i", "vc-load-shard-l"), el("i", "vc-load-shard-r"), top, mini, slots, bar, fail, back, edge);
      D.body.append(c);
      this.ui = c;
      this.sync(true);
      this.mo = new MutationObserver(() => { if (!this.raf) this.raf = requestAnimationFrame(() => { this.raf = 0; this.sync(false); }); });
      this.mo.observe(sec, { subtree: true, childList: true, characterData: true, attributes: true, attributeFilter: ["class", "style", "src"] });
      if (!motionOff()) requestAnimationFrame(() => c.classList.add("vc-in"));
      else c.classList.add("vc-in", "vc-static");
    },
    sync(first) {
      const sec = this.cur, c = this.ui; if (!sec || !c) return;
      const q = (s) => c.querySelector(s);
      const setImg = (img, src) => { if (src && img.getAttribute("src") !== src) img.setAttribute("src", src); };
      const art = sec.querySelector(".al-wkload-art img")?.getAttribute("src");
      setImg(q(".vc-load-art img"), art); if (art) this.lastArt = art;
      const ag = sec.querySelector(".al-wkload-agent img")?.getAttribute("src"); setImg(q(".vc-load-agent img"), ag); if (ag) this.lastAgent = ag;
      const map = txt(sec, ".al-wkload-plan-top b"), title = txt(sec, ".al-wkload-head h1");
      if (map) this.lastMap = map;
      q(".vc-load-map").textContent = map || "Training";
      q(".vc-load-ghost").textContent = map || "Training";
      q(".vc-load-title").textContent = niceTitle(title);
      const bmap = map || "Training"; if (q(".vc-load-bn-map").textContent !== bmap) q(".vc-load-bn-map").textContent = bmap;
      q(".vc-load-bn-title").textContent = niceTitle(title);
      q(".vc-load-bn-sub").textContent = txt(sec, ".al-wkload-meta");
      if (txt(sec, ".al-wkload-meta")) lastDrill = { title, map, about: txt(sec, ".al-wkload-meta") };
      q(".vc-load-bn-mode b").textContent = txt(sec, ".al-wkload-kicker") || "Workshop";
      q(".vc-load-sub").textContent = txt(sec, ".al-wkload-meta");
      q(".vc-load-kind").textContent = txt(sec, ".al-wkload-kicker") || "Workshop";
      q(".vc-load-stage").textContent = txt(sec, ".al-wkload-stage");
      q(".vc-load-stagesub").textContent = txt(sec, ".al-wkload-sub");
      const pv = txt(sec, ".al-wkload-pct span"); q(".vc-load-pct b").textContent = pv || "—";
      const fill = sec.querySelector(".al-wkload-track > i"); const p = fill ? parseFloat(fill.style.width) || 0 : 0;
      q(".vc-load-track > i").style.transform = `scaleX(${Math.max(0, Math.min(1, p / 100))})`;
      c.classList.toggle("is-unknown", !!sec.querySelector(".al-wkload-track.is-unknown") || !/\d/.test(pv));
      // slots light up with progress: 4 targets at 20/40/60/80 %, yours last
      const TH = [20, 60, null, 80, 40];
      c.querySelectorAll(".vc-load-slot").forEach((s, i) => { if (TH[i] != null) s.classList.toggle("is-lit", p >= TH[i]); });
      c.classList.toggle("is-ready", p >= 99);
      const ticks = [...sec.querySelectorAll(".al-wkload-ticks > span")];
      const steps = q(".vc-load-steps");
      if (steps.childElementCount !== ticks.length) { steps.textContent = ""; ticks.forEach(() => steps.append(el("span"))); }
      ticks.forEach((t, i) => { const s = steps.children[i]; s.textContent = t.textContent.trim(); s.className = t.className; });
      // minimap: clone the game's plan box (img + pins) when it changes; cheap, a few nodes
      const box = sec.querySelector(".al-wkload-plan-box"), mini = q(".vc-load-mini");
      mini.hidden = !box;
      if (box) {
        const sig = box.querySelectorAll(".al-wkload-pin.on").length + "/" + box.childElementCount;
        if (mini.dataset.sig !== sig) { mini.dataset.sig = sig; const mb = q(".vc-load-mini-box"); mb.textContent = ""; mb.append(box.cloneNode(true)); }
        q(".vc-load-mini-k").textContent = txt(sec, ".al-wkload-plan-foot");
      }
      const failed = sec.classList.contains("is-failed");
      c.classList.toggle("is-failed", failed);
      q(".vc-load-fail p").textContent = failed ? txt(sec, ".al-wkload-failed p") : "";
      const b = sec.querySelector(".al-wkload-back");
      const back = q(".vc-load-back"); back.hidden = !b; if (b) back.querySelector("span").textContent = b.textContent.trim();
      c.dataset.phase = ([...sec.classList].find((x) => x.startsWith("is-") && x !== "is-failed") || "").slice(3);
      if (first) c.style.setProperty("--vc-load-map-len", String(Math.max(4, (map || "Training").length)));
    },
    unmount() {
      this.mo?.disconnect(); this.mo = null; cancelAnimationFrame(this.raf); this.raf = 0;
      const c = this.ui; this.ui = null; this.cur = null;
      if (!c) return;
      if (motionOff()) { c.remove(); return; }
      c.classList.add("vc-out");
      setTimeout(() => c.remove(), 260);
    },
  };

  // ------------------------------------------------------------------ wiring
  const screens = [
    [buy, ".al-buy"],
    [pause, ".al-pause-layer"],
    [result, ".al-result-overlay"],
    [load, "body > .al-wkload"],
  ];
  let raf = 0;
  const watched = new WeakSet();
  const watch = (n) => { if (n && !watched.has(n)) { watched.add(n); mo.observe(n, { childList: true }); } };
  const scan = () => {
    raf = 0;
    watch(D.querySelector(".al-trainer-shell"));
    watch(D.querySelector(".al-stage-wrap"));
    for (const [m, sel] of screens) {
      if (m.cur && (!m.cur.isConnected || !m.cur.matches(sel))) { try { m.unmount(); } catch (e) { console.warn("[vc-round]", e); } }
      if (!m.cur) { const n = D.querySelector(sel); if (n && !n.__vcRound) { n.__vcRound = true; try { m.mount(n); } catch (e) { console.warn("[vc-round]", e); } } }
    }
  };
  const mo = new MutationObserver(() => { const lite = !pause.cur && D.querySelector(".al-pause-lite"); if (lite && !lite.__vcRound) return scan(); if (!raf) raf = requestAnimationFrame(scan); });
  mo.observe(D.body, { childList: true });
  scan();
  window.__vcRound = { scan, buy, pause, result, load };
})();

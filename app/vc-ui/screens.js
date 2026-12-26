/* vc-ui screens:
   Settings decor + choreography, the Training history board (replaces globalThis.__aimHistoryBoard's render),
   range fills, Target Workshop / dialog decor. One rAF-batched MutationObserver; nothing runs during a round. */
(() => {
  if (window.__vcScreens) return;
  const doc = document, root = doc.documentElement;
  const busy = () => doc.body?.classList.contains("al-training-active") || !!doc.pointerLockElement;
  const motionOff = () => window.__vcChoreo?.motionOff?.(doc) ?? root.getAttribute("data-vc-motion") === "off";
  const esc = (s) => String(s ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
  const h = (html) => { const t = doc.createElement("template"); t.innerHTML = html.trim(); return t.content.firstElementChild; };
  /** Replays a one-shot class (removes, reflows, adds) and drops it after `ms`. */
  const replay = (el, cls, ms) => {
    if (!el || motionOff()) return;
    el.classList.remove(cls); void el.offsetWidth; el.classList.add(cls);
    clearTimeout(el[`__vcs_${cls}`]); el[`__vcs_${cls}`] = setTimeout(() => el.classList.remove(cls), ms);
  };

  /* ------------------------------------------------------------------ range fills */
  const fill = (r) => {
    const min = +r.min || 0, max = r.max === "" ? 100 : +r.max, v = +r.value;
    r.style.setProperty("--vcs-v", `${max > min ? ((v - min) / (max - min)) * 100 : 0}%`);
  };
  doc.addEventListener("input", (e) => { const t = e.target; if (t instanceof HTMLInputElement && t.type === "range") fill(t); }, true);
  const fillAll = (scope) => { for (const r of scope.querySelectorAll('input[type="range"]')) fill(r); };

  /* ------------------------------------------------------------------ shared static backdrop
     One layer per screen root, behind its content: navy vignettes, fine grid, a big outline word, coral and indigo
     shard planes, circuit traces with dot terminals and ruler ticks on the edges. Static (only the one-shot intro). */
  const bgHtml = (word, mod = "") => `<div class="vcs-bg ${mod}" aria-hidden="true" data-word="${esc(word)}">
      <i class="vcs-bg-grid"></i><i class="vcs-bg-glow"></i>
      <span class="vcs-bg-word">${esc(word)}</span>
      <i class="vcs-bg-shard s1"></i><i class="vcs-bg-shard s2"></i><i class="vcs-bg-shard s3"></i><i class="vcs-bg-shard s4"></i>
      <i class="vc-trace vc-trace-l vcs-bg-tr t1"></i><i class="vc-trace vc-trace-j vcs-bg-tr t2"></i><i class="vc-trace vc-trace-h vc-bar vcs-bg-tr t3"></i>
      <i class="vcs-bg-rule rl"></i><i class="vcs-bg-rule rr"></i><i class="vcs-bg-rule rb"></i>
      <i class="vcs-bg-stripes"></i>
      <span class="vcs-bg-tag tl">VAIM // ${esc(word)}</span><span class="vcs-bg-tag br">LOCAL · SAVED ON THIS PC</span>
    </div>`;
  function backdrop(host, word, mod = "") {
    if (!host) return null;
    let bg = host.querySelector(":scope > .vcs-bg");
    if (bg && bg.dataset.word === word) return bg;
    bg?.remove();
    bg = h(bgHtml(word, mod));
    host.appendChild(bg);
    return bg;
  }
  /** textContent only when it changed: a write is a mutation and the observer would run again. */
  const setText = (el, t) => { if (el && el.textContent !== t) el.textContent = t; };
  // icons v1: the one set (vc-ui/icons.js); <use> markup works whichever script runs first
  const VCI = (n, c = "") => `<svg class="vci vci-${n}${c ? " " + c : ""}" viewBox="0 0 24 24" aria-hidden="true" focusable="false"><use href="#vci-${n}"/></svg>`;
  const KEY = (k, t) => `<span class="vcs-key"><kbd class="vc-kbd">${k}</kbd><span>${t}</span></span>`;

  /* ------------------------------------------------------------------ settings */
  const pad2 = (n) => String(n).padStart(2, "0"), plural = (n, one, many = one + "s") => `${n} ${n === 1 ? one : many}`;
  const ST_EDGE = { general: "Mouse · scope · minimap", controls: "Binds · buttons · wheel", crosshair: "Primary · scoped · codes", video: "Display · smoothness · engine", audio: "Master · hit · kill", range: "Gun · flashes · outlines", language: "Interface · text" };
  let stView = null, stTab = "", stLast = "";
  function settings() {
    const v = doc.querySelector(".hall-center.st-view");
    if (!v) { stView = null; return; }
    const head = v.querySelector(":scope > .st-head");
    const tabEl = v.querySelector(".st-tab.is-active");
    const tab = tabEl?.getAttribute("data-tab") || "";
    const tabName = tabEl?.textContent.trim() || "Settings";
    backdrop(v, "Settings", "is-settings");
    if (head && !head.querySelector(":scope > .vcs-sh")) {
      head.appendChild(h(`<header class="vc-sh vcs-sh">
        <div class="vc-sh-edge"><b>06</b><span>Settings</span><i></i></div>
        <div class="vc-sh-row"><div class="vc-sh-main"><h1 class="vc-sh-title" data-ghost="Settings">Settings</h1><p class="vc-sh-kicker"></p></div>
          <div class="vc-sh-meta"><div class="vc-sh-keys"><kbd class="vc-kbd">Esc</kbd><span>Back</span></div></div></div></header>`));
    }
    const kick = head?.querySelector(".vcs-sh .vc-sh-kicker");
    const nHits = v.querySelectorAll(".st-main .st-hit").length;
    setText(kick, nHits ? `Search · ${plural(nHits, "result")}` : `${tabName} · ${ST_EDGE[tab] || "Local settings"}`);
    const shell = window.aimDesktop, meta = head?.querySelector(".vcs-sh .vc-sh-meta");
    if (shell?.version && meta && !meta.querySelector(".vcs-build")) {
      const el = doc.createElement("span"); el.className = "vcs-build";
      el.textContent = ["Version " + shell.version, shell.build].filter(Boolean).join(" · ");
      meta.prepend(el);
    }
    const nTabs = head?.querySelector(".vcs-n-tabs");
    setText(nTabs, pad2(v.querySelectorAll(".st-tab").length));
    const nSet = head?.querySelector(".vcs-n-set");
    setText(nSet, pad2(v.querySelectorAll(".st-main .st-hit").length || [...v.querySelectorAll(".st-main :is(.hall-field, .al-number-field, .aim-lang-option):not(.hall-crosshair-flags *)")].filter((x) => x.getClientRects().length).length));
    setText(nSet?.nextElementSibling, v.querySelector(".st-main .st-hit") ? "Found" : "On this tab");
    rail(v);
    aside(v, tab, tabName);
    if (v !== stView) {
      stView = v; stTab = tab; fillAll(v);
      head?.querySelector(".vcs-sh")?.classList.add("vc-sh-in");
      replay(v, "vcs-enter", 1700); replay(v, "vcs-tab-in", 1200); return;
    }
    if (tab !== stTab) { stTab = tab; fillAll(v); } // the tab change transition is vc-ui/motion.js (.vcm-st-in, set at the click)
  }
  /** Right column on wide screens: what this tab is set to right now, the keys, and the save state. */
  const glanceOf = (f) => {
    let name = "", val = "";
    // a name's own text only (a "This PC only" badge inside the <b> is not part of it)
    const own = (b) => b && ([...b.childNodes].filter((n) => n.nodeType === 3).map((n) => n.textContent).join("").trim() || b.textContent);
    if (f.matches("label.hall-switch")) { name = own(f.querySelector(".hall-field-text > b, .hall-field-head > b")); val = f.querySelector("input")?.checked ? "On" : "Off"; }
    else if (f.matches(".al-number-field")) {
      name = (f.querySelector(":scope > label > span") ?? f.querySelector(":scope > label"))?.textContent;
      const n = f.querySelector('input[type="number"]'); val = n ? `${n.value}${f.querySelector(".al-number-unit, :scope > div > small")?.textContent.trim() || ""}` : "";
    } else {
      name = own(f.querySelector(".hall-field-text > b, .hall-field-head > b") ?? f.querySelector(".hall-field-head"));
      const on = f.querySelector(":is(.hall-segment, .hall-choice, .vc-seg) :is(.is-active, [aria-pressed=true], [aria-checked=true])");
      val = on?.textContent || f.querySelector("select")?.selectedOptions?.[0]?.textContent || f.querySelector(".kb-key, kbd")?.textContent || "";
    }
    return { name: (name || "").trim(), val: (val || "").trim() };
  };
  const ST_TIP = {
    general: ["Match the game", "Type your VALORANT sensitivity here or in the top bar: both are the same setting."],
    controls: ["Your keys", "Binds work like the game's. Change one, then try it in any drill."],
    crosshair: ["Bring your own", "Paste a VALORANT crosshair code into B, then Import and apply."],
    video: ["Smooth first", "Steady frame times matter more for aim than extra detail."],
    audio: ["Next shot", "Sound changes apply from your next shot. No restart needed."],
    range: ["Read the target", "Outlines and flashes work like the game's, so habits carry over."],
    language: ["One reload", "The screen reloads once to apply a new language."],
  };
  function tip(v, tab) {
    let t = v.querySelector(":scope > .vcs-st-tip");
    if (!t) { t = h(`<aside class="vcs-st-tip"><span class="vcs-tip-k"><i></i>Tip <b></b></span><h5></h5><p></p></aside>`); v.appendChild(t); }
    const [a, b] = ST_TIP[tab] ?? ["Saved for you", "Every change is stored on this PC and used from your next run."];
    setText(t.querySelector("b"), `// ${pad2(Object.keys(ST_TIP).indexOf(tab) + 1)}`);
    setText(t.querySelector("h5"), a); setText(t.querySelector("p"), b);
  }
  function aside(v, tab, tabName) {
    tip(v, tab);
    let a = v.querySelector(":scope > .vcs-st-aside");
    if (!a) {
      a = h(`<aside class="vcs-st-aside" aria-label="This tab at a glance">
        <section class="vcs-as-card"><i class="vcs-as-corner" aria-hidden="true"></i>
          <span class="vcs-as-edge"><b>00</b><span class="vcs-as-tab"></span><i></i></span>
          <h4 class="vcs-as-title">At a glance</h4>
          <dl class="vcs-as-list"></dl>
          <p class="vcs-as-more"></p></section>
        <section class="vcs-as-keys"><span class="vcs-as-cap">Keys</span>${KEY("Esc", "Back one screen")}${KEY("Tab", "Next setting")}${KEY(`${VCI("caret-u")}${VCI("caret-d")}`, "Step a number")}${KEY("Space", "Flip a switch")}</section>
        <section class="vcs-as-save"><i class="vc-dot"></i><span><b>Saved on this PC</b><small class="vcs-as-when">No changes this session</small></span></section>
      </aside>`);
      v.appendChild(a);
      v.addEventListener("change", () => { stLast = new Date().toTimeString().slice(0, 5); schedule(); }, true);
      v.addEventListener("click", (e) => { if (e.target.closest?.(".st-list button")) schedule(); }, true);
    }
    const main = v.querySelector(":scope > .st-main");
    if (main && a.style.getPropertyValue("--vcs-top") !== `${main.offsetTop}px`) a.style.setProperty("--vcs-top", `${main.offsetTop}px`);
    const idx = [...v.querySelectorAll(".st-tab")].findIndex((t) => t.classList.contains("is-active"));
    setText(a.querySelector(".vcs-as-edge > b"), pad2(idx + 1));
    setText(a.querySelector(".vcs-as-tab"), v.querySelector(".st-main .st-hit") ? "Search" : tabName);
    const lang = v.querySelector(".aim-lang-panel");
    const hits = v.querySelectorAll(".st-main .st-hit").length;
    const fields = hits
      ? [{ name: "Found", val: String(hits) }, ...[...v.querySelectorAll(".st-tab")].map((t) => ({ name: t.querySelector("span")?.textContent ?? "", val: t.querySelector(".st-tab-count")?.textContent.trim() || "0" }))]
      : lang?.getClientRects().length
      ? [{ name: "Interface", val: lang.querySelector(".aim-lang-option.is-active b")?.textContent || "" },
         { name: "Languages", val: String(lang.querySelectorAll(".aim-lang-option").length) },
         { name: "Applies", val: "After a reload" }, { name: "Saved", val: "On this PC" }]
      : [...v.querySelectorAll(".st-main .st-list :is(label.hall-switch, .al-number-field, .hall-field):not(.hall-crosshair-flags *, .hall-crosshair-mod *, .st-hit *)")]
        .filter((f) => f.getClientRects().length).map(glanceOf).filter((x) => x.name && x.val && x.val.length < 22);
    const seen = new Set(), rows = fields.filter((x) => !seen.has(x.name) && seen.add(x.name));
    const shown = rows.slice(0, 9);
    const sig = `${tab}|${shown.map((x) => x.name + x.val).join("|")}`;
    if (a.dataset.sig !== sig) {
      a.dataset.sig = sig;
      a.querySelector(".vcs-as-list").innerHTML = shown.length
        ? shown.map((x, i) => `<div style="--i:${i}"><dt><b>${pad2(i + 1)}</b>${esc(x.name)}</dt><dd class="${x.val === "On" ? "is-on" : x.val === "Off" ? "is-off" : ""}">${esc(x.val)}</dd></div>`).join("")
        : `<div class="is-empty"><dt>Choose an option on the left</dt><dd>—</dd></div>`;
      setText(a.querySelector(".vcs-as-more"), rows.length > shown.length ? `+ ${rows.length - shown.length} more on this tab` : `${plural(rows.length, "setting")} shown`);
    }
    setText(a.querySelector(".vcs-as-when"), stLast ? `Last change ${stLast}` : "No changes this session");
  }
  /** Section index rail left of the settings column: one entry per section header, click scrolls to it. */
  const ST_SECS = ".st-list > h3.hall-dialog-section, .st-list .hall-crosshair-line > h3.hall-dialog-section, .st-list .au-head";
  function rail(v) {
    const main = v.querySelector(":scope > .st-main");
    const secs = main ? [...main.querySelectorAll(ST_SECS)].filter((x) => x.getClientRects().length) : [];
    const names = secs.map((h) => (h.matches(".au-head") ? h.querySelector("b")?.textContent ?? "" : h.firstChild?.nodeType === 3 ? h.firstChild.textContent : h.textContent).trim()).filter(Boolean);
    let nav = v.querySelector(":scope > .vcs-st-rail");
    const sig = names.join("|");
    if (names.length < 2) { nav?.remove(); return; }
    if (nav && nav.dataset.sig === sig) return;
    if (!nav) {
      nav = doc.createElement("nav"); nav.className = "vcs-st-rail"; nav.setAttribute("aria-label", "Sections");
      nav.addEventListener("click", (e) => {
        const b = e.target.closest("button[data-i]"); if (!b) return;
        const h = v.querySelectorAll(`:scope > .st-main :is(${ST_SECS})`)[+b.dataset.i];
        h?.scrollIntoView({ block: "start", behavior: motionOff() ? "auto" : "smooth" });
      });
      v.appendChild(nav);
    }
    nav.dataset.sig = sig;
    nav.innerHTML = `<span class="vc-label">Sections</span>${names.map((n, i) => `<button type="button" data-i="${i}" style="--i:${i}"><b>${pad2(i + 1)}</b><span>${esc(n)}</span></button>`).join("")}`;
    if (main && !main.__vcsRail) {
      main.__vcsRail = true; let q = 0;
      main.addEventListener("scroll", () => { if (!q) q = requestAnimationFrame(() => { q = 0; railActive(v, main); }); }, { passive: true });
    }
    railActive(v, main);
  }
  function railActive(v, main) {
    const nav = v.querySelector(":scope > .vcs-st-rail"); if (!nav || !main) return;
    const top = main.getBoundingClientRect().top + 80;
    let idx = 0;
    main.querySelectorAll(ST_SECS).forEach((h, i) => { if (h.getBoundingClientRect().top <= top) idx = i; });
    nav.querySelectorAll("button").forEach((b, i) => b.classList.toggle("is-on", i === idx));
  }

  /* ------------------------------------------------------------------ Target Workshop: entry when the tab is shown
     (target-workshop.js mounts once and re-renders with innerHTML; the choreography runs when the list becomes visible) */
  // r9 motion: target-workshop.js re-renders the page several times in its first ~250 ms (innerHTML), and the header used to
  // show at rest first and then vanish when the entry started. Now the page stays hidden (motion.css: .tw-root:not(.vcs-seen))
  // until the renders go quiet for 60 ms (at most 350 ms), then enters once, in order: header, filter bar, cards.
  let twShown = false, twHold = 0, twT0 = 0;
  function targetWorkshop() {
    const root = doc.querySelector(".tw-root"), page = root?.querySelector(".tw-page");
    const shown = !!page && page.getClientRects().length > 0;
    if (!shown) { if (twShown) root?.classList.remove("vcs-seen"); twShown = false; clearTimeout(twHold); return; }
    if (!twShown) { twShown = true; twT0 = performance.now(); if (motionOff()) { root.classList.add("vcs-seen"); return; } }
    if (root.classList.contains("vcs-seen")) return;
    clearTimeout(twHold);
    twHold = setTimeout(() => twRelease(root), Math.max(0, Math.min(60, 350 - (performance.now() - twT0))));
  }
  function twRelease(root) {
    if (!twShown || !root.isConnected) return;
    root.classList.add("vcs-seen");
    if (busy()) return;
    replay(root, "vcs-entering", 1900);
    root.querySelector(".tw-sh")?.classList.add("vc-sh-in");
  }

  /* ------------------------------------------------------------------ observer */
  let queued = 0;
  const run = () => {
    queued = 0;
    if (busy()) return;
    try { settings(); } catch (e) { console.error("vc screens settings:", e); }
    try { targetWorkshop(); } catch (e) { console.error("vc screens workshop:", e); }
    try { window.__vcScreensHooks?.forEach((f) => f()); } catch (e) { console.error("vc screens:", e); }
  };
  const schedule = () => { if (!queued) queued = requestAnimationFrame(run); };
  new MutationObserver(schedule).observe(doc.body || root, { childList: true, subtree: true});
  doc.addEventListener("click", (e) => { if (e.target.closest?.(".hall-tab, .tw-back")) setTimeout(schedule, 60); }, true);
  schedule();
  window.__vcScreens = { schedule, bgHtml };
})();

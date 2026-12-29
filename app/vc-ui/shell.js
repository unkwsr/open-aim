/* vc-ui shell: the top bar's one-shot lobby-load entry, and HUD corners on the screen headers' meta. Plays once per page, when the startup screen lifts
   (startup-screen.js fires "aim-startup-done"; with no startup screen it plays as soon as the bar is there). The look is
   all in vc-ui/shell.css; this only adds and removes .vc-nav-in. Never during a round, never with motion off. */
(() => {
  if (window.__vcShell) return;
  window.__vcShell = true;
  const html = document.documentElement;
  // coach-switch-v1: the AI coach is one switch in Settings > General, off by default. On downloads it, starts it and
  // connects Claude and ChatGPT (app/coach-link.js); this shows where that is. html[data-vc-ai] is "on" / "off".
  // "Show Coach" under it, only there while the AI coach is on, also puts Coach into the top bar: html[data-vc-coach]
  // ("on" / "off") plus a window event "vc-coach-change"; Coach's own page adapter reads the same two.
  // A game built without the AI coach shows no trace of it.
  const COACH_KEY = "vc-show-coach";
  const link = window.__aimDesktop?.coach;
  let ai = { available: false, on: false, phase: "off", done: 0, total: 0, size: 0, message: "" };
  const T = (s) => window.__aimLang?.t?.(s) ?? s;
  const coachSaved = () => { try { return localStorage.getItem(COACH_KEY) === "1"; } catch { return false; } };
  const ours = () => ai.goal !== "replays"; // else what happens now is for the Replays screen
  const switching = (mine = ours()) => mine && ["downloading", "starting"].includes(ai.phase);
  function paintCoach() {
    const v = ai.on && coachSaved() ? "on" : "off";
    html.dataset.vcAi = ai.on ? "on" : "off";
    if (html.dataset.vcCoach !== v) { html.dataset.vcCoach = v; dispatchEvent(new CustomEvent("vc-coach-change", { detail: { on: v === "on" } })); }
    coachRows(); noteCoach();
  }
  function setCoach(on) { try { localStorage.setItem(COACH_KEY, on ? "1" : "0"); } catch {} paintCoach(); }
  function setAi(state) { if (state && typeof state === "object") { ai = state; paintCoach(); dispatchEvent(new CustomEvent("vc-ai-change", { detail: ai })); } }
  html.dataset.vcAi = html.dataset.vcCoach = "off";
  addEventListener("storage", (e) => { if (e.key === COACH_KEY) paintCoach(); });
  window.__vcCoach = { on: () => html.dataset.vcCoach === "on", set: (on) => setCoach(!!on), state: () => ai, turn: (on) => link?.turn(!!on).then(setAi).catch(() => {}),
    replays: (on) => link?.replays(!!on).then(setAi).catch(() => {}) };
  link?.onState?.(setAi);
  link?.state?.().then(setAi).catch(() => {});

  const mb = (n) => Math.round(n / 1e6);
  function replaysText() {
    if (!ours()) {
      if (ai.phase === "downloading") return `${T("Downloading")} ${ai.total ? Math.floor(ai.done / ai.total * 100) : 0}%`;
      if (ai.phase === "starting") return T("Starting…");
      if (ai.phase === "stopping") return T("Switching off…");
      if (ai.phase === "error") return T(ai.message);
    }
    return T("Watch your VALORANT matches in 3D.") + (ai.downloaded ? "" : ` ${T("Downloads once:")} ${mb(ai.size)} MB.`);
  }
  function aiText() {
    if (ours()) {
      if (ai.phase === "downloading") return `${T("Downloading")} ${ai.total ? Math.floor(ai.done / ai.total * 100) : 0}%`;
      if (ai.phase === "starting") return T("Starting and connecting…");
      if (ai.phase === "stopping") return T("Switching off…");
      if (ai.phase === "error" || ai.message) return T(ai.message);
    }
    if (ai.on) return T("On. Ask Claude or ChatGPT what to improve in your aim, and to build you a drill for it.");
    return T("Ask Claude or ChatGPT what to improve in your aim, and get a drill for it.") + (ai.downloaded ? "" : ` ${T("Downloads once:")} ${mb(ai.size)} MB.`);
  }
  /** One Off / On row in Settings > General > Interface (same look as the rows next to it, see vcDrillsMode). */
  function settingRow(after, id, title, onPick) {
    let row = after.parentElement.querySelector(`:scope > [data-setting="${id}"]`);
    if (row) return row;
    row = document.createElement("div");
    row.className = "hall-field hall-choice vc-coach-row"; row.dataset.setting = id;
    row.innerHTML = '<span class="hall-field-text"><b></b><small></small></span><div class="hall-choice-options" role="radiogroup"><button type="button" role="radio" data-v="0"></button><button type="button" role="radio" data-v="1"></button></div>';
    row.querySelector("b").textContent = T(title);
    const opts = row.querySelector(".hall-choice-options");
    opts.setAttribute("aria-label", T(title));
    opts.children[0].textContent = T("Off"); opts.children[1].textContent = T("On");
    opts.addEventListener("click", (e) => { const b = e.target.closest("button"); if (b) onPick(b.dataset.v === "1"); });
    for (const n of [row, ...row.querySelectorAll("*")]) for (const a of after.attributes) if (a.name.startsWith("data-v-")) n.setAttribute(a.name, "");
    after.after(row);
    return row;
  }
  function paintRow(row, on, text) {
    const small = row.querySelector("small");
    if (small.textContent !== text) small.textContent = text;
    for (const b of row.querySelectorAll("button")) { const pick = (b.dataset.v === "1") === on; if (b.getAttribute("aria-checked") !== String(pick)) { b.classList.toggle("is-active", pick); b.setAttribute("aria-checked", String(pick)); } }
  }
  function coachRows() {
    if (!ai.available) return;
    for (const anchor of document.querySelectorAll('[data-setting="textReadability"]')) {
      const main = settingRow(anchor, "vcAiCoach", "AI coach", (on) => window.__vcCoach.turn(on));
      main.querySelector("small").setAttribute("role", "status");
      paintRow(main, ai.on || switching(), aiText());
      paintRow(settingRow(anchor, "vcReplays", "Replays", (on) => window.__vcCoach.replays(on)), ai.replays || switching(!ours()), replaysText());
      if (ai.on) paintRow(settingRow(main, "vcShowCoach", "Show Coach", setCoach), coachSaved(), T("Adds Coach to the top bar. It looks at your VALORANT replays and your training, only on this PC"));
      else anchor.parentElement.querySelector(':scope > [data-setting="vcShowCoach"]')?.remove();
    }
  }
  const still = () => !!(window.__vcChoreo?.motionOff?.(document) || html.dataset.esUi === "performance");
  let played = false;
  function play() {
    if (played) return;
    const nav = document.querySelector(".hall-topnav");
    if (!nav || document.querySelector(".es-startup:not(.su-cover):not(.is-done)")) return;
    played = true;
    if (still() || document.body.classList.contains("al-training-active") || document.pointerLockElement) return;
    nav.classList.add("vc-nav-in"); html.classList.add("vc-nav-entry");
    setTimeout(() => { nav.classList.remove("vc-nav-in"); html.classList.remove("vc-nav-entry"); }, 2100); // the dock's own entry ends at 2.0 s
  }
  addEventListener("aim-startup-done", play);
  // Motion v1: every screen header's right-side meta is a focal panel with HUD corner markers (vc-theme .vc-hud draws
  // them in once, when the class lands). One cheap query per batched page change.
  function hud() {
    for (const m of document.querySelectorAll(".vc-sh-meta:not(.vc-hud)")) m.classList.add("vc-hud");
    if (document.body.classList.contains("al-training-active")) return;
    tabIcons();
    coachEntry();
    coachRows();
  }
  // Coach entry until Coach has started (its adapter isn't in the page before that, so nothing else shows it).
  // Coach's own .vc-coach-btn takes the slot as soon as it mounts: shell.css hides this one next to it.
  function coachEntry() {
    const host = document.querySelector(".hall-topnav>.hall-topnav-right");
    if (!ai.available || !host || host.querySelector(":scope>.vc-coach-off")) return;
    const b = document.createElement("button");
    b.type = "button"; b.className = "vc-coach-off"; b.setAttribute("aria-expanded", "false");
    b.innerHTML = '<svg viewBox="0 0 16 16" aria-hidden="true"><path fill="currentColor" d="M7.3.5v7L4.5 15.5H0v-2.2ZM8.7.5 16 13.3v2.2h-4.5L8.7 7.5Z"/></svg><b>Coach</b><i class="vc-coach-off-dot"></i><em role="status"></em>';
    const set = (on) => { b.classList.toggle("is-open", on); b.setAttribute("aria-expanded", String(on)); };
    b.addEventListener("click", (e) => { e.stopPropagation(); set(!b.classList.contains("is-open")); });
    b.addEventListener("blur", () => set(false));
    host.prepend(b); noteCoach();
  }
  function noteCoach() {
    const note = document.querySelector(".vc-coach-off em"), text = T(ai.phase === "error" ? ai.message : "Coach is starting. It opens here in a moment.");
    if (note && note.textContent !== text) note.textContent = text;
  }
  // The game's stepper leaves the old number in the box after one was typed (the setting itself is right): show the saved one.
  document.addEventListener("click", (e) => {
    const step = e.target.closest?.(".hall-topnav .hall-sens-stepper button");
    const box = step?.closest(".hall-sens")?.querySelector(".hall-sens-value");
    if (box) setTimeout(() => { let v = ""; try { v = localStorage.getItem("al-sensitivity-v1") || ""; } catch {} if (+v > 0 && +box.value !== +v) box.value = v; }, 90);
  });
  // Icons v1: each top tab carries its icon on the index row (vc-ui/icons.js). Appended, absolutely placed: no reflow.
  // Matched by the tab's own action or label (Vue may reuse tab nodes as other scripts add tabs), refreshed when it changes.
  const TAB_IC = [[/tab-ball|target/i, "target"], [/tab-pw|community/i, "workshop"], [/history/i, "history"], [/collection/i, "collection"], [/setting/i, "settings"], [/training/i, "training"]];
  function tabIcons() {
    if (!window.__vcIcon) return;
    const tabs = document.querySelectorAll(".hall-topnav .hall-tab");
    for (const [i, t] of tabs.entries()) {
      const key = (t.dataset.action || "") + " " + t.textContent;
      const name = TAB_IC.find(([re]) => re.test(key))?.[1] || (tabs.length === 6 ? TAB_IC.at(i - 1)?.[1] : "");
      const cur = t.querySelector(":scope > .vc-tab-ic");
      if (cur && cur.dataset.ic === name) continue;
      cur?.remove();
      if (!name) continue;
      const ic = window.__vcIcon(name, "vc-tab-ic"); ic.dataset.ic = name; t.append(ic);
    }
  }
  // The bar may arrive after the startup screen is already gone: check on page changes until it has played once.
  if (window.__aimWatchPage) {
    let queued = false;
    window.__aimWatchPage(() => {
      if (queued) return;
      queued = true;
      requestAnimationFrame(() => { queued = false; hud(); if (!played) play(); });
    }, { childList: true, subtree: true });
  }
  hud();
  play();
})();

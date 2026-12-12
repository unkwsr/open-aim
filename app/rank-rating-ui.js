// rank-rating-ui-v1 (12 Dec 2026): the RR panel on the round results screen of the Aim Rush maps.
// main.js keeps your RR (<userData>/rank-rating.json) and ranks the round; this script runs after a round,
// shows the subrank and its bar (a number only from Immortal up), counts the RR up or down with a tick per
// point, and plays the major increase / decrease sound plus the rank-up ceremony when the subrank changes.
// The first 3 Aim Rush rounds are placements: the panel shows which one, then your starting rank.
(() => {
  if (window.__aimRR) return;
  window.__aimRR = true;

  const API = "/api/local/rank-rating";
  const ASSET = "/aim-ui/promo/";
  const CODES = new Set(["a17a005000000110", "a17a005000000120", "a17a008000000120"]); // Aim Rush Layout 1 / 2 / Fast
  const SEEN_KEY = "aim-rr-seen-v1";
  const TICK_MS = 42; // time per RR point while the number counts

  const style = document.createElement("style");
  style.id = "es-rr-style";
  style.textContent = `
/* Look: the user's two pictures (rruilow.png / rruihigh.png). Centered tier icon, wide rank name under it,
   then RANK RATING with the bar (up to Ascendant) or a big number (Immortal and up). */
.es-rr { --rr: #6ae2b0; --rr-bg: #1c7244; position: relative; margin: 0 0 16px; padding: 16px 20px 20px;
  background: radial-gradient(120% 150% at 50% 0%, rgba(23,31,41,.97), rgba(8,11,16,.98) 72%);
  border: 1px solid rgba(255,255,255,.09);
  font-family: "Tungsten", "Barlow Condensed", "Arial Narrow", Arial, sans-serif; }
.es-rr::before, .es-rr::after { content: ""; position: absolute; left: 50%; width: 9px; height: 9px;
  transform: translateX(-50%) rotate(45deg); background: #0a0e13; border: 1px solid rgba(255,255,255,.2); }
.es-rr::before { top: -5px; } .es-rr::after { bottom: -5px; }
.es-rr-head { display: flex; align-items: center; gap: 14px; font: 700 10px/1 "Arial Narrow", Arial, sans-serif;
  letter-spacing: .34em; text-transform: uppercase; color: #ccd6df; opacity: .88; }
.es-rr-head::before, .es-rr-head::after { content: ""; flex: 1; height: 1px; }
.es-rr-head::before { background: linear-gradient(90deg, transparent, rgba(255,255,255,.24)); }
.es-rr-head::after { background: linear-gradient(90deg, rgba(255,255,255,.24), transparent); }
.es-rr-row { display: flex; flex-direction: column; align-items: center; margin-top: 14px; }
.es-rr-icon { width: 92px; height: 92px; object-fit: contain;
  filter: drop-shadow(0 0 16px color-mix(in srgb, var(--rr) 45%, transparent)); }
.es-rr-body { display: flex; flex-direction: column; align-items: center; width: 100%; min-width: 0; }
.es-rr-name { margin-top: 10px; font: 800 40px/.95 "Arial Narrow", Arial, sans-serif; font-stretch: 75%;
  letter-spacing: .05em; text-transform: uppercase; color: var(--rr); text-align: center;
  text-shadow: 0 2px 22px color-mix(in srgb, var(--rr) 38%, transparent); }
.es-rr-bar { position: relative; width: 100%; height: 5px; margin-top: 18px; background: rgba(255,255,255,.13); overflow: hidden; }
.es-rr-bar i { position: absolute; inset: 0 auto 0 0; width: 0; background: var(--rr); box-shadow: 0 0 10px color-mix(in srgb, var(--rr) 60%, transparent); }
.es-rr-meta { display: flex; justify-content: space-between; align-items: baseline; gap: 12px; width: 100%; margin-top: 9px;
  font: 700 10.5px/1 "Arial Narrow", Arial, sans-serif; letter-spacing: .2em; text-transform: uppercase; color: #a9b5c0; }
.es-rr-num { color: #eef4f9; letter-spacing: .12em; }
.es-rr-delta { margin-top: 12px; font: 800 22px/1 "Arial Narrow", Arial, sans-serif; letter-spacing: .02em; color: #6ae2b0; white-space: nowrap; }
.es-rr-delta.is-neg { color: #ff6b77; }
.es-rr-delta small { font-size: 13px; letter-spacing: .1em; margin-left: 3px; }
.es-rr.is-high .es-rr-bar { display: none; }
.es-rr.is-high .es-rr-meta { justify-content: center; gap: 10px; margin-top: 18px; }
.es-rr.is-high .es-rr-num { display: none; }
.es-rr.is-high .es-rr-delta { margin: 0; font-size: 14px; }
.es-rr.is-unranked .es-rr-meta, .es-rr.is-unranked .es-rr-big { display: none; }
.es-rr.is-unranked .es-rr-name { color: #b6c0ca; text-shadow: none; }
.es-rr-big { display: none; margin-top: 10px; font: 800 38px/1 "Arial Narrow", Arial, sans-serif; color: #f4f8fb; }
.es-rr.is-high .es-rr-big { display: block; }
.es-rr-tag { display: inline-block; margin-left: 10px; padding: 3px 8px 2px; background: var(--rr); color: #08110c;
  font: 800 10px/1 "Arial Narrow", Arial, sans-serif; letter-spacing: .14em; text-transform: uppercase; vertical-align: 8px; }
.es-rr-prep { margin: 14px 0 2px; color: #cfd8e0; font: 700 12px/1.4 Arial, sans-serif; letter-spacing: .06em; text-align: center; }
.es-rr-prep b { color: var(--rr); }
.es-rr-pips { display: inline-flex; gap: 5px; margin-left: 8px; vertical-align: 1px; }
.es-rr-pips i { width: 18px; height: 4px; background: rgba(255,255,255,.2); }
.es-rr-pips i.on { background: var(--rr); }
.es-rr-chip { display: inline-flex; align-items: center; gap: 7px; height: 28px; padding: 0 10px 0 5px; border: 1px solid #303642;
  background: #12161e; color: #dfe6ee; font: 700 11px/1 "Arial Narrow", Arial, sans-serif; letter-spacing: .1em; text-transform: uppercase;
  white-space: nowrap; }
.es-rr-chip img { width: 22px; height: 22px; object-fit: contain; }
.es-rr-chip small { color: #96a0ab; font-size: 10px; letter-spacing: .08em; }
.es-rr-chip .es-rr-chip-b { color: #fff; font-weight: 800; }
.es-rr-float { position: fixed; left: 50%; bottom: 42px; transform: translateX(-50%); z-index: 99990; width: 520px; max-width: 92vw;
  padding: 10px; background: #12161e; border: 1px solid #2a313b;
  animation: es-rr-in .3s ease-out both; box-shadow: 0 18px 50px rgba(0,0,0,.6); }
.es-rr-float .es-rr { margin: 0; }
@keyframes es-rr-in { from { opacity: 0; transform: translate(-50%, 14px); } to { opacity: 1; transform: translate(-50%, 0); } }
`;
  document.head.append(style);

  // ---- Ticks: a bright blip for a point gained, a duller one for a point lost (Web Audio, no delay). ----
  let ctx = null, tickUp = null, tickDown = null, loading = null;
  function audio() {
    if (!ctx) { try { ctx = new (window.AudioContext || window.webkitAudioContext)(); } catch { return null; } }
    if (ctx.state === "suspended") ctx.resume().catch(() => {});
    return ctx;
  }
  function loadTicks() {
    if (loading) return loading;
    loading = Promise.all([
      fetch(`${ASSET}rr-tick-up.wav`).then((r) => r.arrayBuffer()).then((b) => audio()?.decodeAudioData(b)).catch(() => null),
      fetch(`${ASSET}rr-tick-down.wav`).then((r) => r.arrayBuffer()).then((b) => audio()?.decodeAudioData(b)).catch(() => null),
    ]).then(([up, down]) => { tickUp = up; tickDown = down; });
    return loading;
  }
  function tick(up, pitch = 1) {
    const c = audio();
    const buf = up ? tickUp : tickDown;
    if (!c || !buf) return;
    const src = c.createBufferSource();
    const gain = c.createGain();
    src.buffer = buf;
    src.playbackRate.value = Math.max(0.5, Math.min(2, pitch));
    gain.gain.value = 0.22;
    src.connect(gain).connect(c.destination);
    src.start();
  }
  const major = (up) => {
    try { const a = new Audio(`${ASSET}${up ? "rr-up" : "rr-down"}.wav`); a.volume = 0.75; a.play().catch(() => {}); } catch {}
  };

  // ---- Runs: the game saves every finished round in al-workshop-runs-v1. ----
  const isRush = (run) => !!run && (CODES.has(String(run.shareCode || "").toLowerCase()) || /aimrush/.test(String(run.sceneHash || "")));
  const keyOf = (run) => `${run.shareCode || ""}|${run.createdAt || 0}|${run.score || 0}`;
  function seen() {
    try { const list = JSON.parse(localStorage.getItem(SEEN_KEY) || "[]"); return Array.isArray(list) ? list : []; } catch { return []; }
  }
  function remember(key) {
    const list = seen();
    if (list.includes(key)) return;
    list.push(key);
    try { localStorage.setItem(SEEN_KEY, JSON.stringify(list.slice(-60))); } catch {}
  }
  // The game keeps the runs in memory (window.__aimWorkshopRuns) and copies them to localStorage.
  function allRuns() {
    try {
      const live = window.__aimWorkshopRuns && window.__aimWorkshopRuns.runs;
      const list = Array.isArray(live) ? live : live && live.value;
      if (Array.isArray(list)) return list;
    } catch {}
    try { const all = JSON.parse(localStorage.getItem("al-workshop-runs-v1") || "[]"); return Array.isArray(all) ? all : []; } catch { return []; }
  }
  function runs() {
    return allRuns().filter((r) => r && !r.deletedAt && isRush(r));
  }
  function latestRun() {
    const all = runs().sort((a, b) => (b.createdAt || 0) - (a.createdAt || 0));
    return all[0] || null;
  }
  // Earlier runs on the same card, newest first: what this round is compared with.
  function historyFor(run) {
    return runs().filter((r) => r !== run && r.shareCode === run.shareCode && (r.createdAt || 0) <= (run.createdAt || 0))
      .sort((a, b) => (b.createdAt || 0) - (a.createdAt || 0)).slice(0, 10);
  }

  const fmt = (n) => (n > 0 ? `+${n}` : String(n));

  // ---- The panel (no rank yet = a placement game: UNRANKED, with the placement count) ----
  const UNRANKED = { id: "unranked", name: "UNRANKED", division: "", icon: 0, color: "#8b909a", bg: "#2a2f36", width: 0, rr: 0, total: 0 };
  function panel(rank, opts = {}) {
    const unranked = !rank;
    const r = rank || UNRANKED;
    const root = document.createElement("div");
    root.className = "es-rr" + (unranked ? " is-unranked" : r.radiant || r.division === "IMMORTAL" ? " is-high" : "");
    root.style.setProperty("--rr", r.color || "#6ae2b0");
    root.style.setProperty("--rr-bg", r.bg || "#1c7244");

    const head = document.createElement("div");
    head.className = "es-rr-head";
    head.textContent = opts.head || "COMPETITIVE RANK";

    const row = document.createElement("div");
    row.className = "es-rr-row";
    const icon = document.createElement("img");
    icon.className = "es-rr-icon";
    icon.src = `${ASSET}tiers/TX_CompetitiveTier_Large_${r.icon}.png`;
    icon.alt = "";
    icon.draggable = false;

    const body = document.createElement("div");
    body.className = "es-rr-body";
    const name = document.createElement("div");
    name.className = "es-rr-name";
    name.textContent = r.name || "";
    if (opts.tag) { const t = document.createElement("span"); t.className = "es-rr-tag"; t.textContent = opts.tag; name.append(t); }
    const bar = document.createElement("div");
    bar.className = "es-rr-bar";
    const fill = document.createElement("i");
    bar.append(fill);
    const meta = document.createElement("div");
    meta.className = "es-rr-meta";
    const label = document.createElement("span");
    label.textContent = "RANK RATING";
    const num = document.createElement("span");
    num.className = "es-rr-num";
    meta.append(label, num);
    const big = document.createElement("div");
    big.className = "es-rr-big";
    body.append(name, opts.placement ? placementLine(opts.placement) : bar, meta, big);

    const delta = document.createElement("div");
    delta.className = "es-rr-delta";
    body.append(delta);

    row.append(icon, body);
    root.append(head, row);
    return { root, icon, name, fill, num, big, delta, meta, body };
  }

  function placementLine(p) {
    const line = document.createElement("div");
    line.className = "es-rr-prep";
    line.append(document.createTextNode("Placement game "));
    const b = document.createElement("b");
    b.textContent = `${p.done} / ${p.of}`;
    line.append(b);
    const pips = document.createElement("span");
    pips.className = "es-rr-pips";
    for (let i = 0; i < p.of; i++) { const i2 = document.createElement("i"); if (i < p.done) i2.className = "on"; pips.append(i2); }
    line.append(pips);
    return line;
  }

  function paint(ui, rank, rr) {
    if (!rank) return;
    ui.name.firstChild.textContent = rank.name;
    ui.icon.src = `${ASSET}tiers/TX_CompetitiveTier_Large_${rank.icon}.png`;
    ui.root.style.setProperty("--rr", rank.color || "#6ae2b0");
    // Immortal and Radiant have no bar: RANK RATING and the gain share one line, and the RR is a big
    // number under them (rruihigh.png). Below Immortal the bar carries the RR and the gain sits under it.
    const high = !!(rank.radiant || rank.division === "IMMORTAL");
    ui.root.classList.toggle("is-high", high);
    if (high) {
      if (ui.delta.parentNode !== ui.meta) ui.meta.append(ui.delta);
      ui.num.textContent = "";
      ui.big.textContent = String(Math.round(rr));
    } else {
      if (ui.delta.parentNode !== ui.body) ui.body.append(ui.delta);
      ui.fill.style.width = `${Math.max(0, Math.min(100, (rr / rank.width) * 100))}%`;
      ui.num.textContent = `${Math.round(rr)} / ${rank.width}`;
      ui.big.textContent = "";
    }
  }

  // Counts the RR one point at a time: a tick per point, and a sound when the subrank changes. A subrank up
  // plays the major increase sound; a subrank down plays the major decrease sound. A new rank (Gold -> Platinum)
  // plays the rank-up ceremony instead of the increase sound; a drop to a lower rank still plays the decrease.
  function count(ui, result) {
    const { before, after, delta } = result;
    const total = Math.abs(after.total - before.total);
    const step = Math.max(1, Math.ceil(total / 40)); // a big jump still finishes in about 1.6 s
    let shown = before.total;
    const up = after.total >= before.total;
    if (delta !== 0) { ui.delta.textContent = fmt(delta); ui.delta.innerHTML = `${fmt(delta)}<small>RR</small>`; if (delta < 0) ui.delta.classList.add("is-neg"); }
    else ui.delta.textContent = "";
    const start = Date.now();
    let majorAt = -1;
    loadTicks();

    const frame = () => {
      if (!ui.root.isConnected) return;
      const elapsed = Date.now() - start;
      const want = up ? Math.min(after.total, before.total + Math.round(elapsed / TICK_MS) * step) : Math.max(after.total, before.total - Math.round(elapsed / TICK_MS) * step);
      if (want !== shown) {
        // Compare the rank at the old and the new number, not one point past it: a big step can jump the whole
        // subrank, and one point past it would hide the change.
        const prevRank = rankAt(shown), nextRank = rankAt(want);
        if (prevRank !== nextRank && majorAt < 0) {
          majorAt = 1;
          const newRank = prevRank && nextRank && prevRank.division !== nextRank.division;
          // A new rank up: the ceremony is the sound, so stay quiet here. Everything else gets its sound now.
          if (!(newRank && want > shown)) major(want > shown);
        }
        tick(up, up ? 1 + 0.3 * (Math.abs(want - before.total) / Math.max(1, total)) : 1 - 0.25 * (Math.abs(want - before.total) / Math.max(1, total)));
        shown = want;
        paint(ui, rankAt(shown) || after, rrAt(shown));
      }
      if ((up && shown < after.total) || (!up && shown > after.total)) requestAnimationFrame(frame);
      else {
        paint(ui, after, after.rr);
        // The ceremony is only for a new rank (Diamond -> Ascendant), never for a subrank (Ascendant 1 -> 2).
        if (result.promoted && after && before && after.division !== before.division) ceremony(after);
      }
    };
    requestAnimationFrame(frame);
  }

  // Local copies of the ladder math for the count (the server sends the end state; the steps need the tiers).
  let LADDER = null;
  function ladder(tiers) { if (Array.isArray(tiers) && tiers.length) LADDER = tiers; return LADDER; }
  function rankAt(total) {
    if (!LADDER) return null;
    const n = Math.max(0, Math.round(total));
    const rad = LADDER[LADDER.length - 1];
    if (n >= rad.start) return rad;
    let pick = LADDER[0];
    for (const t of LADDER) if (t.width > 0 && n >= t.start) pick = t;
    return pick;
  }
  // Same numbers as the server: the Immortal band counts as one (0-100 Immortal 1, 100-200 Immortal 2,
  // 200-400 Immortal 3), Radiant from 400.
  function rrAt(total) {
    const rank = rankAt(total);
    if (!rank || !LADDER) return 0;
    const n = Math.max(0, Math.round(total));
    const rad = LADDER[LADDER.length - 1];
    if (n >= rad.start) return n - rad.start;
    if (rank.division === "IMMORTAL") {
      const imm = LADDER.find((t) => t.id === "immortal-1");
      return n - (imm ? imm.start : rank.start);
    }
    return n - rank.start;
  }
  function ceremony(rank) {
    const play = window.__aimRankPromo?.play;
    if (typeof play !== "function" || rank.radiant) return;
    try { play({ tier: rank.promo }); } catch {}
  }

  // ---- Asking the game (main process) for the update ----
  async function ask(path) {
    const res = await fetch(path, { cache: "no-store" });
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    return res.json();
  }

  const logLine = (text) => { try { fetch(`${API}?log=${encodeURIComponent(text)}`, { headers: { "X-Aim-Local": "1" }, cache: "no-store" }).catch(() => {}); } catch {} };

  async function award(run) {
    const body = {
      // killed / end / seconds: the rank needs to know if you died, how soon, and how many kills you had.
      run: { score: run.score, accuracy: run.accuracy, shareCode: run.shareCode, sceneHash: run.sceneHash, createdAt: run.createdAt, seconds: run.seconds, end: run.end, killed: run.killed, damage: run.damage, shots: run.shots },
      history: historyFor(run).map((r) => ({ score: r.score, accuracy: r.accuracy, killed: r.killed, seconds: r.seconds, end: r.end })),
    };
    // GET, not POST: the local server answers 404 to POST, so the award goes in the query string.
    const res = await fetch(`${API}?award=${encodeURIComponent(JSON.stringify(body))}`, { headers: { "X-Aim-Local": "1" }, cache: "no-store" });
    const text = await res.text();
    if (!res.ok) throw new Error(`HTTP ${res.status} ${text.slice(0, 160)}`);
    try { return JSON.parse(text); } catch { throw new Error(`bad answer ${text.slice(0, 160)}`); }
  }

  // ---- Results screen ----
  let busy = false;

  function show(modal, data) {
    ladder(data.tiers);
    for (const old of modal.querySelectorAll(".es-rr")) old.remove(); // show once, not twice, on a re-show
    const placing = !!(data.placement && !data.placement.finished);
    const rank = placing ? null : data.after || data.view?.rank || null;
    const ui = panel(rank, {
      placement: placing ? data.placement : null,
      tag: data.promoted ? "PROMOTED" : data.demoted ? "DEMOTED" : data.placement?.finished ? "PLACED" : "",
    });
    modal.insertBefore(ui.root, modal.firstChild);
    if (placing) ui.delta.textContent = "";
    else if (rank) { if (data.before && data.delta) count(ui, data); else paint(ui, rank, rank.rr); }
    return ui.root;
  }

  // ---- A finished Aim Rush round: the game fires "aim-local-result" with the run in detail.record ----
  async function handle(record, via = "event", quiet = false) {
    if (!isRush(record) || busy) return;
    const key = keyOf(record);
    if (seen().includes(key)) return;
    busy = true;
    try {
      logLine(`award start (${via}) ${key}`);
      let data;
      try { data = await award(record); } catch (err) { logLine(`award failed: ${err.message}`); throw err; }
      if (!data || data.error) throw new Error(data?.error || "no answer");
      logLine(`awarded ${(data.before || {}).name} ${(data.before || {}).rr} -> ${(data.after || {}).name} ${(data.after || {}).rr} delta=${data.delta} placement=${JSON.stringify(data.placement || null)}`);
      remember(key);
      if (data.before) console.log("Rank rating:", `${data.before.name} ${data.before.rr}`, "->", `${(data.after || {}).name} ${(data.after || {}).rr}`, `(${data.delta > 0 ? "+" : ""}${data.delta})`);
      chipView = data.view;
      paintChip(chipView);
      if (!quiet) { present(data).catch(() => {}); revealLater(data); }
    } catch (err) {
      console.warn("Rank rating:", err);
    } finally {
      busy = false;
    }
  }

  // The results screen opens a moment after the round: put the panel in it. If it never shows, float the panel.
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  async function present(data) {
    let modal = null;
    for (let i = 0; i < 60 && !modal; i++) {
      modal = document.querySelector(".al-result-modal");
      if (!modal) await sleep(100);
    }
    if (modal) {
      // The results screen fades in with Play again, Replay and so on: start the bar a second after it is up,
      // and put the panel in the screen as it is then (the game may have redrawn it while it faded in).
      await sleep(1000);
      const live = document.querySelector(".al-result-modal");
      if (live) { logLine("panel in results screen (after 1000 ms)"); return show(live, data); }
    }
    logLine("panel floated: no .al-result-modal in 4 s");
    for (const old of document.querySelectorAll(".es-rr-float")) old.remove();
    const box = document.createElement("div");
    box.className = "es-rr-float";
    document.body.append(box);
    const root = show(box, data);
    setTimeout(() => box.remove(), 9000);
    return root;
  }

  // You may be in another window when the round ends: the panel then runs unseen. Keep the result and show it
  // again, from the start, as soon as you are back in the game (first focus or click).
  const focused = () => document.visibilityState === "visible" && document.hasFocus();
  let pending = null;
  function revealLater(data) {
    pending = focused() ? null : data;
    if (!pending) return;
    const go = () => {
      if (!focused() || !pending) return;
      const d = pending; pending = null;
      removeEventListener("focus", go); removeEventListener("visibilitychange", go); removeEventListener("pointerdown", go);
      logLine("shown on return to the game");
      audio(); // the sounds were muted while the window was in the background
      present(d).catch(() => {});
    };
    addEventListener("focus", go); addEventListener("visibilitychange", go); addEventListener("pointerdown", go);
  }

  window.addEventListener("aim-local-result", (event) => {
    const r = event.detail?.record;
    logLine(`round ${r ? Object.keys(r).join(",") : "(no record)"} code=${r?.shareCode} hash=${r?.sceneHash} score=${r?.score} acc=${r?.accuracy} sec=${r?.seconds} created=${r?.createdAt} source=${event.detail?.source} eligible=${event.detail?.eligible} rush=${isRush(r)}`);
    handle(r);
  });
  logLine(`ui loaded (3 codes)`);
  // A round finished while the RR call was broken (or before the game saved it) still counts once: the newest
  // Aim Rush run that was never paid updates the chip at startup, with no panel.
  setTimeout(() => {
    const newest = runs().sort((a, b) => (b.createdAt || 0) - (a.createdAt || 0))[0];
    if (newest && !seen().includes(keyOf(newest))) { logLine(`catch up ${keyOf(newest)}`); handle(newest, "catchup", true); }
  }, 1500);
  // Safety net: a new Aim Rush run on disk while the results screen is open (a missed round event).
  let lastPoll = -1e9;
  function poll() {
    if (busy || performance.now() - lastPoll < 400) return;
    const modal = document.querySelector(".al-result-modal");
    if (!modal) return;
    lastPoll = performance.now();
    const run = latestRun();
    if (run && !seen().includes(keyOf(run))) { logLine(`poll found ${run.shareCode} score=${run.score}`); handle(run, "poll"); }
  }
  if (window.__aimWatchPage) window.__aimWatchPage(poll, { childList: true, subtree: true });
  else new MutationObserver(poll).observe(document.documentElement, { childList: true, subtree: true });
  // Every finished round also passes through the game's run list: watch that too, in case a round event is missed.
  function hookRuns() {
    const store = window.__aimWorkshopRuns;
    if (!store || typeof store.pushRun !== "function" || store.pushRun.__rr) return;
    const orig = store.pushRun;
    const wrapped = function (run) {
      try {
        logLine(`pushRun code=${run && run.shareCode} score=${run && run.score} keys=${run ? Object.keys(run).join(",") : ""}`);
        if (isRush(run)) handle(run, "pushRun");
      } catch {}
      return orig.apply(store, arguments);
    };
    wrapped.__rr = true;
    store.pushRun = wrapped;
    logLine("hooked the run list");
  }
  hookRuns();
  if (window.__aimWatchPage) window.__aimWatchPage(hookRuns, { childList: true, subtree: true });
  else new MutationObserver(hookRuns).observe(document.documentElement, { childList: true, subtree: true });
  setTimeout(() => {
    const newest = allRuns()[0];
    logLine(`store=${window.__aimWorkshopRuns ? "yes" : "no"} runs=${allRuns().length} rush=${runs().length} newest=${newest ? JSON.stringify(newest).slice(0, 700) : "none"}`);
  }, 3000);


  window.__aimRR = {
    async state() { try { return await ask(API); } catch { return null; } },
    ranking: runs().length,
  };

  // ---- Lobby: your rank and RR in the top bar ----
  let chip = null, chipView = null;
  function paintChip(view) {
    if (!chip) return;
    const rank = view && view.rank;
    chip.innerHTML = "";
    const img = document.createElement("img");
    img.alt = "";
    img.src = `${ASSET}tiers/TX_CompetitiveTier_Large_${rank ? rank.icon : 0}.png`;
    const name = document.createElement("span");
    const num = document.createElement("small");
    if (rank) {
      chip.style.setProperty("--c", rank.color || "#ff4655");
      name.textContent = rank.name;
      num.innerHTML = `<span class="es-rr-chip-b">${Math.round(rank.rr)}</span> RR`;
      chip.title = `Your Aim Rush rank: ${rank.name}, ${Math.round(rank.rr)} RR.`;
    } else {
      chip.style.setProperty("--c", "#8b909a");
      name.textContent = "UNRANKED";
      num.textContent = `${view ? view.placementsDone : 0} / ${view ? view.placements : 3} placements`;
      chip.title = "Play 3 Aim Rush rounds to get your rank.";
    }
    chip.append(img, name, num);
  }
  async function refreshChip() {
    const data = await ask(API).catch(() => null);
    if (!data) return;
    ladder(data.tiers);
    chipView = data.view;
    paintChip(chipView);
  }
  function mountChip() {
    if (!document.body || document.body.classList.contains("al-training-active")) return;
    const bar = document.querySelector(".es-bar");
    if (!bar) return;
    if (!bar.contains(chip)) {
      chip = document.createElement("div");
      chip.className = "es-rr-chip";
      paintChip(chipView);
      const anchor = bar.querySelector(".es-promo-test-wrap") || bar.querySelector(".es-account-slot");
      bar.insertBefore(chip, anchor || null);
      if (!chipView) refreshChip();
    }
  }
  if (window.__aimWatchPage) window.__aimWatchPage(mountChip, { childList: true, subtree: true });
  else new MutationObserver(mountChip).observe(document.documentElement, { childList: true, subtree: true });
  mountChip();
})();

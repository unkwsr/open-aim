// replays-home-v2 (vc-ui): Replays in the VALORANT Training main menu. A strip in the map picker (match-lobby.js) opens
// this screen: one match big (map, result, score, agent, duels, what went wrong in which round), and under it the wall:
// every match as a banner, sorted, filtered and searched, with a divider per day / map / agent. Click a banner to put it
// on stage; click it again, press Enter or its play mark to watch. The screen is generic: it draws what a replay source
// gives it and never reads replays itself. A source (such as vaim-coach's in-page adapter) plugs in through
// window.__aimReplays:
//   connect({ watch(id, mode: "mistakes"|"fatal"|"video"), import?(pick: "files"|"folder"), refresh?(), alive?() }) -> disconnect()
//   setMatches([{ matchId, map, mapImage?, mode?, playedAt?, score?, result?, agent?, rounds?, mistakes?, unreviewed?, status?,
//     duels?: { won, lost, traded }, firstBullets?: { shot, head }, clips?: [{ round (0-based), metric, line, outcome, reviewed }] }] | null)
//   setImportStatus({ state: "picking"|"importing"|"done"|"canceled"|"failed", added, duplicates, rejected, error })
//   setProgress({ total, ready, failed, jobs: [{ id, matchId, name, playedAt, stage, reason }] })  stage: "waiting" | "reading" |
//     "analysing" | "done" | "failed" | "needs_parser". Every replay being read, with the step it is really in.
// The reader is a download of its own (__aimDesktop.coach, app/coach-link.js; the AI coach uses the same one): until it is
// here the screen offers it. Import works at any time: it gets the reader when needed, and picked files wait for it.
// Watching first asks how (the mode chooser): every mistake, the three worst, or the whole match. The last choice is kept.
// Watching needs the match's map: one that is not on this PC is downloaded first (content-api.js).
// Every detail is optional: a filter, sort or number without data behind it does not show.
// Nothing runs while it is closed.
(() => {
  if (window.__aimReplays || (window.__aimDesktop && !window.__aimDesktop.coach)) return; // a game without Coach has no Replays
  const MAX = 500, INTRO_MS = 1900, CHUNK = 48, STAGGER_CAP = 40, STORE = "vc-replays-view";
  const SOURCE = "Coach"; // the name in the quiet state
  // VALORANT map names -> openVaim's map codenames (its art files are named by codename).
  const MAP_IDS = { abyss: "infinity", ascent: "ascent", bind: "duality", breeze: "foxtrot", corrode: "rook", fracture: "canyon", haven: "triad",
    icebox: "port", lotus: "jam", pearl: "pitt", split: "bonsai", summit: "plummet", sunset: "juliett", "the range": "range" };
  const BIG = new Set(["ascent", "bonsai", "duality", "jam", "juliett", "pitt", "plummet", "port", "rook", "triad", "canyon", "range"]);
  const KNOWN = new Set([...Object.values(MAP_IDS), ...BIG]);
  const RESULT = { win: "Victory", loss: "Defeat", draw: "Draw" };
  const STATUS = { ready: "Ready", analyzing: "Analyzing", waiting_for_parser: "Waiting for the replay parser", failed: "Analysis failed" };
  const MONTHS = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];

  // Mistake types in player words (the source's metric names).
  const TYPES = { xhair_yaw_err: "Crosshair placement", xhair_pitch_err: "Crosshair height", flick_err: "Missed flick", overshoot: "Overshoot", t_first_shot: "Slow first shot",
    t_first_dmg: "Slow first hit", moving_shot_share: "Shooting on the move", off_head_share: "Off head level", settle_ms: "Slow to settle" };
  const OUTCOME = { won: "won the duel", lost: "lost the duel", traded: "lost, but traded", disengaged: "nobody died" };
  // How a match is watched, in the order shown. The source gets the key.
  const MODES = [
    { k: "mistakes", name: "Every mistake", say: "Each one plays, then you replay it as a drill." },
    { k: "fatal", name: "3 most fatal", say: "Only the three that cost you most." },
    { k: "video", name: "Whole match", say: "Watch it all, mistakes marked on the timeline." },
  ];
  const DAY = 864e5, WEEKDAYS = ["Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"];

  // The steps of a replay on its way in, as the reader reports them.
  const STAGE = { reading: "Reading the replay", analysing: "Finding your duels", waiting: "Waiting", failed: "Could not be read", needs_parser: "Needs a reader update", done: "Ready" };
  const ENDED = new Set(["done", "failed", "needs_parser"]);
  const reader = window.__aimDesktop?.coach || null;
  // link: "" (not asked) | "off" (the AI coach is off) | "getting" (being downloaded) | "starting" | "slow" (it did not answer) | "missing" (this copy was built without it)
  let link = reader ? "" : "missing", linkTimer = 0, progress = null, hideDone = false;

  let source = null, rows = null, status = null, statusTimer = 0;
  let view = null, open = false, list = [], selId = "", introTimer = 0, lastHero = "", pop = "", popBtn = null;

  const el = (tag, cls, txt) => { const e = document.createElement(tag); if (cls) e.className = cls; if (txt !== undefined) e.textContent = txt; if (tag === "button") e.type = "button"; return e; };
  const icon = (n, c = "") => { const s = window.__vcIcon?.(n, c); if (s instanceof Element) return s; const i = el("i", `vcr-ico ${c}`); return i; };
  const safe = (fn) => { try { return fn(); } catch (e) { console.warn("replays:", e); return undefined; } };
  const still = () => !!(window.__vcChoreo?.motionOff?.(document) || document.documentElement.dataset.esUi === "performance");
  const inRound = () => !!document.pointerLockElement || document.body.classList.contains("al-training-active");
  const changed = () => dispatchEvent(new CustomEvent("aim-replays-changed"));
  const plural = (n, one, many = `${one}s`) => `${n} ${n === 1 ? one : many}`;

  // ---- data (every field re-checked: the source is another program) ----
  const text = (v, max) => (typeof v === "string" && v.trim() ? v.trim().slice(0, max) : null);
  const nat = (v) => (Number.isInteger(v) && v >= 0 ? v : 0);
  const https = (v) => { if (typeof v !== "string" || v.length > 512) return null; try { return new URL(v).protocol === "https:" ? v : null; } catch { return null; } };
  function codename(map) {
    if (typeof map !== "string") return null;
    const parts = map.trim().toLowerCase().split(/[\\/]/).filter(Boolean);
    const key = (parts[0] === "game" && parts[1] === "maps" ? parts[2] : parts.at(-1)) || "";
    return MAP_IDS[key] || (KNOWN.has(key) ? key : null);
  }
  function row(m, i) {
    if (!m || typeof m !== "object") return null;
    const id = text(m.matchId, 128);
    if (!id) return null;
    const map = text(m.map, 64), score = text(m.score, 16), pts = /^(\d{1,2})\D+(\d{1,2})$/.exec(score || "");
    const duels = m.duels && typeof m.duels === "object" ? { won: nat(m.duels.won), lost: nat(m.duels.lost) + nat(m.duels.traded), traded: nat(m.duels.traded) } : null;
    const shot = nat(m.firstBullets?.shot), clips = (Array.isArray(m.clips) ? m.clips.slice(0, 10) : []).map(clip).filter(Boolean);
    const r = {
      id, map, code: codename(map), img: https(m.mapImage), mode: text(m.mode, 64), at: Number.isFinite(m.playedAt) ? m.playedAt : null,
      score, pts: pts ? [+pts[1], +pts[2]] : null, result: RESULT[m.result] ? m.result : null, agent: text(m.agent, 64),
      rounds: Number.isInteger(m.rounds) && m.rounds >= 0 ? m.rounds : null, mistakes: nat(m.mistakes), fresh: nat(m.unreviewed),
      duels: duels && duels.won + duels.lost > 0 ? duels : null, head: shot ? Math.min(1, nat(m.firstBullets.head) / shot) : null, shot, clips,
      types: [...new Set(clips.map((c) => c.type).filter(Boolean))], status: STATUS[m.status] ? m.status : "ready", index: i, sig: "", t: 0,
    };
    r.hay = [r.map, r.agent, r.mode, r.score, r.result && RESULT[r.result], r.result && { win: "win", loss: "loss", draw: "tie" }[r.result], r.status === "ready" ? "" : STATUS[r.status],
      ...clips.map((c) => `${TYPES[c.type] || ""} ${c.what}`)].filter(Boolean).join(" ").toLowerCase();
    r.sig = JSON.stringify([m, when(r.at)]).slice(0, 4000);
    return r;
  }
  /** "R7 1:23 · crosshair 12° left of Jett's peek · lost" -> round, time and what happened. */
  function clip(c) {
    if (!c || typeof c !== "object" || !Number.isInteger(c.round) || c.round < 0) return null;
    const parts = (text(c.line, 160) || "").split(" · "), type = typeof c.metric === "string" && Object.hasOwn(TYPES, c.metric) ? c.metric : "";
    const what = parts.length >= 3 ? parts.slice(1, -1).join(" · ") : "";
    if (!what && !type) return null;
    return { round: c.round + 1, time: /\d+:\d{2}/.exec(parts[0])?.[0] || "", what: what || TYPES[type], type, outcome: OUTCOME[c.outcome] || "", done: c.reviewed === true };
  }
  /** Matches without a played time (still being analyzed) keep their place in the source's newest-first order. */
  function timed(all) {
    let t = Math.max(Date.now(), all.find((r) => r.at !== null)?.at ?? 0);
    for (const r of all) t = r.t = r.at ?? t;
    return all;
  }
  /** Art for a match, best first: the game's big cover, its small cover, the source's picture. */
  function art(r, big) {
    const out = [];
    if (r?.code) { if (big && BIG.has(r.code)) out.push(`/local/loading/maps/${r.code}.cover.webp`); out.push(`/aim-maps/${r.code}.cover.webp`); }
    if (r?.img) out.push(r.img);
    return out;
  }
  const agentArt = (name) => (name && /^[a-z/ -]{2,24}$/i.test(name) ? `/local/loading/agents/${name.toLowerCase().replace(/^kay\W?o$/, "kay-o").replace(/[^a-z-]/g, "")}.webp` : "");
  function when(at, now = Date.now()) {
    if (at === null) return "";
    const s = Math.max(0, (now - at) / 1000);
    if (s < 60) return "Just now";
    if (s < 3600) return `${Math.floor(s / 60)}m ago`;
    if (s < 86400) return `${Math.floor(s / 3600)}h ago`;
    const d = Math.floor(s / 86400);
    if (d === 1) return "Yesterday";
    if (d < 7) return `${d}d ago`;
    const t = new Date(at);
    return `${MONTHS[t.getMonth()]} ${t.getDate()}${t.getFullYear() === new Date(now).getFullYear() ? "" : `, ${t.getFullYear()}`}`;
  }
  const connected = () => !!source && safe(() => (source.alive ? source.alive() !== false : true)) === true;
  const clock = (at) => { const t = new Date(at); return `${String(t.getHours()).padStart(2, "0")}:${String(t.getMinutes()).padStart(2, "0")}`; };
  /** On a banner: "2h ago", "Tue 21:14", then the date. */
  const stamp = (at) => (at === null ? "New" : at >= midnight() ? when(at) : at >= midnight() - 6 * DAY ? `${WEEKDAYS[new Date(at).getDay()]} ${clock(at)}` : when(at));
  const midnight = (now = Date.now()) => new Date(now).setHours(0, 0, 0, 0);
  function record(rs) {
    const n = (k) => rs.reduce((c, r) => c + (r.result === k), 0), w = n("win"), l = n("loss"), d = n("draw");
    return w + l + d ? { w, l, d, text: `${w}–${l}${d ? `–${d}` : ""}`, pct: Math.round((w / (w + l + d)) * 100) } : null;
  }

  // ---- filters and sort ----
  // of(r) = the values a match has; names() orders and labels them; single = one choice at a time.
  const by = (label) => (a, b) => label(a).localeCompare(label(b));
  const order = (keys) => (a, b) => keys.indexOf(a) - keys.indexOf(b);
  const FACETS = [
    { k: "result", label: "Result", of: (r) => (r.result ? [r.result] : []), name: (v) => ({ win: "Wins", loss: "Losses", draw: "Draws" })[v] || v, sort: order(["win", "loss", "draw"]) },
    { k: "map", label: "Map", of: (r) => (r.map ? [r.map] : []), name: (v) => v, sort: by((v) => v), pics: true },
    { k: "agent", label: "Agent", of: (r) => (r.agent ? [r.agent] : []), name: (v) => v, sort: by((v) => v), pics: true },
    { k: "mode", label: "Mode", of: (r) => (r.mode ? [r.mode] : []), name: (v) => v, sort: by((v) => v) },
    { k: "when", label: "Date", single: true, name: (v) => ({ today: "Today", week: "Last 7 days", month: "Last 30 days" })[v] || v, sort: order(["today", "week", "month"]),
      of: (r) => (r.at === null ? [] : [r.at >= midnight() && "today", r.at >= midnight() - 6 * DAY && "week", r.at >= midnight() - 29 * DAY && "month"].filter(Boolean)) },
    { k: "type", label: "Mistake", of: (r) => r.types, name: (v) => TYPES[v] || v, sort: by((v) => TYPES[v] || v) },
    { k: "review", label: "Review", name: (v) => ({ open: "To review", done: "Reviewed", clean: "No mistakes", wait: "Not analyzed yet" })[v] || v, sort: order(["open", "done", "clean", "wait"]),
      of: (r) => [r.status !== "ready" ? "wait" : r.fresh ? "open" : r.mistakes ? "done" : "clean"] },
  ];
  const num = (f) => (a, b) => f(a) - f(b);
  // has(r): the match has the value (others go last in both directions); dir: the first direction; words: [asc, desc]
  const SORTS = {
    date: { label: "Date", has: () => true, cmp: (a, b) => a.t - b.t || b.index - a.index, dir: -1, words: ["Oldest first", "Newest first"], group: (r) => dayGroup(r.t) },
    map: { label: "Map", has: (r) => !!r.map, cmp: (a, b) => a.map.localeCompare(b.map), dir: 1, words: ["A to Z", "Z to A"], group: (r) => r.map || "Unknown" },
    agent: { label: "Agent", has: (r) => !!r.agent, cmp: (a, b) => a.agent.localeCompare(b.agent), dir: 1, words: ["A to Z", "Z to A"], group: (r) => r.agent || "Unknown" },
    result: { label: "Result", has: (r) => !!r.result, cmp: num((r) => ["loss", "draw", "win"].indexOf(r.result)), dir: -1, words: ["Losses first", "Wins first"], group: (r) => ({ win: "Wins", loss: "Losses", draw: "Draws" })[r.result] || "No result" },
    close: { label: "Closest score", has: (r) => !!r.pts, cmp: num((r) => Math.abs(r.pts[0] - r.pts[1])), dir: 1, words: ["Closest first", "Most one-sided first"] },
    mistakes: { label: "Mistakes", has: (r) => r.status === "ready", any: (r) => r.mistakes > 0, cmp: num((r) => r.mistakes), dir: -1, words: ["Fewest first", "Most first"] },
    review: { label: "To review", has: (r) => r.status === "ready", any: (r) => r.fresh > 0, cmp: num((r) => r.fresh), dir: -1, words: ["Fewest first", "Most first"] },
    rounds: { label: "Match length", has: (r) => r.rounds !== null, cmp: num((r) => r.rounds), dir: -1, words: ["Shortest first", "Longest first"] },
    duels: { label: "Duels won", has: (r) => !!r.duels, cmp: num((r) => (r.duels ? r.duels.won / (r.duels.won + r.duels.lost) : 0)), dir: -1, words: ["Worst first", "Best first"] },
    head: { label: "First-bullet heads", has: (r) => r.head !== null, cmp: num((r) => r.head), dir: -1, words: ["Worst first", "Best first"] },
  };
  function dayGroup(t) {
    const today = midnight();
    if (t >= today) return "Today";
    if (t >= today - DAY * 1.05) return "Yesterday"; // 1.05: a day with a clock change
    if (t >= today - 6 * DAY) return "Last 7 days";
    const d = new Date(t), y = d.getFullYear();
    return `${["January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"][d.getMonth()]}${y === new Date().getFullYear() ? "" : ` ${y}`}`;
  }

  const pick = { sort: "date", dir: -1, q: "", mode: "mistakes", on: Object.fromEntries(FACETS.map((f) => [f.k, []])) };
  safe(() => {
    const v = JSON.parse(localStorage.getItem(STORE) || "null");
    if (!v || typeof v !== "object") return;
    if (MODES.some((m) => m.k === v.mode)) pick.mode = v.mode;
    if (Object.hasOwn(SORTS, v.sort)) { pick.sort = v.sort; pick.dir = v.dir === 1 ? 1 : -1; }
    for (const f of FACETS) if (Array.isArray(v.on?.[f.k])) pick.on[f.k] = v.on[f.k].filter((x) => typeof x === "string" && x && x.length <= 64).slice(0, f.single ? 1 : 40);
  });
  // The search text is not kept: a list cut down by a word typed yesterday reads as missing matches.
  const save = () => safe(() => localStorage.setItem(STORE, JSON.stringify({ sort: pick.sort, dir: pick.dir, on: pick.on, mode: pick.mode })));
  const filtering = () => !!pick.q.trim() || FACETS.some((f) => pick.on[f.k].length);

  function passes(r, except) {
    for (const f of FACETS) { const on = pick.on[f.k]; if (f.k !== except && on.length && !f.of(r).some((v) => on.includes(v))) return false; }
    const words = pick.q.toLowerCase().split(/\s+/).filter(Boolean);
    return words.every((w) => r.hay.includes(w));
  }
  /** A facet's values with the matches each would show (the other filters applied). */
  function options(f) {
    const all = new Map();
    for (const r of rows || []) for (const v of f.of(r)) if (!all.has(v)) all.set(v, []);
    for (const v of pick.on[f.k]) if (!all.has(v)) all.set(v, []);
    for (const r of rows || []) if (passes(r, f.k)) for (const v of f.of(r)) all.get(v).push(r);
    return [...all].sort((a, b) => f.sort(a[0], b[0]));
  }
  /** Worth offering: it can tell matches apart (or it is on right now). */
  function useful(f) {
    if (pick.on[f.k].length) return true;
    const total = rows?.length || 0, n = new Map();
    for (const r of rows || []) for (const v of f.of(r)) n.set(v, (n.get(v) || 0) + 1);
    return total > 1 && [...n.values()].some((c) => c < total);
  }
  const sortable = (k) => k === "date" || (rows || []).filter(SORTS[k].any || SORTS[k].has).length > 0;
  function apply() {
    if (!connected() || !rows) { list = []; return; }
    const k = sortable(pick.sort) ? pick.sort : "date", s = SORTS[k], dir = k === pick.sort ? pick.dir : -1;
    list = rows.filter((r) => passes(r)).sort((a, b) => s.has(b) - s.has(a) || (s.has(a) ? s.cmp(a, b) * dir : 0) || b.t - a.t || a.index - b.index);
  }
  const at = () => Math.max(0, list.findIndex((r) => r.id === selId));
  const current = () => list[at()] || null;

  // ---- small pictures: agent portraits are 1520 px wide, a wall of them would be decoded at full size ----
  const thumbs = new Map(), queue = [];
  let making = 0, sight = null;
  function thumb(img, src, box) {
    const t = thumbs.get(src);
    if (typeof t === "string") { if (t) { img.src = t; img.hidden = false; } return; }
    if (t) { t.push(img); return; }
    thumbs.set(src, [img]);
    queue.push([src, box]);
    if (making < 3) make();
  }
  async function make() {
    making++;
    while (queue.length) {
      const [src, box] = queue.shift(), waiting = thumbs.get(src);
      let url = "";
      try {
        const res = await fetch(src);
        if (res.ok) {
          const full = await createImageBitmap(await res.blob()), w = full.width, h = full.height;
          const [x, y, cw, ch, out] = box(w, h), c = new OffscreenCanvas(out, Math.round((out * ch) / cw)), g = c.getContext("2d");
          g.imageSmoothingQuality = "high";
          g.drawImage(full, x, y, cw, ch, 0, 0, c.width, c.height);
          full.close();
          url = URL.createObjectURL(await c.convertToBlob({ type: "image/webp", quality: 0.86 }));
        }
      } catch { /* no picture: the banner stays plain */ }
      thumbs.set(src, url);
      if (url) for (const img of waiting) { img.src = url; img.hidden = false; }
    }
    making--;
  }
  const bust = (w, h) => [w * 0.335, h * 0.03, w * 0.33, w * 0.33, 340];
  /** Map picture for a small tile: the first art that loads. */
  function mapPic(img, r) {
    const srcs = art(r, false);
    img.alt = ""; img.decoding = "async"; img.loading = "lazy"; img.draggable = false;
    img.addEventListener("error", () => { const n = srcs.shift(); if (n) img.src = n; else img.hidden = true; });
    const first = srcs.shift();
    if (first) img.src = first; else img.hidden = true;
  }

  // ---- the screen ----
  const stop = (fn) => (e) => { e.stopPropagation(); fn(e); };
  function build() {
    const root = el("section", "vc-root vcr");
    root.id = "vc-rp";
    root.setAttribute("aria-label", "Replays"); // role=dialog only while open: the lobby's keys pause for any dialog
    root.hidden = true;
    for (const t of ["keyup", "keypress", "pointerdown", "wheel"]) root.addEventListener(t, (e) => e.stopPropagation(), { passive: true });
    root.addEventListener("pointerdown", (e) => { if (modes && !e.target.closest(".vcr-modes-box")) { e.preventDefault(); closeModes(true); } }); // focus stays where closeModes puts it
    root.addEventListener("pointerdown", (e) => { if (pop && !e.target.closest(".vcr-pop") && !popBtn?.contains(e.target)) closePop(false); });

    const bg = el("div", "vcr-bg");
    bg.setAttribute("aria-hidden", "true");
    const agent = el("img", "vcr-agent");
    agent.alt = "";
    agent.addEventListener("error", () => { agent.hidden = true; });
    agent.addEventListener("load", () => { agent.hidden = false; });
    bg.append(el("i", "vcr-art"), el("i", "vcr-art is-b"), el("i", "vcr-shade"));

    const scroll = el("div", "vcr-scroll");
    const stage = el("div", "vcr-stage");
    const hero = el("div", "vcr-hero");
    const name = el("h1", "vcr-name p2");
    const line = el("div", "vcr-line p3");
    line.append(el("strong", "vcr-res"), el("span", "vcr-score"));
    const go = el("button", "vc-cta vcr-go p5");
    go.append(el("span", "", "Watch replay"));
    go.addEventListener("click", stop(() => { const act = go.dataset.act; if (act === "import") importReplays("files"); else if (act === "retry") connectReader(true); else if (act === "on") window.__vcCoach?.replays(true); else if (act === "map") getMap(current()); else watch(current()); }));
    hero.append(name, line, el("p", "vcr-facts p4"), el("p", "vcr-quiet p4"), go);
    const tale = el("div", "vcr-tale");
    stage.append(el("i", "vcr-blade"), agent, hero, tale);

    const top = el("div", "vcr-top p1");
    const files = el("button", "vc-btn vcr-imp");
    files.append(icon("upload", "vcr-i"), el("span", "", "Import"));
    files.title = "Import .vrf replay files";
    files.addEventListener("click", stop(() => importReplays("files")));
    const folder = el("button", "vc-btn vcr-folder");
    folder.append(el("span", "", "Import folder"));
    folder.title = "Import every .vrf in a folder";
    folder.addEventListener("click", stop(() => importReplays("folder")));
    const back = el("button", "vcr-back");
    back.append(el("kbd", "vcr-kbd", "Esc"), el("span", "", "Back"));
    back.addEventListener("click", stop(() => close()));
    const note = el("p", "vcr-note");
    note.setAttribute("role", "status");
    const imp = el("div", "vcr-import");
    imp.append(files, folder);
    top.append(note, imp, back);

    // tools: search, filters, sort; stays at the top while the wall scrolls
    const tools = el("div", "vcr-tools p4");
    const find = el("label", "vcr-find");
    const q = el("input");
    q.type = "text"; q.placeholder = "Search matches"; q.spellcheck = false; q.autocomplete = "off"; q.maxLength = 60;
    q.setAttribute("aria-label", "Search matches by map, agent, score or mistake");
    q.addEventListener("input", () => { clearTimeout(typed); typed = setTimeout(searched, 80); });
    find.append(icon("search", "vcr-i"), q, el("kbd", "vcr-kbd", "/"));
    const bar = el("div", "vcr-bar");
    bar.append(find, el("div", "vcr-facets"), el("div", "vcr-sort"));
    tools.append(bar, el("div", "vcr-sum"));

    const wall = el("div", "vcr-wall");
    wall.setAttribute("role", "listbox");
    wall.setAttribute("aria-label", "Matches");
    const proc = el("section", "vcr-proc p4");
    proc.hidden = true; proc.setAttribute("aria-label", "Replays being read");
    scroll.append(stage, proc, tools, wall);

    // the match on stage, once the stage has scrolled away
    const dock = el("div", "vcr-dock");
    const dgo = el("button", "vc-cta vcr-dgo");
    dgo.append(el("span", "", "Watch replay"));
    dgo.addEventListener("click", stop(() => watch(current())));
    const dback = el("button", "vcr-back");
    dback.append(el("kbd", "vcr-kbd", "Esc"), el("span", "", "Back"));
    dback.addEventListener("click", stop(() => close()));
    dock.append(el("b", "vcr-dn"), el("strong", "vcr-dr"), el("span", "vcr-df"), dgo, dback);

    root.append(bg, scroll, top, dock);
    // Pictures and the dock follow what is on screen, without a scroll handler.
    sight = new IntersectionObserver((es) => { for (const e of es) if (e.isIntersecting) { sight.unobserve(e.target); const src = agentArt(e.target.dataset.agent); if (src) thumb(e.target.querySelector(".ag"), src, bust); } }, { root: scroll, rootMargin: "300px" });
    new IntersectionObserver((es) => root.toggleAttribute("data-deep", open && !es.at(-1).isIntersecting), { root: scroll, rootMargin: "-140px 0px 0px" }).observe(stage);
    new IntersectionObserver((es) => { if (es.at(-1).isIntersecting) more(); }, { root: scroll, rootMargin: "900px" }).observe(tail);
    return root;
  }
  const $ = (q) => view.querySelector(q);
  let typed = 0; // a pause in typing filters, not every letter
  function searched() { clearTimeout(typed); typed = 0; if (!open) return; pick.q = $(".vcr-find input").value; refilter(); }

  // ---- the wall ----
  const cards = new Map(); // id -> { sig, node }
  function card(r) {
    const had = cards.get(r.id);
    if (had?.sig === r.sig) return had.node;
    const b = el("div", "vcr-card"); // not a <button>: openVaim strips every button's clip-path and transform
    b.tabIndex = -1;
    b.dataset.id = r.id;
    b.dataset.result = r.result || "none";
    b.dataset.status = r.status;
    if (r.agent) b.dataset.agent = r.agent;
    b.setAttribute("role", "option");
    b.setAttribute("aria-label", [r.map || "Unknown map", r.result && RESULT[r.result], r.score, r.agent, when(r.at), r.status !== "ready" ? STATUS[r.status] : r.mistakes ? `${plural(r.mistakes, "mistake")}, ${r.fresh} to review` : "No mistakes"].filter(Boolean).join(", "));
    const pic = el("img", "pic"), ag = el("img", "ag");
    mapPic(pic, r);
    ag.alt = ""; ag.hidden = true; ag.draggable = false;
    const sc = el("span", "sc");
    if (r.pts) sc.append(el("b", "", String(r.pts[0])), el("i", "", "–"), el("b", "", String(r.pts[1])));
    else if (r.score) sc.append(el("b", "", r.score));
    const foot = el("span", "pips");
    if (r.status !== "ready") foot.append(el("em", "st", { analyzing: "Analyzing", waiting_for_parser: "Waiting for parser", failed: "Failed" }[r.status]));
    else if (r.mistakes > 5) foot.append(el("i", r.fresh ? "new" : ""), el("em", "", `${r.mistakes}`));
    else for (let i = 0; i < r.mistakes; i++) foot.append(el("i", i < r.fresh ? "new" : ""));
    foot.title = r.status !== "ready" ? STATUS[r.status] : r.mistakes ? `${plural(r.mistakes, "mistake")}, ${r.fresh} to review` : "No mistakes";
    const play = el("span", "play");
    play.append(icon("play", "vcr-i"));
    play.title = "Watch replay";
    b.append(pic, ag, el("span", "dt", stamp(r.at)), sc, el("span", "nm", r.map || (r.status === "ready" ? "Unknown" : "Replay")), el("span", "who", r.agent || " "), foot);
    if (r.status === "ready") b.append(play);
    let was = false;
    b.addEventListener("pointerdown", () => { was = selId === r.id; });
    b.addEventListener("focus", () => select(r.id));
    b.addEventListener("click", stop((e) => { if (e.target.closest(".play")) { select(r.id); watch(r); } else if (was) watch(r); else select(r.id); }));
    cards.set(r.id, { sig: r.sig, node: b });
    if (r.agent) sight.observe(b);
    return b;
  }
  function divider(label, rs) {
    const d = el("div", "vcr-div"), rec = record(rs);
    d.setAttribute("role", "presentation");
    d.append(el("b", "", label), el("span", "", rec ? rec.text : String(rs.length)));
    d.title = rec ? `${label}: ${plural(rs.length, "match", "matches")}, ${rec.w} won, ${rec.l} lost${rec.d ? `, ${rec.d} drawn` : ""}` : label;
    return d;
  }

  const tail = el("i", "vcr-tail"); // near it: the next banners
  let grow = () => [];
  function paintWall(swap) {
    grow = () => [];
    const wall = $(".vcr-wall");
    if (!connected() || !rows?.length) {
      // quiet: the wall's shape, empty (no source, loading or no replays yet)
      const loads = (connected() && rows === null) || link === "starting";
      if (!loads) { // nothing is on its way, so no empty cards: say how it works
        const steps = el("ol", "vcr-steps"); steps.setAttribute("data-in", "");
        for (const [h, t] of [["Play a match", "VALORANT saves the replay by itself."], ["Import", "New matches come in by themselves. Older ones: pick the files."], ["See your mistakes", "Every lost duel in 3D, with the drill that fixes it."]]) {
          const c = el("li"); c.append(el("b", "", h), el("span", "", t)); steps.append(c);
        }
        wall.replaceChildren(steps); return;
      }
      wall.replaceChildren(...Array.from({ length: 12 }, (_, i) => { const s = el("i", `vcr-card is-ghost${(connected() && rows === null) || link === "starting" ? " is-load" : ""}`); s.style.setProperty("--i", String(i)); s.setAttribute("data-in", ""); return s; }));
      return;
    }
    if (!list.length) {
      const box = el("div", "vcr-none"), clear = el("button", "vc-btn");
      clear.append(el("span", "", "Clear all filters"));
      clear.addEventListener("click", stop(clearAll));
      box.append(el("b", "", "No matches"), el("p", "", pick.q.trim() ? `Nothing fits “${pick.q.trim()}”${FACETS.some((f) => pick.on[f.k].length) ? " with these filters" : ""}.` : "No match fits all of these filters."), clear);
      wall.replaceChildren(box);
      return;
    }
    const k = sortable(pick.sort) ? pick.sort : "date", group = SORTS[k].group;
    const groups = new Map();
    if (group) for (const r of list) { const g = group(r); if (!groups.has(g)) groups.set(g, []); groups.get(g).push(r); }
    const split = groups.size > 1 && (k === "date" || list.length / groups.size >= 1.5);
    // Banners are added as the wall is scrolled: hundreds at once would stall every sort and every typed letter.
    let last = null, done = 0;
    grow = (upTo) => {
      const add = [], from = done;
      for (; done < Math.min(list.length, upTo); done++) {
        const r = list[done], g = split ? group(r) : null, node = card(r);
        node.toggleAttribute("data-in", g === last && done < STAGGER_CAP);
        if (g !== last) { const lead = el("div", "vcr-lead"); lead.toggleAttribute("data-in", done < STAGGER_CAP); lead.setAttribute("role", "presentation"); lead.style.setProperty("--i", String(done)); lead.append(divider(g, groups.get(g)), node); add.push(lead); last = g; } else add.push(node);
        node.style.setProperty("--i", String(done));
      }
      if (from) tail.before(...add);
      tail.hidden = done >= list.length;
      return add;
    };
    const first = grow(Math.max(CHUNK, at() + CHUNK / 2));
    wall.classList.toggle("is-swap", swap && !still() && view.dataset.intro === undefined); // re-added banners start it by themselves
    const focused = wall.contains(document.activeElement);
    wall.replaceChildren(...first, tail);
    mark();
    if (focused) wall.querySelector(".vcr-card.on")?.focus({ preventScroll: true });

  }
  function more() {
    const n = view.querySelectorAll(".vcr-card[data-id]").length;
    if (!n || n >= list.length) return;
    grow(n + CHUNK);
    requestAnimationFrame(() => { if (open && !tail.hidden && tail.getBoundingClientRect().top < innerHeight + 900) more(); }); // still near: the observer only tells about changes
  }
  function mark() {
    const was = view.querySelector(".vcr-card.on"), now = current() && cards.get(current().id)?.node;
    if (was && was !== now) { was.classList.remove("on"); was.tabIndex = -1; was.setAttribute("aria-selected", "false"); }
    if (now) { now.classList.add("on"); now.tabIndex = 0; now.setAttribute("aria-selected", "true"); }
  }

  // ---- tools: filters, sort, chips ----
  function toolButton(k, label, value, cls = "") {
    const b = el("button", `vcr-tool ${cls}`);
    b.dataset.pop = k;
    b.setAttribute("aria-haspopup", "true");
    b.setAttribute("aria-expanded", String(pop === k));
    b.append(el("span", "", label));
    if (value) b.append(el("b", "", value));
    b.append(icon("caret-d", "vcr-car"));
    b.addEventListener("click", stop(() => (pop === k ? closePop(true) : openPop(k))));
    return b;
  }
  function paintTools() {
    const on = connected() && !!rows?.length;
    $(".vcr-tools").hidden = !on;
    if (!on) { closePop(false); return; }
    const many = rows.length > 1;
    $(".vcr-bar").hidden = !many && !filtering();
    const fs = FACETS.filter(useful);
    const focus = document.activeElement?.dataset?.pop;
    $(".vcr-facets").replaceChildren(...fs.map((f) => toolButton(f.k, f.label, pick.on[f.k].length ? String(pick.on[f.k].length) : "", pick.on[f.k].length ? "is-on" : "")));
    const k = sortable(pick.sort) ? pick.sort : "date", dir = k === pick.sort ? pick.dir : -1, s = SORTS[k];
    const flip = el("button", "vcr-tool vcr-dir");
    flip.append(icon("sort", "vcr-i"), el("span", "", s.words[dir === 1 ? 0 : 1]));
    flip.title = "Turn the order around";
    flip.addEventListener("click", stop(() => { pick.sort = k; pick.dir = -dir; save(); refilter(true); $(".vcr-dir").focus({ preventScroll: true }); }));
    $(".vcr-sort").replaceChildren(toolButton("sort", "Sort", s.label, "is-sort"), flip);
    if (pop) { popBtn = view.querySelector(`[data-pop="${pop}"]`); if (!popBtn) closePop(false); }
    if (focus && !view.contains(document.activeElement)) view.querySelector(`[data-pop="${focus}"]`)?.focus({ preventScroll: true });

    // the line under the tools: how many, how they went, and the filters that are on
    const sum = $(".vcr-sum"), rec = record(list), fresh = list.reduce((n, r) => n + r.fresh, 0), bits = [];
    const count = el("span", "vcr-count");
    count.setAttribute("role", "status");
    if (list.length === rows.length) count.append(el("b", "", String(rows.length)), rows.length === 1 ? " match" : " matches");
    else count.append(el("b", "", String(list.length)), ` of ${plural(rows.length, "match", "matches")}`);
    bits.push(count);
    if (rec && list.length > 1 && !pick.on.result.length) { const s = el("span", "vcr-rec"); s.append(el("b", "", rec.text), ` record, ${rec.pct}% won`); bits.push(s); }
    if (fresh) { const s = el("span", "vcr-new"); s.append(el("b", "", String(fresh)), ` ${fresh === 1 ? "mistake" : "mistakes"} to review`); bits.push(s); }
    const chips = el("div", "vcr-chips");
    const chip = (label, value, off) => {
      const c = el("button", "vcr-chip");
      c.append(el("small", "", label), el("span", "", value), icon("close", "vcr-x"));
      c.setAttribute("aria-label", `Remove filter ${label}: ${value}`);
      c.addEventListener("click", stop(() => { const n = [...chips.children].indexOf(c); off(); refilter(); const left = view.querySelectorAll(".vcr-chips > button"); (left[Math.min(n, left.length - 1)] || current() && cards.get(current().id)?.node)?.focus({ preventScroll: true }); }));
      chips.append(c);
    };
    if (pick.q.trim()) chip("Search", pick.q.trim(), () => { pick.q = ""; $(".vcr-find input").value = ""; });
    for (const f of FACETS) for (const v of pick.on[f.k]) chip(f.label, f.name(v), () => { pick.on[f.k] = pick.on[f.k].filter((x) => x !== v); save(); });
    if (chips.children.length) { const c = el("button", "vcr-clear", "Clear all"); c.addEventListener("click", stop(clearAll)); chips.append(c); }
    sum.replaceChildren(...bits, chips);
  }
  function clearAll() {
    clearTimeout(typed); typed = 0; pick.q = ""; $(".vcr-find input").value = "";
    for (const f of FACETS) pick.on[f.k] = [];
    save(); closePop(false); refilter();
    view.querySelector(".vcr-card.on")?.focus({ preventScroll: true });
  }
  /** Filters, sort or search changed: the list, the wall and the stage follow. */
  function refilter(first) {
    apply();
    if (list.length && (first || !list.some((r) => r.id === selId))) selId = list[0].id;
    paintTools(); paintWall(true); paintHero(true);
    if (pop) fillPop();
  }

  // ---- pop-up under a filter or the sort button ----
  function openPop(k) {
    closePop(false);
    pop = k;
    popBtn = view.querySelector(`[data-pop="${k}"]`);
    const box = el("div", "vcr-pop");
    box.setAttribute("role", "group");
    box.setAttribute("aria-label", k === "sort" ? "Sort by" : FACETS.find((f) => f.k === k).label);
    $(".vcr-tools").append(box);
    fillPop();
    // under its button, inside the screen; short windows get it above or scrolled
    const b = popBtn.getBoundingClientRect(), t = $(".vcr-tools").getBoundingClientRect(), v = view.getBoundingClientRect(), pad = 24;
    const below = v.bottom - b.bottom - pad, above = b.top - v.top - pad, up = below < Math.min(box.offsetHeight, 300) && above > below;
    box.style.maxHeight = `${Math.round(up ? above : below)}px`;
    box.style.left = `${Math.round(Math.max(v.left + pad, Math.min(b.left, v.right - pad - box.offsetWidth)) - t.left)}px`;
    if (up) { box.style.bottom = `${Math.round(t.bottom - b.top + 8)}px`; box.classList.add("is-up"); } else box.style.top = `${Math.round(b.bottom - t.top + 8)}px`;
    popBtn.setAttribute("aria-expanded", "true");
    (box.querySelector("[aria-pressed=true]") || box.querySelector("button"))?.focus({ preventScroll: true });
  }
  function closePop(refocus) {
    if (!pop) return;
    pop = "";
    view.querySelector(".vcr-pop")?.remove();
    const b = popBtn;
    popBtn = null;
    b?.setAttribute("aria-expanded", "false");
    if (refocus) b?.focus({ preventScroll: true });
  }
  function fillPop() {
    const box = $(".vcr-pop"), had = box?.contains(document.activeElement) ? document.activeElement.dataset.v : null;
    if (!box) return;
    const out = [];
    if (pop === "sort") {
      const now = sortable(pick.sort) ? pick.sort : "date";
      for (const k of Object.keys(SORTS).filter(sortable)) {
        const s = SORTS[k], b = option(k, s.label, k === now);
        b.append(el("small", "", s.words[(k === now ? pick.dir : s.dir) === 1 ? 0 : 1]));
        b.addEventListener("click", stop(() => { if (k !== now) { pick.sort = k; pick.dir = s.dir; save(); } closePop(true); refilter(true); }));
        out.push(b);
      }
    } else {
      const f = FACETS.find((x) => x.k === pop);
      box.classList.toggle("is-pics", !!f.pics);
      box.dataset.k = f.k;
      for (const [v, rs] of options(f)) {
        const on = pick.on[f.k].includes(v), b = option(v, f.name(v), on), rec = f.pics && record(rs);
        if (f.pics) {
          const img = el("img", "pic");
          if (f.k === "map") mapPic(img, rows.find((r) => r.map === v) || { code: codename(v) });
          else { img.alt = ""; img.hidden = true; const src = agentArt(v); if (src) thumb(img, src, bust); }
          b.prepend(img);
        }
        b.append(el("small", "", rec ? `${rec.text}` : String(rs.length)));
        if (rec) b.title = `${plural(rs.length, "match", "matches")}, ${rec.pct}% won`;
        b.classList.toggle("is-zero", !rs.length && !on);
        b.addEventListener("click", stop(() => {
          pick.on[f.k] = on ? pick.on[f.k].filter((x) => x !== v) : f.single ? [v] : [...pick.on[f.k], v];
          save(); refilter();
        }));
        out.push(b);
      }
    }
    box.replaceChildren(...out);
    if (had != null) [...box.children].find((b) => b.dataset.v === had)?.focus({ preventScroll: true });
  }
  function option(v, label, on) {
    const b = el("button", "vcr-opt");
    b.dataset.v = v;
    b.setAttribute("aria-pressed", String(on));
    b.append(el("i", "vcr-tick"), el("span", "", label));
    return b;
  }

  // ---- top right: import ----
  function paintTop() {
    const busy = status && (status.state === "picking" || status.state === "importing");
    const imp = $(".vcr-import");
    for (const b of imp.querySelectorAll("button")) b.disabled = !!busy;
    $(".vcr-imp").setAttribute("aria-busy", String(!!busy));
    const note = $(".vcr-note");
    note.textContent = statusText();
    note.dataset.state = status?.state || "";
  }

  function statusText() {
    if (!status) return "";
    const s = status;
    if (s.state === "picking") return "Pick your replays";
    if (s.state === "queued") return `${plural(s.added, "replay")} picked`;
    if (s.state === "importing") return "Importing…";
    if (s.state === "failed") return s.error || "Import failed";
    if (s.state === "canceled") return "";
    const parts = [];
    if (s.added) parts.push(`${plural(s.added, "replay")} added`);
    if (s.duplicates) parts.push(`${s.duplicates} already here`);
    if (s.rejected) parts.push(`${s.rejected} skipped`);
    return parts.join(" · ") || "No replays found";
  }

  // ---- the match on stage ----
  function paintHero(swap) {
    const r = current();
    const key = r ? `${r.id}|${r.sig}|${jobOf(r)?.stage || ""}` : `${link}|${!!progress?.jobs.length}|${connected()}|${rows === null}|${rows?.length || 0}|${filtering()}`;
    if (key === lastHero) return;
    lastHero = key;
    const hero = $(".vcr-hero"), name = $(".vcr-name"), res = $(".vcr-res"), score = $(".vcr-score"), facts = $(".vcr-facts"), quiet = $(".vcr-quiet"), go = $(".vcr-go");
    view.dataset.link = connected() ? (rows === null ? "starting" : "") : link;
    view.dataset.state = !connected() ? "off" : rows === null ? "loading" : !rows.length ? "empty" : !list.length ? "none" : "list";
    view.dataset.result = r?.result || "none";
    view.toggleAttribute("data-few", !rows || rows.length < 9);
    view.toggleAttribute("data-dim", !r?.code && !r?.img);
    if (r) {
      const ready = r.status === "ready";
      name.textContent = r.map || (ready ? "Unknown map" : "New replay");
      res.textContent = r.result ? RESULT[r.result] : ready ? "" : STATUS[r.status];
      score.textContent = r.pts ? `${r.pts[0]}–${r.pts[1]}` : r.score || "";
      const d = r.at === null ? null : new Date(r.at), rel = when(r.at);
      const day = d && `${WEEKDAYS[d.getDay()]} ${d.getDate()} ${MONTHS[d.getMonth()]}, ${clock(r.at)}`;
      facts.replaceChildren(...[r.agent && el("b", "", r.agent), r.mode && el("span", "", r.mode), day && el("span", "", day), day && !/^[A-Z][a-z]{2} \d/.test(rel) && el("span", "", rel)].filter(Boolean));
      const job = jobOf(r);
      quiet.textContent = r.status === "analyzing" ? `${job && !ENDED.has(job.stage) ? STAGE[job.stage] : "Being read"}. You can watch it when that is done.`
        : r.status === "waiting_for_parser" ? "This replay is from a newer VALORANT version. It opens once the parser knows that version."
        : r.status === "failed" ? `This replay could not be read${job?.reason ? `: ${job.reason}` : ""}. Import it again to retry.` : "";
      go.hidden = !ready;
      go.disabled = false;
      paintGo(r);
    } else {
      name.textContent = "Replays";
      res.textContent = ""; score.textContent = "";
      facts.replaceChildren();
      // no replays yet: the big button imports instead
      const off = !connected();
      const ai = window.__vcCoach?.state();
      go.hidden = off ? link !== "slow" && link !== "off" : rows?.length !== 0;
      go.dataset.act = off ? (link === "off" ? "on" : "retry") : "import";
      go.disabled = false;
      go.firstChild.textContent = off ? (link === "off" ? (ai?.size && !ai.downloaded ? `Download (${Math.round(ai.size / 1e6)} MB)` : "Turn on") : "Try again") : "Import replays";
      quiet.textContent = off ? { off: ai?.phase === "error" ? ai.message : "Watch your matches in 3D. The replay reader is its own download.",
          getting: `Downloading the replay reader, ${ai?.total ? Math.floor(ai.done / ai.total * 100) : 0}%`, missing: "This copy of the game was built without the replay reader.",
          slow: "The replay reader did not answer. Picked replays are kept." }[link] || "Getting your matches…"
        : rows === null ? "Loading your matches…"
        : !rows.length ? "No replays yet. Play a VALORANT match, or import .vrf files."
        : "";
    }
    paintTale(r);
    paintDock(r);
    // the art crossfades between two layers
    const known = r?.code || r?.img ? r : (rows || []).find((x) => x.code), urls = known ? art(known, true) : [];
    // no match, so no map: the plain stage of the other pages
    if (!known && !view.style.getPropertyValue("--vcr-scene")) window.__vcScene?.stage("replays", { tint: "#8b5563", power: 1.4 }).then((u) => { if (u) view.style.setProperty("--vcr-scene", `url(${u})`); });
    const a = view.querySelectorAll(".vcr-art"), front = a[0].classList.contains("is-on") ? a[0] : a[1], next = front === a[0] ? a[1] : a[0];
    const css = urls.length ? urls.map((u) => `url("${u}")`).join(",") : "none";
    if (front.style.backgroundImage !== css) { next.style.backgroundImage = css; next.classList.add("is-on"); front.classList.remove("is-on"); }
    const agent = $(".vcr-agent"), src = agentArt(r?.agent);
    if (!src) agent.hidden = true;
    else if (agent.getAttribute("src") !== src) { agent.hidden = true; agent.src = src; }
    else agent.hidden = false;
    if (swap && !still() && view.dataset.intro === undefined) { const s = $(".vcr-stage"); s.classList.remove("is-swap"); void hero.offsetWidth; s.classList.add("is-swap"); }
  }

  /** Right of the stage: the duels, the rounds with their mistakes marked, and each mistake in words. */
  function paintTale(r) {
    const tale = $(".vcr-tale"), out = [];
    tale.hidden = !r || r.status !== "ready";
    if (tale.hidden) { tale.replaceChildren(); return; }
    const nums = el("div", "vcr-nums");
    const big = (v, l, title) => { const n = el("div", "vcr-num"); n.append(el("b", "", v), el("span", "", l)); if (title) n.title = title; nums.append(n); };
    if (r.duels) big(`${r.duels.won}–${r.duels.lost}`, "duels won and lost", `Aim duels ${SOURCE} measured${r.duels.traded ? `. ${plural(r.duels.traded, "lost duel")} got traded by a teammate` : ""}`);
    if (r.head !== null) big(`${Math.round(r.head * 100)}%`, "first bullets to the head", `In ${plural(r.shot, "duel")} you shot in`);
    if (nums.children.length) out.push(nums);
    const say = el("p", "vcr-say");
    if (r.mistakes) say.append(el("b", "", plural(r.mistakes, "mistake")), r.fresh ? el("span", "is-new", r.fresh === r.mistakes ? "all to review" : `${r.fresh} to review`) : el("span", "is-done", "all reviewed"));
    else say.append(el("b", "", "No mistakes"), el("span", "is-done", "a clean match"));
    out.push(say);
    if (r.rounds && r.rounds <= 60) {
      const bar = el("div", "vcr-rounds");
      bar.setAttribute("role", "img");
      bar.setAttribute("aria-label", r.clips.length ? `${r.rounds} rounds, mistakes in ${[...new Set(r.clips.map((c) => c.round))].sort((a, b) => a - b).join(", ")}` : `${r.rounds} rounds`);
      for (let i = 1; i <= r.rounds; i++) { const c = r.clips.filter((x) => x.round === i), s = el("i", c.length ? (c.some((x) => !x.done) ? "new" : "done") : ""); s.title = `Round ${i}`; bar.append(s); }
      const cap = el("p", "vcr-cap");
      cap.append(el("span", "", "Round 1"), el("span", "", `Round ${r.rounds}`));
      out.push(bar, cap);
    }
    if (r.clips.length) {
      const ul = el("ul", "vcr-clips");
      for (const c of r.clips.slice(0, 3).sort((a, b) => a.round - b.round)) { // the source sends the worst first
        const li = el("li", c.done ? "is-done" : ""), t = el("div");
        t.append(el("span", "what", c.what[0].toUpperCase() + c.what.slice(1)), el("small", "", [`Round ${c.round}`, c.time, c.outcome, c.done && "reviewed"].filter(Boolean).join(", ")));
        li.append(el("b", "", String(c.round)), t);
        ul.append(li);
      }
      out.push(ul);
    }
    tale.replaceChildren(...out);
  }
  function paintDock(r) {
    const dock = $(".vcr-dock");
    dock.hidden = !r;
    if (!r) return;
    $(".vcr-dn").textContent = r.map || "New replay";
    $(".vcr-dr").textContent = [r.result && RESULT[r.result], r.pts ? `${r.pts[0]}–${r.pts[1]}` : r.score].filter(Boolean).join(" ");
    $(".vcr-df").textContent = [r.agent, when(r.at), r.status !== "ready" ? STATUS[r.status] : r.mistakes ? `${plural(r.mistakes, "mistake")}${r.fresh ? `, ${r.fresh} to review` : ""}` : "No mistakes"].filter(Boolean).join("  ·  ");
    $(".vcr-dgo").disabled = r.status !== "ready";
  }

  function paint() {
    if (!view || !open) return;
    apply();
    if (list.length && !list.some((r) => r.id === selId)) selId = list[0].id;
    paintTop(); paintTools(); paintWall(false); paintHero(false); paintProgress();
    if (pop) fillPop();
  }

  function select(id) {
    if (id === selId || !list.some((r) => r.id === id)) return;
    selId = id;
    mark();
    paintHero(true);
  }
  /** Keyboard: the next banner in that direction (rows by position, dividers skipped). */
  function step(key) {
    grow(key === "End" ? list.length : at() + CHUNK);
    const nodes = [...view.querySelectorAll(".vcr-card[data-id]")];
    if (!nodes.length) return;
    const i = Math.max(0, nodes.findIndex((n) => n.dataset.id === selId)), here = nodes[i];
    let to = here;
    if (key === "ArrowRight") to = nodes[i + 1] || here;
    else if (key === "ArrowLeft") to = nodes[i - 1] || here;
    else if (key === "Home") to = nodes[0];
    else if (key === "End") to = nodes.at(-1);
    else {
      const up = key === "ArrowUp" || key === "PageUp", jump = key.startsWith("Page") ? 3 : 1, tops = [...new Set(nodes.map((n) => n.offsetTop))];
      const row = tops[Math.max(0, Math.min(tops.length - 1, tops.indexOf(here.offsetTop) + (up ? -jump : jump)))];
      if (row !== here.offsetTop) to = nodes.filter((n) => n.offsetTop === row).reduce((a, b) => (Math.abs(b.offsetLeft - here.offsetLeft) < Math.abs(a.offsetLeft - here.offsetLeft) ? b : a));
      else if (up) { $(".vcr-scroll").scrollTop = 0; return; }
    }
    to.focus({ preventScroll: true });
    // keep it clear of the tools (sticky, top) and the dock (bottom); the first row brings the stage back
    const sc = $(".vcr-scroll"), s = sc.getBoundingClientRect(), n = to.getBoundingClientRect(), tools = $(".vcr-tools").offsetHeight + 14, foot = 96;
    if (to.offsetTop === nodes[0].offsetTop) sc.scrollTop = 0;
    if (n.bottom > s.bottom - foot) sc.scrollTop += n.bottom - s.bottom + foot;
    else if (to.offsetTop !== nodes[0].offsetTop && n.top < s.top + tools) sc.scrollTop -= s.top + tools - n.top;
  }

  /** The match's map while it is not on this PC (content-api.js), else null. */
  const mapOf = (r) => { const C = window.__aimContent, s = C?.enabled && r?.code ? C.map(r.code) : null; return s && s.state !== "installed" ? s : null; };
  function getMap(r) {
    const s = mapOf(r), C = window.__aimContent;
    if (s) C[s.state === "downloading" || s.state === "queued" ? "cancel" : "download"]("map", r.code);
  }
  const mapText = (s) => s.state === "downloading" ? `Downloading map ${window.__aimContent.percent(s)}%` : s.state === "queued" ? "Waiting to download" : s.state === "error" ? "Try again" : `Download map, ${window.__aimContent.size(s.bytes)}`;
  /** The big buttons of a match that can be watched: Watch replay, or its map first. */
  function paintGo(r) {
    const s = mapOf(r), text = s ? mapText(s) : "Watch replay", go = $(".vcr-go");
    go.dataset.act = s ? "map" : "watch";
    for (const b of [go, $(".vcr-dgo")]) {
      b.firstChild.textContent = text;
      b.title = !s ? "" : s.state === "error" ? s.error : s.state === "missing" ? "This match was played on a map you haven't downloaded" : "Click to cancel";
    }
  }
  addEventListener("aim-content", (e) => { const r = open && e.detail.kind === "map" ? current() : null; if (r?.status === "ready" && r.code === e.detail.id) paintGo(r); });
  function watch(r) {
    if (!r || r.status !== "ready" || !connected()) return;
    if (mapOf(r)) return getMap(r);
    openModes(r);
  }
  function start(r, mode) {
    closeModes(true);
    if (!r || r.status !== "ready" || !connected() || mapOf(r)) return;
    if (mode !== pick.mode) { pick.mode = mode; save(); }
    safe(() => source.watch(r.id, mode));
    for (const go of view.querySelectorAll(".vcr-go, .vcr-dgo")) { go.setAttribute("aria-busy", "true"); setTimeout(() => go.removeAttribute("aria-busy"), 1500); }
  }

  // ---- how to watch: a choice of three over the screen ----
  let modes = null; // { r, back } while the chooser is open
  function openModes(r) {
    if (modes) return;
    closePop(false);
    const back = document.activeElement instanceof HTMLElement && view.contains(document.activeElement) ? document.activeElement : null;
    const veil = el("div", "vcr-modes");
    const box = el("div", "vcr-modes-box");
    box.setAttribute("role", "dialog");
    box.setAttribute("aria-modal", "true");
    box.setAttribute("aria-label", "How to watch this match");
    const head = el("div", "vcr-modes-h");
    const x = el("button", "vcr-back");
    x.append(el("kbd", "vcr-kbd", "Esc"), el("span", "", "Cancel"));
    x.addEventListener("click", stop(() => closeModes(true)));
    head.append(el("b", "", "Watch replay"), el("span", "", [r.map, r.score].filter(Boolean).join(" · ")), x);
    const rows = MODES.map((m, i) => {
      const b = el("button", "vcr-mode");
      b.dataset.mode = m.k;
      b.setAttribute("aria-pressed", String(m.k === pick.mode));
      b.style.setProperty("--i", i);
      const words = el("span", "vcr-mode-w");
      words.append(el("b", "", m.name), el("small", "", m.say));
      b.append(el("kbd", "vcr-kbd", String(i + 1)), words, el("i", "vcr-mode-go"));
      b.addEventListener("click", stop(() => start(r, m.k)));
      return b;
    });
    box.append(head, ...rows);
    veil.append(box);
    view.append(veil);
    modes = { r, back };
    (rows.find((b) => b.dataset.mode === pick.mode) || rows[0]).focus({ preventScroll: true });
  }
  function closeModes(refocus) {
    if (!modes) return;
    const { back } = modes;
    modes = null;
    view.querySelector(".vcr-modes")?.remove();
    if (refocus) (back?.isConnected ? back : view.querySelector(".vcr-card.on") || $(".vcr-back"))?.focus({ preventScroll: true });
  }
  /** Keys while the chooser is open: nothing reaches the screen under it. */
  function modeKey(e, take) {
    if (e.key === "Enter" || e.key === " ") { if (!e.target?.closest?.(".vcr-modes button")) take(); return; } // the focused button's own click
    take();
    if (e.ctrlKey || e.altKey || e.metaKey) return;
    const all = [...view.querySelectorAll(".vcr-modes button")], opts = all.filter((b) => b.dataset.mode), i = opts.indexOf(document.activeElement);
    const n = Number(e.key);
    if (n >= 1 && n <= MODES.length) start(modes.r, MODES[n - 1].k);
    else if (e.key === "ArrowDown" || e.key === "ArrowRight") opts[(i + 1) % opts.length].focus();
    else if (e.key === "ArrowUp" || e.key === "ArrowLeft") opts[(i + opts.length - 1) % opts.length].focus();
    else if (e.key === "Home") opts[0].focus();
    else if (e.key === "End") opts.at(-1).focus();
    else if (e.key === "Tab") all[(all.indexOf(document.activeElement) + (e.shiftKey ? all.length - 1 : 1)) % all.length].focus();
  }

  // ---- the reader: started in the background, and what it is reading right now ----
  const waitLink = () => { link = "starting"; clearTimeout(linkTimer); linkTimer = setTimeout(() => { if (link === "starting" && !connected()) { link = "slow"; if (open) paint(); } }, 40000); };
  async function connectReader(again) {
    if (!reader || connected() || (link === "starting" && !again)) return;
    waitLink(); if (open) paint();
    const s = await reader.start().catch(() => null);
    if (connected()) return;
    if (s) setLink(s); else { clearTimeout(linkTimer); link = "slow"; if (open) paint(); }
  }
  /** What the AI coach says about itself (app/coach-link.js state). */
  function setLink(s) {
    if (connected()) return;
    const was = link;
    if (s.available && (s.phase === "starting" || s.phase === "on")) { if (link !== "starting") waitLink(); }
    else { clearTimeout(linkTimer); link = !s.available ? "missing" : s.phase === "downloading" ? "getting" : s.phase === "error" && (s.on || s.replays) ? "slow" : "off"; }
    if (open && (link !== was || link === "getting" || link === "off")) { lastHero = ""; paint(); }
  }
  addEventListener("vc-ai-change", (e) => { if (reader) setLink(e.detail); });
  const jobOf = (r) => progress?.jobs.find((j) => j.matchId === r.id) || null;
  function readProgress(p) {
    if (!p || typeof p !== "object" || !Array.isArray(p.jobs)) return null;
    const jobs = p.jobs.slice(0, 100).filter((j) => j && typeof j === "object" && Object.hasOwn(STAGE, j.stage) && text(j.id, 128))
      .map((j) => ({ id: j.id, matchId: text(j.matchId, 128), name: text(j.name, 260), at: Number.isFinite(j.playedAt) ? j.playedAt : null, stage: j.stage, reason: text(j.reason, 200) }));
    return { total: nat(p.total), ready: nat(p.ready), failed: nat(p.failed), jobs };
  }
  const working = () => !!progress && progress.ready + progress.failed < progress.total;
  /** "2 of 5 ready", one mark per replay, and what the reader does with each of the next few. */
  function paintProgress() {
    const box = $(".vcr-proc"), p = progress, show = !!p?.jobs.length && (working() || (p.failed > 0 && !hideDone));
    box.hidden = !show;
    if (!show) return;
    const busy = working(), head = el("div", "vcr-proc-h"), marks = el("div", "vcr-proc-m"), rowsEl = el("ul", "vcr-proc-l");
    head.append(el("b", "", busy ? `${p.ready} of ${p.total} ready` : `${plural(p.failed, "replay")} not read`));
    head.append(el("span", "", busy ? "Finished matches show up below. You can leave this page." : "The others are ready below."));
    if (!busy) { const x = el("button", "vc-btn", ""); x.append(el("span", "", "Got it")); x.addEventListener("click", stop(() => { hideDone = true; paintProgress(); toWall(); })); head.append(x); }
    marks.setAttribute("role", "img"); marks.setAttribute("aria-label", `${p.ready} ready, ${p.failed} not read, ${p.total - p.ready - p.failed} to go`);
    const now = p.jobs.filter((j) => j.stage === "reading" || j.stage === "analysing");
    for (let i = 0; i < Math.min(p.total, 60); i++) marks.append(el("i", i < p.ready ? "is-done" : i < p.ready + p.failed ? "is-bad" : i < p.ready + p.failed + now.length ? "is-now" : ""));
    const list = busy ? [...now, ...p.jobs.filter((j) => j.stage === "waiting"), ...p.jobs.filter((j) => j.stage === "failed" || j.stage === "needs_parser")] : p.jobs.filter((j) => j.stage === "failed" || j.stage === "needs_parser");
    for (const j of list.slice(0, 4)) {
      const li = el("li", now.includes(j) ? "is-now" : ENDED.has(j.stage) ? "is-bad" : ""), r = rows?.find((x) => x.id === j.matchId);
      const at = j.at ?? r?.at ?? null;
      li.append(el("i", "vcr-spin"), el("b", "", r?.map || (at !== null ? `Match from ${stamp(at)}` : j.name || "Replay")), el("span", "", STAGE[j.stage] + (j.reason ? `: ${j.reason}` : "")));
      if (j.name) li.title = j.name;
      rowsEl.append(li);
    }
    if (list.length > 4) rowsEl.append(el("li", "is-more", `and ${list.length - 4} more`));
    box.replaceChildren(head, marks, rowsEl);
  }

  async function importReplays(pick) {
    if (status && (status.state === "picking" || status.state === "importing")) return;
    if (!connected() || typeof source.import !== "function") {
      if (!reader || link === "missing") return setStatus({ state: "failed", error: "This copy has no replay reader" });
      setStatus({ state: "picking", added: 0, duplicates: 0, rejected: 0, error: null });
      const got = await reader.import(pick).catch(() => null);
      if (!got) return setStatus({ state: "failed", error: "The file window could not be opened" });
      if (got.canceled) return setStatus({ state: "canceled" });
      if (!got.available) { setLink(got); return setStatus({ state: "failed", error: "This copy has no replay reader" }); }
      if (!got.files) return setStatus({ state: "failed", error: "No .vrf replays in there" });
      if (!connected()) setLink(got);
      setStatus({ state: "queued", added: got.files, duplicates: 0, rejected: 0, error: null });
      if (open) paint();
      return;
    }
    setStatus({ state: "picking", added: 0, duplicates: 0, rejected: 0, error: null });
    safe(() => source.import(pick));
  }

  function setStatus(s) {
    clearTimeout(statusTimer);
    status = s;
    if (s && (s.state === "done" || s.state === "canceled" || s.state === "failed")) statusTimer = setTimeout(() => { status = null; if (open) paintTop(); }, s.state === "canceled" ? 10 : 7000);
    if (open) paintTop();
  }

  // ---- open / close ----
  function onKey(e) {
    if (!open) return;
    const take = () => { e.preventDefault(); e.stopImmediatePropagation(); };
    const typing = /^(INPUT|TEXTAREA|SELECT)$/.test(e.target?.tagName || "");
    if (e.key === "Escape") {
      // one level at a time: the mode chooser, the pop-up, the search box, the screen
      take();
      if (modes) closeModes(true);
      else if (pop) closePop(true);
      else if (typing) toWall();
      else close();
      return;
    }
    if (modes) return modeKey(e, take);
    if (e.ctrlKey || e.altKey || e.metaKey) { if (e.ctrlKey && e.key.toLowerCase() === "f" && !$(".vcr-tools").hidden) { take(); toSearch(); } return; }
    if (typing) { if (e.key === "ArrowDown" || e.key === "Enter") { take(); toWall(); } return; }
    if (e.key === "/" && !$(".vcr-tools").hidden && !$(".vcr-bar").hidden) { take(); toSearch(); return; }
    if (pop && /^Arrow/.test(e.key) && e.target?.closest?.(".vcr-pop")) {
      take();
      const all = [...view.querySelectorAll(".vcr-pop button")], i = all.indexOf(e.target), cols = getComputedStyle($(".vcr-pop")).gridTemplateColumns.split(" ").length;
      all[i + { ArrowRight: 1, ArrowLeft: -1, ArrowDown: cols, ArrowUp: -cols }[e.key]]?.focus();
      return;
    }
    if (/^(Arrow(Right|Left|Up|Down)|Home|End|PageUp|PageDown)$/.test(e.key)) { take(); step(e.key); return; }
    if (e.key === "Enter" && !e.target?.closest?.("button")) { take(); watch(current()); }
  }
  function toSearch() { closePop(false); const q = $(".vcr-find input"); q.focus({ preventScroll: true }); q.select(); }
  function toWall() { if (typed) searched(); (view.querySelector(".vcr-card.on") || $(".vcr-back")).focus({ preventScroll: true }); }
  function onTab(e) { if (open && e.target instanceof Element && e.target.closest(".hall-tab, .hall-brand")) close(); }

  function place() {
    const bar = document.querySelector(".hall-topnav");
    view.style.setProperty("--vcr-top", `${Math.max(0, Math.round(bar ? bar.getBoundingClientRect().bottom : 0))}px`);
  }

  function intro() {
    clearTimeout(introTimer);
    delete view.dataset.intro;
    if (still()) return;
    void view.offsetWidth;
    view.dataset.intro = "";
    introTimer = setTimeout(() => { delete view.dataset.intro; }, INTRO_MS);
  }

  function show() {
    if (open || inRound()) return false;
    if (!view?.isConnected) { view = build(); document.body.append(view); }
    open = true;
    lastHero = "";
    apply();
    selId = list[0]?.id || "";
    place();
    view.hidden = false;
    view.setAttribute("role", "dialog");
    document.documentElement.setAttribute("data-vc-replays", "");
    addEventListener("keydown", onKey, true);
    addEventListener("resize", place);
    document.addEventListener("click", onTab, true);
    document.addEventListener("pointerlockchange", onRound);
    roundWatch = new MutationObserver(onRound);
    roundWatch.observe(document.body, { attributes: true, attributeFilter: ["class"] });
    $(".vcr-scroll").scrollTop = 0;
    $(".vcr-find input").value = pick.q = "";
    paint();
    intro();
    toWall();
    if (connected()) safe(() => source.refresh?.()); else connectReader(link !== "starting");
    return true;
  }
  function close() {
    if (!open) return;
    closeModes(false);
    closePop(false);
    open = false;
    clearTimeout(introTimer);
    delete view.dataset.intro;
    view.hidden = true;
    view.removeAttribute("role");
    document.documentElement.removeAttribute("data-vc-replays");
    removeEventListener("keydown", onKey, true);
    removeEventListener("resize", place);
    document.removeEventListener("click", onTab, true);
    document.removeEventListener("pointerlockchange", onRound);
    roundWatch?.disconnect();
    roundWatch = null;
    document.querySelector(".es-ml-band.is-replays")?.focus({ preventScroll: true });
  }
  // While open only: a round starting (the body's class, pointer lock) closes the screen.
  let roundWatch = null;
  const onRound = () => { if (open && inRound()) close(); };

  window.__aimReplays = {
    version: 1,
    connect(next) {
      if (!next || typeof next.watch !== "function") throw new TypeError("replays source needs watch(id)");
      source = next; clearTimeout(linkTimer); link = "";
      if (status?.state !== "queued") status = null;
      if (open) { lastHero = ""; paint(); safe(() => source.refresh?.()); }
      changed();
      return () => { if (source !== next) return; source = null; rows = null; status = null; progress = null; if (open) { lastHero = ""; paint(); } changed(); };
    },
    setMatches(next) {
      const before = `${rows?.length}|${rows?.[0]?.id}|${this.fresh()}`;
      rows = Array.isArray(next) ? timed(next.slice(0, MAX).map(row).filter(Boolean)) : null;
      const keep = new Set(rows?.map((r) => r.id));
      for (const id of cards.keys()) if (!keep.has(id)) cards.delete(id);
      if (open) paint();
      if (before !== `${rows?.length}|${rows?.[0]?.id}|${this.fresh()}`) changed();
    },
    setImportStatus(s) {
      if (!s || typeof s !== "object" || !["picking", "importing", "done", "canceled", "failed"].includes(s.state)) return;
      setStatus({ state: s.state, added: nat(s.added), duplicates: nat(s.duplicates), rejected: nat(s.rejected), error: text(s.error, 200) });
    },
    setProgress(p) {
      const was = progress?.total || 0;
      progress = readProgress(p);
      if (progress && progress.total > was) hideDone = false;
      if (open) { paintProgress(); lastHero = ""; paintHero(false); }
      changed();
    },
    /** "2 of 5 ready" while replays are being read, else "". */
    progress: () => (working() ? `${progress.ready} of ${progress.total} ready` : ""),
    open: show,
    close,
    isOpen: () => open,
    connected,
    /** Matches the source knows (0 when none is connected). */
    count: () => (connected() && rows ? rows.length : 0),
    /** New mistakes waiting in all matches. */
    fresh: () => (connected() && rows ? rows.reduce((n, r) => n + r.fresh, 0) : 0),
    /** The newest match's map art (the strip's picture), or "". */
    cover: () => (connected() && rows?.[0] ? art(rows[0], true)[0] || "" : ""),
  };
})();

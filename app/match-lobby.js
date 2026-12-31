// Match lobby (match-lobby-v1, map-page-v1; 29 Nov 2026): VALORANT Training as one calm screen. Left: the map's banner and
// its drills (Change map opens the slanted map picker). Right: a flat map of the picked drill (bots, your start) and one
// row with its rank / bots / mirror and Start.
// The game's own page stays mounted (hidden by match-lobby.css): its cards are the data, and Start, Stats and Favorite
// press the buttons on them, so rounds, scores and favorites work exactly as before.
// localStorage "es-match-lobby" = "0" brings the old page back.

// hours-played-v1 (3 Dec 2026, user: "add hours spent"): time trained, all drills and per drill. Every finished round adds
// its length (record.seconds, from the game's "aim-local-result"). The first time, it starts from the runs the game kept
// ("al-workshop-runs-v1", the last 300). Rounds quit before the end are not counted. Read by the lobby (Played chip, Stats)
// and the History page (site/aim-ui/history-board.mjs).
// localStorage "al-hours-played-v1" = { total, days: { "YYYY-MM-DD": sec }, codes: { shareCode: sec }, last }
(() => {
  if (window.__aimHours) return;
  const KEY = "al-hours-played-v1", MAX_ROUND = 1800;
  const pad = (n) => String(n).padStart(2, "0");
  const dayOf = (t) => { const d = new Date(t); return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}`; };
  const secOf = (r) => (r && typeof r.seconds === "number" && Number.isFinite(r.seconds) && r.seconds > 0 ? Math.min(r.seconds, MAX_ROUND) : 0);
  const load = () => { try { const h = JSON.parse(localStorage.getItem(KEY)); if (h && typeof h.total === "number") return h; } catch {} return null; };
  const save = (h) => { try { localStorage.setItem(KEY, JSON.stringify(h)); } catch {} };
  const add = (h, r) => {
    const s = secOf(r);
    if (!s || !r.shareCode) return;
    const day = dayOf(r.createdAt || Date.now());
    h.total += s;
    h.days[day] = (h.days[day] || 0) + s;
    h.codes[r.shareCode] = (h.codes[r.shareCode] || 0) + s;
  };
  let h = load();
  if (!h) {
    h = { total: 0, days: {}, codes: {}, last: "" };
    let runs = [];
    try { runs = JSON.parse(localStorage.getItem("al-workshop-runs-v1") || "[]"); } catch {}
    for (const r of Array.isArray(runs) ? runs : []) add(h, r); // deleted records were still played, so they count
    save(h);
  }
  window.addEventListener("aim-local-result", (event) => {
    const r = event.detail?.record;
    if (!r || (r.id && r.id === h.last)) return;
    h = load() || h;
    add(h, r);
    h.last = r.id || "";
    save(h);
  });
  const say = (s) => (s < 60 ? "<1 min" : s < 3600 ? `${Math.round(s / 60)} min` : `${(s / 3600).toFixed(s < 360000 ? 1 : 0)} h`);
  window.__aimHours = { get: () => load() || h, say };
})();

(() => {
  if (window.__aimMatchLobby) return;
  window.__aimMatchLobby = true;
  try { if (localStorage.getItem("es-match-lobby") === "0") return; } catch {}

  const T = (s) => (window.__aimLang && typeof window.__aimLang.t === "function" ? window.__aimLang.t(s) : s);
  const store = {
    get(k, d) { try { return JSON.parse(localStorage.getItem(k)) ?? d; } catch { return d; } },
    set(k, v) { try { localStorage.setItem(k, JSON.stringify(v)); } catch {} },
  };
  const PICKS = "es-ml-picks"; // { sel, map, type, sort, only, ver: { group: code }, at: { map: drill picked there last } }
  const S = Object.assign({ sel: "", map: "", type: "", sort: "rec", only: "", ver: {}, at: {}, q: "" }, store.get(PICKS, {}), { q: "" });
  const save = () => store.set(PICKS, { sel: S.sel, map: S.map, type: S.type, sort: S.sort, only: S.only, ver: S.ver, at: S.at });
  let moreMaps = false; // the chip strip expands in place; "+ more" never opens the picker

  const BIG = new Set(["ascent", "bonsai", "duality", "jam", "juliett", "pitt", "plummet", "port", "rook", "triad"]);
  const AGENT = { ascent: "astra", bonsai: "jett", triad: "sage", plummet: "sova", jam: "viper", infinity: "omen", rook: "chamber", duality: "raze",
    juliett: "neon", pitt: "harbor", port: "killjoy", canyon: "breach" };
  // Agent duel drills by share code (names change and are translated; COUNTER RAZE ULT was RAZE INTERCEPT until 30 Nov).
  const DUELS = new Set(["a17a0060000001c0", "a17a0070000001c1", "b07c4a1e8d2f0612" /* bot-tracking-v1: BOT TRACKING */, "b07c4a1e8d2f0613" /* bot-orbit-v1: BOT TRACKING 360 */, "b07c4a1e8d2f0614" /* air-tracking-v1: AIR TRACKING */]) /* the two "records your runs / duels" drills were removed 30 Nov */;
  const ART = { duel: "duel", aimrush1: "aimrush", fastreflex: "fastaim" }; // own lobby picture, no agent on top (duel-art-v1, minimal-covers-v1)
  const SORTS = [["rec", "Recommended"], ["pop", "Most popular"], ["az", "A to Z"]];
  const ONLY = [["fav", "Favorites"], ["new", "Not played"]];
  // playlist-v3 (3 Dec 2026, user: "should match this ui"): Playlists is one more map. Same picker wipe, banner, list,
  // stage and bottom row; playlist.js (window.__aimPlaylist.lobby) paints the list rows and the stage.
  const PL = "Playlists";
  const PLX = () => window.__aimPlaylist?.lobby;
  // workshop-download-v1 (3 Dec 2026): Community Workshop drills downloaded on this computer go with your own Creator drills
  // in "My scenarios" (my-scenarios-v1, 3 Dec, user: was "My drills"; a separate "Downloaded" map was dropped).
  const MINE = "My scenarios";
  let DL = new Set();
  const loadDL = () => window.__aimDesktop?.workshop?.downloads?.().then((list) => { DL = new Set(list || []); signature = ""; }).catch(() => {});
  loadDL();
  window.addEventListener("aim-downloads-changed", loadDL);

  // ---- Data: read from the game's own cards ----
  let groups = [], byKey = new Map(), root = null, signature = "", menu = "", full = false, gridOff = store.get("es-ml-grid", true) === false;
  // drill-library-shell-v1: the cold-boot intro lives in startup-screen.js (window.__aimBoot); the tty mark replays it.
  const russian = window.__aimLang?.code === "ru";
  const text = el => (russian ? window.__aimLang.sourceText(el) : el?.textContent || "").trim();
  const plays = (s) => { const m = /([\d.]+)\s*([KM]?)/i.exec(s.replace(/,/g, "")); return m ? Number(m[1]) * ({ K: 1e3, M: 1e6 }[m[2].toUpperCase()] || 1) : 0; };
  let runsRaw = null, lastRun = new Map(), runStats = new Map();
  function readRuns() {
    const raw = localStorage.getItem("al-workshop-runs-v1") || "[]";
    if (raw === runsRaw) return;
    runsRaw = raw;
    lastRun = new Map();
    runStats = new Map();
    try {
      for (const r of JSON.parse(raw)) {
        if (!r || !r.shareCode || r.deletedAt) continue;
        lastRun.set(r.shareCode, Math.max(lastRun.get(r.shareCode) || 0, r.createdAt || 0));
        const a = runStats.get(r.shareCode) || { accSum: 0, accN: 0, best: null };
        if (typeof r.accuracy === "number" && Number.isFinite(r.accuracy)) { a.accSum += r.accuracy; a.accN++; }
        if (typeof r.score === "number" && Number.isFinite(r.score) && (a.best === null || r.score > a.best)) a.best = r.score;
        runStats.set(r.shareCode, a);
      }
    } catch {}
  }
  const statsOf = (g) => { readRuns(); const a = runStats.get(g.code) || {}; return { best: a.best, acc: a.accN ? a.accSum / a.accN : null, n: a.accN || 0 }; };
  const cardOf = (code) => document.querySelector(`.al-wk-card[data-share-code="${CSS.escape(code)}"]`);

  function read(view) {
    readRuns();
    const seen = new Set(), out = [], map = new Map();
    for (const card of view.querySelectorAll(".al-wk-card[data-share-code]:not(.al-wk-ad-card)")) {
      const code = card.dataset.shareCode;
      if (seen.has(code)) continue;
      seen.add(code);
      const name = text(card.querySelector(".al-wk-body h3")) || text(card.querySelector("h3"));
      const full = name.replace(/^(Easy|Hard)-(?=\S)/, ""); // a renamed pair keeps its prefix
      const old = byCode.get(code);
      if (!full && !old) continue;
      const img = card.querySelector(".al-wk-art img");
      const src = img ? img.getAttribute("src") : old ? old.src : "";
      const back = card.classList.contains("is-back") && old; // the card shows its Stats side: keep what its front said
      const mapId = (/aim-maps\/([a-z0-9]+)\.cover/.exec(src || "") || [])[1] || "range";
      const v = back ? old : {
        code, full, src, mapId,
        authored: russian && !window.__aimLang.isStockDrill(code, name),
        pos: img ? img.style.objectPosition : "",
        map: DL.has(code) ? MINE : /^aimrush/.test(mapId) || /^Aim Rush\b/i.test(full) ? "Aim Rush" : mapId === "fastreflex" ? "Aim Reflex" : DUELS.has(code) || /^(ISO|RAZE)\b/.test(full) ? "Agent duels" : mapId === "range" ? MINE : text(card.querySelector(".al-wk-card-map")), // my-drills-cover-v1: no map = made in the Creator on the empty arena
        type: text(card.querySelector(".al-wk-type")),
        level: Number(card.dataset.mapDifficulty) || 0, // 1 = Easy, 3 = Hard
        diff: text(card.querySelector(".al-wk-diff span")) || text(card.querySelector(".aim-vt-card-difficulty span")),
        plays: plays(text(card.querySelector(".al-wk-meta b"))),
        best: card.querySelector(".al-wk-tag-v") ? text(card.querySelector(".al-wk-tag-v b")) : "",
        unit: text(card.querySelector(".al-wk-tag-v small")),
      };
      const p = text(card.querySelector(".al-wk-body p"));
      if (p) v.desc = p;
      const fav = card.querySelector(".al-wk-fav");
      if (fav) v.fav = fav.getAttribute("aria-pressed") === "true";
      v.last = lastRun.get(code) || 0;
      byCode.set(code, v);
      const explore = /\bexplore\)?\s*$/i.test(v.full) && /^(a17a|fa57)/.test(code);
      let base = explore ? v.full.replace(/\s*[—(]+\s*explore\)?\s*$/i, "") : v.full;
      if (v.mapId === "fastreflex") base = "Aim Reflex — Rush";
      const label = explore ? "Explore" : v.diff || "Play";
      let key = `${v.mapId}|${base.toLowerCase()}`;
      let g = map.get(key);
      if (g && g.vers.some((x) => x.label === label)) { key += `|${code}`; g = null; } // same name twice: two drills
      if (!g) {
        g = { key, vers: [], order: out.length };
        g.name = base.replace(/^[^—]{2,24} — /, "").replace(/,? pre-aim$/i, "").replace(/,? pre-aim (\(.*\))$/i, " $1") || base;
        // The type is on its own line already; translated names end in it too ("..., 프리에임").
        const cut = v.type && g.name.endsWith(v.type) ? g.name.slice(0, -v.type.length).replace(/\s*[,、，·]\s*$/, "") : g.name;
        if (cut && cut !== g.name && !/\s$/.test(cut)) g.name = cut;
        if (/^(ISO|RAZE)\b/.test(base)) g.name = base.replace(" — ", ": ");
        map.set(key, g);
        out.push(g);
      }
      g.vers.push({ label, code });
    }
    for (const g of out) {
      if (g.vers.some((x) => x.label === "Explore")) for (const x of g.vers) if (x.label !== "Explore") x.label = "Play";
      const all = g.vers.map((x) => byCode.get(x.code));
      g.last = Math.max(...all.map((v) => v.last));
      g.plays = all.reduce((n, v) => n + v.plays, 0);
      g.fav = all.some((v) => v.fav);
      g.played = all.some((v) => v.last || v.best);
      // row-icons-v1: no Easy / Hard switch (enemy rank does that job): the version played last, else Easy. Play / Explore
      // stays. A version opened from elsewhere (history, Creator) is shown until the next start of the game.
      g.explore = g.vers.some((x) => x.label === "Explore");
      const picked = g.vers.find((x) => x.code === (opened.get(g.key) || (g.explore && S.ver[g.key])));
      const recent = g.vers.find((x) => byCode.get(x.code).last === g.last && g.last);
      const solo = g.vers.find((x) => (g.explore ? x.label === "Play" : byCode.get(x.code).level === 1));
      g.code = (picked || recent || solo || g.vers[0]).code;
      g.v = byCode.get(g.code);
    }
    const names = new Map();
    for (const g of out) { const k = `${g.v.map}|${g.name.toLowerCase()}`; names.set(k, (names.get(k) || 0) + 1); }
    for (const g of out) if (names.get(`${g.v.map}|${g.name.toLowerCase()}`) > 1) { const full = g.v.full.replace(/^[^—]{2,24} — /, ""); if (full.length > g.name.length) g.name = full; }
    if (russian) for (const g of out) {
      if (g.v.authored) { g.name = g.v.full; continue; }
      const translated = T(g.v.full), prefix = T(g.v.map) + " — ";
      if (translated !== g.v.full) g.name = translated.startsWith(prefix) ? translated.slice(prefix.length) : translated;
    }
    groups = out;
    byKey = new Map(out.map((g) => [g.key, g]));
  }
  const byCode = new Map();
  const opened = new Map(); // drill -> version opened from elsewhere

  const RECENT = 14 * 864e5;
  function shown(skipType) {
    const q = S.q.trim().toLowerCase();
    let list = groups.filter((g) => (!S.map || g.v.map === S.map) && (skipType || !S.type || g.v.type === S.type)
      && (S.only !== "fav" || g.fav) && (S.only !== "new" || !g.played)
      && (!q || `${g.name} ${g.v.full} ${g.v.map} ${g.v.type}${russian ? ` ${T(g.v.map)} ${T(g.v.type)}` : ""}`.toLowerCase().includes(q)));
    const by = { pop: (a, b) => b.plays - a.plays, az: (a, b) => a.name.localeCompare(b.name) }[S.sort];
    if (by) return list.slice().sort(by);
    const now = Date.now(), recent = (g) => (g.last && now - g.last < RECENT ? g.last : 0);
    return list.slice().sort((a, b) => recent(b) - recent(a) || a.order - b.order);
  }
  const sel = () => byKey.get(S.sel);

  // ---- Elements ----
  const el = (tag, cls, txt) => { const e = document.createElement(tag); if (cls) e.className = cls; if (txt !== undefined) e.textContent = txt; if (tag === "button") e.type = "button"; return e; };
  const btn = (cls, txt, act, val) => { const b = el("button", cls, txt); b.dataset.act = act; if (val !== undefined) b.dataset.val = val; return b; };

  function dropdown(id, label, items, cls) {
    const box = el("div", `es-ml-pick ${cls || ""}`);
    const b = btn("es-ml-drop", undefined, "menu", id);
    b.setAttribute("aria-expanded", String(menu === id));
    b.append(el("span", "", label), el("i", "es-ml-chev"));
    box.append(b);
    if (menu === id) {
      const m = el("div", "es-ml-menu");
      for (const it of items) {
        if (!it) { m.append(el("hr")); continue; }
        const o = btn(it.on ? "on" : "", undefined, it.act, it.val);
        o.append(el("span", "", it.label));
        if (it.n !== undefined) o.append(el("em", "", String(it.n)));
        m.append(o);
      }
      box.append(m);
    }
    return box;
  }

  // ---- Maps ----
  const ORDER = ["ascent", "bonsai", "triad", "plummet", "jam", "infinity", "rook", "duality", "juliett", "pitt", "port", "canyon", "aimrush1", "fastreflex", "duel", "range"];
  const DRAWN = {
    playlists: '<path d="M4 6h12M4 11h12M4 16h7M16 14v7l5-3.5z"/>', // playlist-v1
    all: '<path d="M12 3l9 9-9 9-9-9z"/>', aimrush1: '<path d="M3 10h8v10H3zM13 4h8v16h-8z"/>', fastreflex: '<path d="M13 2 5 14h6l-1 8 9-12h-6z"/>',
    duel: '<path d="M14.5 17.5 3 6V3h3l11.5 11.5M13 19l6-6M16 16l4 4M19 21l2-2M14.5 6.5 18 3h3v3l-3.5 3.5M5 14l4 4M7 17l-3 3M3 19l2 2"/>',
    range: '<circle cx="12" cy="12" r="9"/><circle cx="12" cy="12" r="4"/>', create: '<path d="M12 4v16M4 12h16"/>',
  };
  const mapKey = (v) => (v.map === MINE ? "range" : v.map === "Aim Rush" ? "aimrush1" : v.map === "Agent duels" ? "duel" : v.mapId);
  const mapArt = (id) => (id === "all" ? "" : id === "playlists" ? "/local/loading/maps/playlists.cover.svg" : ART[id] ? `/local/loading/maps/${ART[id]}.cover.webp` : id === "range" ? "/local/loading/maps/mydrills.cover.webp" : `/aim-maps/${id}.cover.webp`);
  // Small copies for the strips, made one by one in the background after the lobby is up: 17 full pictures and minimaps
  // decoding together made the first opening hitch (150 ms). Until one is ready the full picture is used.
  const small = new Map(); // src -> blob URL
  let shrinking = false;
  async function shrink() {
    if (shrinking) return;
    shrinking = true;
    const jobs = [];
    for (const id of new Set(["duel", ...groups.map((g) => mapKey(g.v))])) {
      const a = mapArt(id);
      if (a) jobs.push([a, id === "duel" ? 1000 : 960, "image/webp"]);
      if (!DRAWN[id]) jobs.push([`/aim-maps/${id}.minimap.png`, 144, "image/png"]);
    }
    for (const [src, w, type] of jobs) {
      try {
        const bmp = await createImageBitmap(await (await fetch(src)).blob(), { resizeWidth: w, resizeQuality: "high" });
        const cv = new OffscreenCanvas(bmp.width, bmp.height);
        cv.getContext("bitmaprenderer").transferFromImageBitmap(bmp);
        const url = URL.createObjectURL(await cv.convertToBlob({ type, quality: 0.85 }));
        const i = new Image();
        i.src = url;
        await i.decode();
        small.set(src, url);
      } catch (err) { console.warn("match lobby: no small picture", src, err.message); }
      await new Promise((r) => (window.requestIdleCallback ? requestIdleCallback(r, { timeout: 500 }) : setTimeout(r, 30)));
      if (document.body.classList.contains("al-training-active")) { shrinking = false; return; } // not during a round
    }
  }
  const pick = (src) => small.get(src) || src;

  function mapPic(id) {
    const pic = el("i", `pic is-${id}`), src = pick(mapArt(id));
    if (src) pic.style.backgroundImage = `url("${src}")`;
    return pic;
  }
  function mapIcon(id) {
    const icon = el("span", "ic");
    if (DRAWN[id]) { icon.classList.add("is-drawn"); icon.innerHTML = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true">${DRAWN[id]}</svg>`; }
    else icon.style.webkitMaskImage = icon.style.maskImage = `url("${pick(`/aim-maps/${id}.minimap.png`)}")`;
    return icon;
  }

  // The picker's right side: the map's picture, agent, name and drill count. Never a drill.
  const sceneArt = (id) => (id === "create" ? "/local/loading/maps/create.cover.svg" : id === "all" ? "/local/loading/maps/triad.cover.webp" : BIG.has(id) ? `/local/loading/maps/${id}.cover.webp` : mapArt(id));
  // Pictures are decoded before they are shown (a first decode during the wipe cost an 87 ms frame).
  const pics = new Map(); // src -> promise of the decoded Image
  const decoded = (src) => {
    if (!src) return null;
    if (!pics.has(src)) { const i = new Image(); i.src = src; pics.set(src, i.decode().catch(() => {}).then(() => i)); }
    return pics.get(src);
  };
  const warm = (id) => Promise.all([decoded(sceneArt(id)), decoded(AGENT[id] && `/local/loading/agents/${AGENT[id]}.webp`)]);
  let wanted = "";
  async function scene(name, id, n) {
    wanted = id;
    if (root.classList.contains("is-fan")) { await warm(id); if (wanted !== id || !root) return; }
    const box = root.querySelector(".es-ml-scene");
    if (box.dataset.id === id && box.dataset.n === String(n)) return;
    box.dataset.id = id; box.dataset.n = n;
    const src = sceneArt(id), who = AGENT[id], img = box.querySelector("img");
    box.querySelector("i").style.backgroundImage = src ? `url("${src}")` : "none";
    img.hidden = !who;
    if (who) img.src = `/local/loading/agents/${who}.webp`;
    box.querySelector("h2").textContent = name || "All maps";
    box.querySelector("p").textContent = id === "create" ? "Make your own drill" : id === "playlists" ? (n === 1 ? "1 playlist" : `${n} playlists`) : n === 1 ? "1 drill" : `${n} drills`;
  }

  // drill-library-shell-v1 was a terminal prompt mirroring the real map / type / search / sort state. Removed with the
  // terminal chrome (dashboard-first-v1): the library now shows plain TUI headers.

  function paintFilters() {
    const maps = new Map(), ids = new Map();
    for (const g of groups) { maps.set(g.v.map, (maps.get(g.v.map) || 0) + 1); if (!ids.has(g.v.map)) ids.set(g.v.map, mapKey(g.v)); }
    if (S.map === PL && !PLX()) S.map = "";
    if (S.map && S.map !== PL && groups.length && !maps.has(S.map)) S.map = "";
    const types = new Map();
    if (S.map === PL) for (const [k, l] of PLX().tabs()) types.set(k, l);
    else for (const g of groups) if (!S.map || g.v.map === S.map) types.set(g.v.type, (types.get(g.v.type) || 0) + 1);
    if (S.type && !types.has(S.type)) S.type = "";

    const banner = root.querySelector(".es-ml-banner"), id = S.map === PL ? "playlists" : S.map ? ids.get(S.map) : "all", n = S.map === PL ? PLX().count() : S.map ? maps.get(S.map) : groups.length;
    root.classList.toggle("is-pl", S.map === PL); // stage-bg-v2: stripes on the left panel too
    const key = `${S.map}|${id}|${n}`;
    if (banner.dataset.key !== key) {
      banner.dataset.key = key;
      const wrap = el("span", "w"), who = el("span", "who"), txt = el("span", "es-ml-bannertxt");
      const word = S.map === PL ? "playlist" : "drill";
      txt.append(el("b", "", S.map || "All maps"), el("small", "", n === 1 ? `1 ${word}` : `${n} ${word}s`));
      who.append(mapIcon(id), txt);
      wrap.append(mapPic(id));
      banner.replaceChildren(wrap, who, el("span", "ch", "Change map"));
    }
    const tab = (label, val) => { const b = btn(S.type === val ? "on" : "", label, "type", val); b.setAttribute("aria-pressed", String(S.type === val)); return b; };
    if (S.map === PL) root.querySelector(".es-ml-tabs").replaceChildren(...[...types].map(([k, l]) => tab(l, k)));
    else root.querySelector(".es-ml-tabs").replaceChildren(tab("All", ""), ...[...types.keys()].map((t) => tab(t, t)));
    // entry-scene-v1: a compact map chip strip (the same real maps the picker lists)
    const chipBox = root.querySelector(".es-ml-mapchips");
    if (chipBox) {
      const all = [...maps.keys()].sort((a, b) => (ORDER.indexOf(ids.get(a)) + 1 || 99) - (ORDER.indexOf(ids.get(b)) + 1 || 99));
      const picks = moreMaps ? all : all.slice(0, 9);
      const chips = picks.map((m) => {
        const c = btn(`es-ml-mchip${S.map === m ? " on" : ""}`, undefined, "map", m);
        c.setAttribute("aria-pressed", String(S.map === m));
        c.textContent = m;
        return c;
      });
      if (all.length > 9) chips.push(btn("es-ml-mchip is-more", moreMaps ? "less" : "+ more", "more"));
      chipBox.replaceChildren(...chips);
      chipBox.classList.toggle("is-moreopen", moreMaps);
    }

    const only = ONLY.find(([k]) => k === S.only), sort = SORTS.find(([k]) => k === S.sort) || SORTS[0];
    const search = root.querySelector(".es-ml-search input"), word = S.map === PL ? "Search playlists" : "Search drills";
    if (search.placeholder !== word) { search.placeholder = word; search.setAttribute("aria-label", word); }
    if (S.map === PL) root.querySelector(".es-ml-sort").replaceChildren();
    else root.querySelector(".es-ml-sort").replaceChildren(
      dropdown("sort", (only || sort)[1], [...SORTS.map(([k, l]) => ({ label: l, act: "sort", val: k, on: S.sort === k })), null,
        ...ONLY.map(([k, l]) => ({ label: l, act: "only", val: k, on: S.only === k }))], "is-up"));

    // map-fan: the picker, a panel with a slanted right edge, one strip per map.
    // picker-wipe-v1: the red slant wipes the drill away (match-lobby.css); behind it stands the hovered map's picture.
    root.classList.toggle("is-gun", menu === "gun");
    root.querySelector(".es-ml-gunbtn")?.setAttribute("aria-expanded", String(menu === "gun"));
    const open = menu === "map", fan = root.querySelector(".es-ml-fan"), was = root.classList.contains("is-fan");
    if (open && !was) scene(S.map, id, n);
    root.classList.toggle("is-fan", open);
    fan.inert = !open;
    for (const part of [".es-ml-side", ".es-ml-center", ".es-ml-right"]) { const box = root.querySelector(part); if (box) box.inert = open; }
    if (!open) return;
    const rows = [...maps].map(([m, c]) => ({ m, n: c, id: ids.get(m) })).sort((a, b) => (ORDER.indexOf(a.id) + 1 || 99) - (ORDER.indexOf(b.id) + 1 || 99));
    rows.unshift({ m: "", n: groups.length, id: "all" });
    const head = el("div", "es-ml-fanhead");
    head.innerHTML = '<span class="es-ml-pickkicker">MAP LIBRARY</span><h2>Pick a map</h2><p>Browse drills map by map</p>';
    const close = btn("es-ml-pickclose", "✕", "menu", "map");
    close.setAttribute("aria-label", "Close map picker");
    head.append(close);
    const list = el("div", "es-ml-picklist");
    for (const r of rows) {
      const b = btn(`es-ml-band${S.map === r.m ? " on" : ""}`, undefined, "map", r.m);
      b.setAttribute("aria-pressed", String(S.map === r.m));
      b.addEventListener("pointerenter", () => scene(r.m, r.id, r.n));
      b.addEventListener("focus", () => scene(r.m, r.id, r.n));
      b.append(mapPic(r.id), mapIcon(r.id), el("span", "nm", r.m || "All maps"), el("span", "n", String(r.n)));
      list.append(b);
    }
    fan.replaceChildren(head, list);
    // playlist-v1: Playlists strip above Create (playlist.js owns the page).
    if (window.__aimPlaylist) {
      const pl = btn(`es-ml-band is-playlists${S.map === PL ? " on" : ""}`, undefined, "map", PL);
      pl.setAttribute("aria-pressed", String(S.map === PL));
      const showPl = () => scene(PL, "playlists", PLX()?.count() || 0);
      pl.addEventListener("pointerenter", showPl);
      pl.addEventListener("focus", showPl);
      pl.append(mapPic("playlists"), mapIcon("playlists"), el("span", "nm", "Playlists"), el("span", "n", String(PLX()?.count() || 0)));
      list.append(pl);
    }
    // lobby-create-v1: the Creator is the last strip (it left the Tools menu).
    const make = btn("es-ml-band is-create", undefined, "create");
    const show = () => scene("Create", "create", 0);
    make.addEventListener("pointerenter", show);
    make.addEventListener("focus", show);
    make.append(mapIcon("create"), el("span", "nm", "Create"), el("span", "n", "↗"));
    list.append(make);
  }

  // lobby-concept-v1: PLAY header badge counts the drills (or playlists) the list shows right now.
  function tally(n, playlists) {
    const badge = root?.querySelector(".es-ml-drillcount"), sub = root?.querySelector(".es-ml-playsub");
    if (badge) badge.textContent = playlists ? `${n} ${n === 1 ? "playlist" : "playlists"}` : `${n} ACTIVE SCENARIOS // ${(S.map || "ALL MAPS").toUpperCase()}`;
    if (sub) sub.textContent = playlists ? `${n} saved ${n === 1 ? "playlist" : "playlists"} // LIBRARY` : `${n} ACTIVE SCENARIOS // ${(S.map || "ALL MAPS").toUpperCase()}`;
  }
  // lobby-concept-v1: one gold-star group, used in the PLAY cards and the blueprint header.
  // The real level is 1 (Easy) / 2 (Medium) / 3 (Hard); 0 means the drill has no rating.
  function stars(level, cls) {
    const lv = Math.max(0, Math.min(3, level || 0));
    const five = !!cls && cls.includes("is-five");
    const total = five ? 5 : 3, filled = five ? [0, 3, 4, 5][lv] : lv;
    const box = el("span", `es-ml-stars${cls ? " " + cls : ""}`);
    box.setAttribute("role", "img");
    box.setAttribute("aria-label", `Difficulty: ${["", "Easy", "Medium", "Hard"][lv]}`);
    for (let i = 1; i <= total; i++) box.append(el("i", i <= filled ? "on" : "", "★"));
    return box;
  }

  const emptyCard = (name, spec) => {
    const box = el("div", "es-ml-cfgempty");
    box.append(el("b", "", name), el("small", "", spec));
    return box;
  };
  function medalOf(g) {
    const st = rank.cards?.get(g.code), id = st?.rank && st.rank !== "off" ? st.rank : "";
    const m = el("span", "es-ml-medal");
    if (id) { const img = el("img"); img.src = `/studio/icons/ranks/${id}.png`; img.alt = ""; img.draggable = false; m.append(img); m.title = st.rank; }
    else { m.textContent = "◆"; m.classList.add("is-plain"); }
    return m;
  }
  function durationOf(g) {
    const p = plans.get(g.code);
    return p && !(p instanceof Promise) && p.seconds ? sayLen(p.seconds) : "—";
  }
  function statCell(label, value) {
    const c = el("div", "es-ml-rowstat");
    c.append(el("small", "", label), el("b", "", value));
    return c;
  }

  let warmPlans = new Set(), warming = false;
  async function warmDurations(list) {
    for (const g of list.slice(0, 18)) if (!plans.has(g.code) && !warmPlans.has(g.code)) warmPlans.add(g.code);
    if (warming || !warmPlans.size) return;
    warming = true;
    const idle = () => new Promise((r) => (window.requestIdleCallback ? requestIdleCallback(r, { timeout: 400 }) : setTimeout(r, 40)));
    while (root && warmPlans.size) {
      const code = warmPlans.values().next().value;
      warmPlans.delete(code);
      const have = planOf(code) || plans.get(code);
      if (have instanceof Promise) await have.catch(() => {});
      await idle();
      if (!root) break;
      const g = groups.find((x) => x.code === code);
      if (!g) continue;
      const row = root.querySelector(`.es-ml-row[data-val="${CSS.escape(g.key)}"] .es-ml-rowtime`);
      if (row) row.textContent = durationOf(g);
    }
    warming = false;
  }

  function paintList() {
    if (S.map === PL) { // playlist-v3
      const frag = document.createDocumentFragment(), on = PLX().selected(), rows = PLX().rows(S.type, S.q);
      tally(rows.length, true);
      for (const r of rows) {
        const b = btn(`es-ml-row${r.id === on ? " on" : ""}`, undefined, "plpick", r.id), who = el("div"), sub = el("p");
        for (const t of r.sub) sub.append(el("span", "", t));
        who.append(el("h3", "", r.name), sub);
        b.append(who);
        if (r.right) b.append(el("b", "", r.right));
        frag.append(b);
      }
      frag.append(btn("es-ml-row es-ml-plnew", "+ New playlist", "plnew"));
      root.querySelector(".es-ml-list").replaceChildren(frag);
      return;
    }
    const list = shown(), box = root.querySelector(".es-ml-list");
    tally(list.length, false);
    if (!list.some((g) => g.key === S.sel) && list.length) S.sel = list[0].key;
    const frag = document.createDocumentFragment();
    let idx = 0;
    for (const g of list) {
      const b = btn(`es-ml-row${g.key === S.sel ? " on" : ""} has-idx`, undefined, "pick", g.key);
      const main = el("div", "es-ml-rowmain"), top = el("div", "es-ml-rowtop");
      top.append(groupName("h3", g), stars(g.v.level, "is-five"), el("span", "es-ml-rowtime", durationOf(g)));
      const tags = el("div", "es-ml-tags");
      for (const t of [g.v.type, g.v.diff || (g.v.level === 3 ? "Hard" : g.v.level === 1 ? "Easy" : ""), S.map ? "" : g.v.map,
        rank.cards?.get(g.code)?.isNew ? "NEW" : ""].filter(Boolean).slice(0, 3)) tags.append(el("span", "", t));
      main.append(top, tags);
      const st = statsOf(g), stats = el("div", "es-ml-rowstats");
      stats.append(statCell("High score", st.best != null ? Math.round(st.best).toLocaleString("en-US") : g.v.best || "—"),
        statCell("Accuracy", st.acc != null ? `${st.acc.toFixed(1)}%` : "—"));
      b.append(el("span", "es-ml-idx", String(++idx).padStart(2, "0")), main, stats, medalOf(g));
      frag.append(b);
    }
    if (!list.length) frag.append(el("p", "es-ml-none", groups.length ? "No drills match." : ""));
    box.replaceChildren(frag);
    warmDurations(list);
  }

  // ---- Rank / bots: owned by enemy-rank-cards.js and aim-rush-bots-ui.js ----
  const rank = { get cards() { return window.__aimEnemyRank?.cards; }, get ranks() { return window.__aimEnemyRank?.ranks; } };

  // lobby-concept-v1: the real controls are split into the config cards (rank / bots / tweaks) and the launch dock.
  function controls(g) {
    const rankSlot = root.querySelector(".es-ml-rank"), rush = root.querySelector(".es-ml-bots");
    rankSlot.replaceChildren(); rush.replaceChildren();
    const bots = window.__aimRushPicks?.get(g.code), state = rank.cards?.get(g.code), ranks = rank.ranks;
    if (g.explore) {
      const row = el("div", "es-ml-vers");
      for (const x of g.vers) row.append(btn(x.code === g.code ? "on" : "", x.label, "ver", x.code));
      rush.append(row);
    }
    const stepper = (label, value, act, lo, hi, canLess, canMore, icon) => {
      const row = el("div", "es-ml-step");
      const less = btn("", "‹", act, lo), more = btn("", "›", act, hi), mid = el("div");
      less.disabled = !canLess; more.disabled = !canMore;
      const txt = el("span");
      txt.append(el("b", "", value), el("small", "", label));
      if (icon) mid.append(icon);
      mid.append(txt);
      row.append(less, mid, more);
      return row;
    };
    if (bots) {
      const row = stepper("Bots", String(bots.bots), "bots", -1, 1, bots.bots > 1, bots.bots < 5);
      row.classList.add("is-short");
      row.firstChild.setAttribute("aria-label", "Fewer bots"); row.lastChild.setAttribute("aria-label", "More bots");
      rush.append(row);
    }
    if (state && state.eligible && ranks) {
      const at = Math.max(0, ranks.findIndex((x) => x.id === state.rank)), r = ranks[at];
      let icon = null;
      if (r.id !== "off") { icon = el("img"); icon.src = `/studio/icons/ranks/${r.id}.png`; icon.alt = ""; icon.draggable = false; }
      const row = stepper("Enemy rank", r.id === "off" ? "Off" : r.name, "rank", ranks[Math.max(0, at - 1)].id, ranks[Math.min(ranks.length - 1, at + 1)].id, at > 0, at < ranks.length - 1, icon);
      row.classList.add("es-ml-rankstep"); row.firstChild.setAttribute("aria-label", "Lower enemy rank"); row.lastChild.setAttribute("aria-label", "Higher enemy rank");
      if (bots && bots.mirror) row.classList.add("is-dim");
      row.title = bots && bots.mirror ? "Copies your aim, shots and moves"
        : r.reaction ? `Reacts ${((r.reaction[0] + r.reaction[1]) / 2).toFixed(2)} s · ${r.heads ? "goes for your head" : "aims at your body"}` : "Bots don't shoot back";
      rankSlot.append(row);
    } else rankSlot.append(emptyCard("Off", "Bots don't shoot back"));
  }

  // start-weapon-v1: the gun and pistol this drill starts with. Same save as the in-round buy menu (al-workshop-loadout-v1,
  // per drill; drill-loadout-v1 in Dc2Dm9E6.js): gun = in hand, other = other slot, hold = the drill's own gun is in hand.
  const GUNS_KEY = "al-workshop-loadout-v1";
  const GUNS = [[["Sidearms", "classic shorty frenzy ghost bandit sheriff headhunter"]] /* warden-bandit-v1 */, [["SMGs", "stinger spectre"], ["Shotguns", "bucky judge"]],
    [["Rifles", "bulldog guardian warden phantom vandal"]], [["Snipers", "marshal outlaw operator tourdeforce"], ["Machine guns", "ares odin"]]];
  const PISTOLS = new Set("classic shorty frenzy ghost bandit sheriff headhunter".split(" "));
  const gunName = (w) => (w === "tourdeforce" ? "Tour de Force" : w[0].toUpperCase() + w.slice(1));
  const gunPic = (w) => `url("/local/equipment-icons/${w === "tourdeforce" ? "tour-de-force" : w}.png")`;
  const gunStore = () => { const d = store.get(GUNS_KEY, null); return d && d.v === 1 && d.projects && typeof d.projects === "object" ? d : { v: 1, projects: {} }; };
  const ownGuns = (p) => (PISTOLS.has(p.weapon) ? { main: null, side: p.weapon } : { main: p.weapon, side: "classic" });
  function startGuns(g, p) {
    const own = ownGuns(p), e = gunStore().projects[g.code] || {}, list = [e.gun, e.other].filter((w) => typeof w === "string");
    const main = list.find((w) => !PISTOLS.has(w)) || own.main, side = list.find((w) => PISTOLS.has(w)) || own.side;
    const held = !e.gun ? p.weapon : e.hold ? (e.hold === "secondary" ? side : main) : e.gun;
    return { own, main, side, first: held || main || side };
  }
  function setGun(g, p, w) {
    const d = gunStore(), own = ownGuns(p), now = startGuns(g, p);
    let { main, side } = now;
    if (w === "reset") ({ main, side } = own);
    else if (PISTOLS.has(w)) side = side === w ? own.side : w;
    else main = main === w ? own.main : w;
    const e = {}, newMain = main && main !== own.main, newSide = side !== own.side;
    // The main gun is in hand at the start; a pistol only when the drill has no main gun.
    if (newMain) { e.gun = main; if (newSide) e.other = side; } else if (newSide) { e.gun = side; if (own.main) e.hold = "primary"; }
    const armor = (d.projects[g.code] || {}).armor;
    if (armor) e.armor = armor;
    if (e.gun || e.armor) d.projects[g.code] = { ...e, at: Date.now() }; else delete d.projects[g.code];
    store.set(GUNS_KEY, d);
  }
  let gunRaw = null;
  function paintGuns(g, p) {
    const slot = root.querySelector(".es-ml-gun");
    if (!slot) return;
    try { gunRaw = localStorage.getItem(GUNS_KEY) ?? ""; } catch {}
    root.querySelector(".es-ml-guns")?.remove();
    if (!p || !p.weapon || p.weapon === "melee") { slot.replaceChildren(emptyCard("No weapon", "This drill has no start weapon")); return; }
    const now = startGuns(g, p), b = btn("es-ml-gunbtn", undefined, "menu", "gun"), pic = el("i", "gi"), txt = el("span"), rest = now.first === now.side ? now.main : now.side;
    pic.style.backgroundImage = gunPic(now.first);
    txt.append(el("b", "", gunName(now.first)), el("small", "", p.buy && rest ? `+ ${gunName(rest)}` : "Weapon"));
    b.append(pic, txt);
    b.disabled = !p.buy;
    if (p.buy) { b.append(el("i", "es-ml-chev")); b.setAttribute("aria-expanded", String(menu === "gun")); b.title = "Start weapon"; }
    slot.replaceChildren(b);
    if (!p.buy) return;
    const pan = el("div", "es-ml-guns");
    for (const col of GUNS) {
      const c = el("div");
      for (const [title, list] of col) {
        c.append(el("h4", "", title));
        for (const w of list.split(" ")) {
          const on = w === now.main || w === now.side, t = btn(on ? "on" : "", undefined, "gun", w), i = el("i");
          i.style.backgroundImage = gunPic(w);
          t.setAttribute("aria-pressed", String(on));
          t.append(el("span", "", gunName(w)), i);
          if (w === now.own.main || w === now.own.side) t.append(el("em", "", "Default"));
          c.append(t);
        }
      }
      pan.append(c);
    }
    const foot = el("div", "f"), reset = btn("", "Back to default", "gun", "reset");
    reset.disabled = now.main === now.own.main && now.side === now.own.side;
    foot.append(reset);
    pan.append(foot);
    root.querySelector(".es-ml-zconfig").append(pan);
  }

  // drill-tweaks-v1: round length and headshots only, per drill. main.js saves them (/api/local/drill-tweaks,
  // <userData>/drill-tweaks.json) and puts them in the scene when the game asks for it (app/drill-tweaks.js).
  const tweaks = new Map(); // code -> { seconds?, heads? }, or a promise while loading
  let LENGTHS = [30, 60, 90, 120, 180, 300];
  // tracking-settings-v1 (2 Dec 2026): BOT TRACKING drills (server says tracking: true) get Bot speed, Distance and Movement
  // steppers instead of the gun and enemy rank (no gun, the bot doesn't shoot). app/drill-tweaks.js applies them.
  const trackCodes = new Map(); // code -> "lane" | "ring" | "air" (air-tracking-v1: AIR TRACKING gets Bot speed only)
  const TRACK_ROWS = [
    ["trSpeed", "Bot speed", [["slow", "Slow"], ["normal", "Normal"], ["fast", "Fast"]], "normal", { slow: "4 m/s", normal: "5.4 m/s, running with a rifle", fast: "6.75 m/s, knife out" }],
    ["trDist", "Distance", [["near", "Near"], ["normal", "Normal"], ["far", "Far"]], "normal", null],
    ["trMove", "Movement", [["stopgo", "Stop-go"], ["smooth", "Smooth"], ["erratic", "Erratic"]], "stopgo", { stopgo: "Runs 1-2 s, stops, turns", smooth: "Never stops", erratic: "Short runs, quick stops, lots of turns" }],
    ["trBots", "Bots", [["1", "1"], ["2", "2"], ["3", "3"], ["4", "4"], ["5", "5"]], "1", { 1: "One bot", 2: "2 bots", 3: "3 bots", 4: "4 bots", 5: "5 bots" }], // air-tracking-v2: AIR TRACKING only
  ];
  const TWEAK_API = "/api/local/drill-tweaks";
  function tweakOf(code) {
    const have = tweaks.get(code);
    if (have !== undefined) return have instanceof Promise ? null : have;
    tweaks.set(code, (async () => {
      let t = {};
      try { const j = await getJson(`${TWEAK_API}?code=${encodeURIComponent(code)}`); t = j.tweaks || {}; if (Array.isArray(j.lengths)) LENGTHS = j.lengths; if (j.tracking) trackCodes.set(code, j.tracking === true ? "lane" : j.tracking); } catch {}
      tweaks.set(code, t);
      if (root && sel()?.code === code) paintStage();
    })());
    return null;
  }
  async function setTweak(code, next) {
    const before = tweakOf(code) || {}, t = { ...before, ...next };
    if (!t.seconds) delete t.seconds;
    if (!t.heads) delete t.heads;
    for (const [k, , , def] of TRACK_ROWS) if (!t[k] || t[k] === def) delete t[k];
    tweaks.set(code, t);
    try {
      const r = await fetch(`${TWEAK_API}?code=${encodeURIComponent(code)}&set=${encodeURIComponent(JSON.stringify(t))}`, { headers: { "X-Aim-Local": "1" }, cache: "no-store" });
      if (!r.ok) throw new Error(`HTTP ${r.status}`);
    } catch (err) { console.warn("match lobby: drill settings not saved", err); tweaks.set(code, before); if (sel()?.code === code) paintStage(); }
  }
  const sayLen = (n) => (n >= 120 && n % 60 === 0 ? `${n / 60} min` : `${n} sec`);
  // entry-scene-v1: settings are spread over the config strip's DURATION / MODE / BOTS / PROFILE columns.
  function paintTweaks(g, p) {
    const dur = root.querySelector(".es-ml-duration"), mode = root.querySelector(".es-ml-mode"),
      extra = root.querySelector(".es-ml-extra"), botsSlot = root.querySelector(".es-ml-bots"),
      exLabel = root.querySelector(".es-ml-extralabel"), exEm = root.querySelector(".es-ml-extraem");
    if (!dur || !mode || !extra || !botsSlot) return;
    dur.replaceChildren(); mode.replaceChildren(); extra.replaceChildren();
    const t = tweakOf(g.code);
    if (exLabel) exLabel.textContent = "Tracking";
    if (exEm) exEm.textContent = "Profile";
    if (!p || !t) {
      dur.append(emptyCard("—", "No round limit")); mode.append(emptyCard("—", "Scenario")); extra.append(emptyCard("—", "No profile"));
      return;
    }
    const out = [];
    if (p.seconds) {
      const list = [...new Set([...LENGTHS, p.seconds])].sort((a, b) => a - b), now = t.seconds || p.seconds, at = list.indexOf(now);
      const row = el("div", "es-ml-step");
      const less = btn("", "‹", "len", String(list[Math.max(0, at - 1)])), more = btn("", "›", "len", String(list[Math.min(list.length - 1, at + 1)])), mid = el("div"), txt = el("span");
      less.disabled = at <= 0; more.disabled = at >= list.length - 1;
      less.setAttribute("aria-label", "Shorter round"); more.setAttribute("aria-label", "Longer round");
      txt.append(el("b", "", sayLen(now)), el("small", "", "Round"));
      mid.append(txt);
      row.append(less, mid, more);
      row.classList.add("is-short");
      if (now !== p.seconds) row.classList.add("is-changed"); // red value = not the drill's own length
      row.title = `Drill default: ${sayLen(p.seconds)}`;
      dur.append(row);
    } else dur.append(emptyCard("Unlimited", "No round timer"));
    if (/^Aim (Rush|Reflex)$/.test(g.v.map)) { // headshots-only-scope-v1: Aim Rush and Aim Reflex only
      const sw = btn("es-ml-flag", undefined, "heads");
      sw.setAttribute("role", "switch"); sw.setAttribute("aria-checked", String(!!t.heads)); sw.setAttribute("aria-label", "Headshots only");
      sw.title = "Only headshots hurt the bots. Body and leg hits do nothing.";
      sw.append(el("b", "", t.heads ? "On" : "Off"), el("small", "", "Headshots only"));
      mode.append(sw);
    } else mode.append(emptyCard(g.v.type || "Aim", "Scenario mode"));
    if (trackCodes.has(g.code)) { // tracking-settings-v1
      const kind = trackCodes.get(g.code), ring = kind === "ring";
      let botsRow = null;
      for (const [k, label, list, def, tips0] of TRACK_ROWS) {
        if (kind === "air" ? k !== "trSpeed" && k !== "trBots" : k === "trBots") continue;
        const tips = kind === "air" && k === "trSpeed" ? { slow: "Hops at 7-9 m/s", normal: "Hops at 9-12 m/s", fast: "Hops at 11-14 m/s" } : tips0;
        const now = t[k] || def, at = Math.max(0, list.findIndex((x) => x[0] === now));
        const row = el("div", "es-ml-step");
        const less = btn("", "‹", "track", `${k}:${list[Math.max(0, at - 1)][0]}`), more = btn("", "›", "track", `${k}:${list[Math.min(list.length - 1, at + 1)][0]}`), mid = el("div"), txt = el("span");
        less.disabled = at <= 0; more.disabled = at >= list.length - 1;
        less.setAttribute("aria-label", `${label}: less`); more.setAttribute("aria-label", `${label}: more`);
        txt.append(el("b", "", list[at][1]), el("small", "", label));
        mid.append(txt); row.append(less, mid, more);
        if (now !== def) row.classList.add("is-changed");
        row.title = k === "trDist" ? (ring ? { near: "4 m circle", normal: "6 m circle", far: "9 m circle" } : { near: "5 m away", normal: "8 m away", far: "12 m away" })[now] : tips[now];
        if (k === "trBots") botsRow = row;
        else out.push(row);
      }
      botsSlot.replaceChildren(...(botsRow ? [botsRow] : [emptyCard(p.count ? String(p.count) : "—", "Bots")]));
      extra.append(...(out.length ? out : [emptyCard("Classic", "Tracking")]));
      root.querySelector(".es-ml-gun")?.replaceChildren(emptyCard("No weapon", "Tracking drill")); // no gun in these drills
      root.querySelector(".es-ml-guns")?.remove();
      root.querySelector(".es-ml-rank")?.replaceChildren(emptyCard("Off", "Bots don't shoot")); // the bot doesn't shoot (keep the card slot)
      return;
    }
    const picks = window.__aimRushPicks?.get(g.code);
    if (picks) {
      if (exLabel) exLabel.textContent = "Mirror";
      if (exEm) exEm.textContent = "Bots";
      const sw = btn("es-ml-flag", undefined, "mirror");
      sw.setAttribute("role", "switch"); sw.setAttribute("aria-checked", String(picks.mirror)); sw.setAttribute("aria-label", "Mirror");
      sw.title = "Bots copy your moves, aim and shots. The rank does nothing then.";
      sw.append(el("b", "", picks.mirror ? "On" : "Off"), el("small", "", "Mirror"));
      extra.append(sw);
    } else {
      if (exLabel) exLabel.textContent = "Profile";
      if (exEm) exEm.textContent = "—";
      extra.append(emptyCard("Fixed", "No extra settings"));
    }
    // Bots column: controls() already drew the real stepper / version row; otherwise show the drill's fixed count.
    if (!botsSlot.firstElementChild) botsSlot.append(p.count ? emptyCard(String(p.count), p.people ? (p.count === 1 ? "Bot" : "Bots") : (p.count === 1 ? "Target" : "Targets")) : emptyCard("—", "Targets"));
  }

  // Sentences that point at the old card ("Pick the rank ... on the card.", "Same spots as the Hard version.") don't fit here.
  const desc = (v) => (v.desc || "").replace(/\s*Pick the rank[^.]*on the card\./, "").replace(/^\s*Same spots as the \w+ version\.\s*/, "").trim();

  // ---- The flat map (drill-plan.js gives the spots in metres, aim-maps/<map>.minimap.json turns them into picture pixels) ----
  const plans = new Map(), minimaps = new Map(); // value, or a promise while loading
  const getJson = async (url) => { const r = await fetch(url, { cache: "no-store" }); if (!r.ok) throw new Error(`HTTP ${r.status}`); return r.json(); };
  function planOf(code) {
    const have = plans.get(code);
    if (have !== undefined) return have instanceof Promise ? null : have;
    plans.set(code, (async () => {
      let p = null;
      try {
        p = await getJson(`/api/local/drill-plan?code=${encodeURIComponent(code)}`);
        if (p.error) p = null;
        if (p && p.map && !minimaps.has(p.map)) {
          const info = await getJson(`/aim-maps/${p.map}.minimap.json`);
          const img = new Image();
          img.src = `/aim-maps/${p.map}.minimap.png`;
          await img.decode();
          minimaps.set(p.map, { t: info.transform, src: img.src, w: 1000, h: (1000 * img.naturalHeight) / img.naturalWidth });
        }
      } catch (err) { console.warn("match lobby: no drill map", code, err.message); if (p && p.map && !minimaps.has(p.map)) p = null; }
      plans.set(code, p);
      if (root && sel()?.code === code) paintPlan();
    })());
    return null;
  }

  const NS = "http://www.w3.org/2000/svg";
  const shape = (tag, at) => { const e = document.createElementNS(NS, tag); for (const k in at) e.setAttribute(k, at[k]); return e; };
  function paintPlan() {
    if (S.map === PL) return; // playlist-v3: playlist.js owns the stage
    const box = root.querySelector(".es-ml-plan"), g = sel();
    if (!g) { box.replaceChildren(); return; }
    const p = planOf(g.code);
    paintIntel(g, p);
    paintGuns(g, p);
    paintTweaks(g, p);
    if (plans.get(g.code) instanceof Promise) return; // keep the last map until this one is here
    if (!p) { box.replaceChildren(); return; }
    const svg = drawPlan(p, box.clientWidth, box.clientHeight, full);
    if (svg) box.replaceChildren(svg); else box.replaceChildren();
  }
  // plan-share-v1: the drawing on its own, so playlist.js can draw the same flat maps (window.__aimLobby.plan)
  function drawPlan(p, bw, bh, full) {
    const pw = Math.max(200, bw), ph = Math.max(150, bh), asp = pw / ph;
    const mm = p.map ? minimaps.get(p.map) : null, per = mm ? Math.abs(mm.t.scaleU) * mm.w : 10;
    const X = (x) => (mm ? (x * mm.t.scaleU + mm.t.offsetU) * mm.w : x * 10), Y = (z) => (mm ? (z * mm.t.scaleV + mm.t.offsetV) * mm.h : z * 10);
    const pts = [...p.bots.flat(), ...p.starts].map((q) => [X(q[0]), Y(q[1])]);
    for (const q of p.floor || []) pts.push([X(q[0]), Y(q[1])]);
    for (const b of p.boxes) pts.push([X(b[0] - b[2] / 2), Y(b[1] - b[3] / 2)], [X(b[0] + b[2] / 2), Y(b[1] + b[3] / 2)]);
    const whole = mm && (full || !p.bots.length);
    let x0 = Infinity, x1 = -Infinity, y0 = Infinity, y1 = -Infinity;
    for (const [x, y] of pts) { x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y); }
    if (whole) { x0 = 0; y0 = 0; x1 = mm.w; y1 = mm.h; }
    if (!(x1 >= x0)) return null;
    const pad = (mm ? 8 : 3) * (whole ? 0 : per);
    x0 -= pad; x1 += pad; y0 -= pad; y1 += pad;
    const viewW = Math.max(x1 - x0, (y1 - y0) * asp, (mm ? 44 : 20) * per) * 1.08, h = viewW / asp, u = viewW / pw, L = (x0 + x1) / 2 - viewW / 2, Tp = (y0 + y1) / 2 - h / 2;
    const svg = shape("svg", { viewBox: [L, Tp, viewW, h].map((n) => n.toFixed(1)).join(" "), role: "img", "aria-label": "Where you start and where the bots are" });
    if (mm) svg.append(shape("image", { href: mm.src, x: 0, y: 0, width: mm.w, height: mm.h, filter: "url(#es-ml-flat)" }));
    // arena-plan-v1: arenas without a minimap, in the minimaps' colours: floor, thick wall lines, thin crate lines.
    const FLOOR = "#211d33", WALL = "#6f63a0", THIN = "#574d80", VOID = "#0c0a13", thick = (u * 4.5).toFixed(2), thin = (u * 1.8).toFixed(2);
    if (p.floor && p.floor.length > 2) svg.append(shape("polygon", { points: p.floor.map((q) => `${X(q[0])},${Y(q[1])}`).join(" "), fill: FLOOR, stroke: WALL, "stroke-width": thick, "stroke-linejoin": "round" }));
    (p.holes || []).forEach((r, i) => svg.append(shape("rect", { x: X(r[0]), y: Y(r[1]), width: (r[2] - r[0]) * per, height: (r[3] - r[1]) * per, fill: i % 2 ? FLOOR : VOID, stroke: WALL, "stroke-width": thick })));
    for (const b of p.boxes) {
      const line = Math.min(b[2], b[3]) < 0.7, solid = !line && Math.max(b[2], b[3]) >= 8; // a wall, or a long block
      svg.append(shape("rect", { x: X(b[0]) - (b[2] * per) / 2, y: Y(b[1]) - (b[3] * per) / 2, width: b[2] * per, height: b[3] * per, fill: line ? WALL : solid ? VOID : FLOOR, stroke: line || solid ? WALL : THIN,
        "stroke-width": solid ? thick : line ? thin : thin, transform: `rotate(${((-b[4] * 180) / Math.PI).toFixed(1)} ${X(b[0])} ${Y(b[1])})` }));
    }
    const many = p.spots > p.count, at = (q) => `${X(q[0]).toFixed(1)},${Y(q[1]).toFixed(1)}`;
    for (const b of p.bots) if (b.length > 1) svg.append(shape("polyline", { points: b.map(at).join(" "), fill: "none", stroke: "#a78bfa", "stroke-opacity": many ? 0.35 : 0.6, "stroke-width": (u * 1.6).toFixed(2), "stroke-linejoin": "round", "stroke-dasharray": (u * 3).toFixed(2) + " " + (u * 2.4).toFixed(2) }));
    for (const b of p.bots) svg.append(shape("circle", { cx: X(b[0][0]).toFixed(1), cy: Y(b[0][1]).toFixed(1), r: (u * (whole ? 4 : 5.5)).toFixed(2), fill: "#c4b5fd" }));
    for (const q of p.starts) svg.append(shape("path", { d: "M0-11 8.5 8.5 0 4.2-8.5 8.5Z", fill: "#fff", transform: `translate(${at(q).replace(",", " ")}) rotate(${((-q[2] * 180) / Math.PI).toFixed(1)}) scale(${(whole ? u * 0.8 : u).toFixed(3)})` }));
    return svg;
  }
  async function planSvg(code, w, h, whole) { // plan-share-v1
    planOf(code); const have = plans.get(code); const p = have instanceof Promise ? (await have, plans.get(code)) : have;
    return p ? drawPlan(p, w, h, !!whole) : null;
  }

  // row-icons-v1: the row's tools are icons; the word shows on hover.
  const ICONS = {
    out: '<circle cx="10.5" cy="10.5" r="6.5"/><path d="M15.5 15.5 21 21M7.5 10.5h6"/>',
    in: '<circle cx="10.5" cy="10.5" r="6.5"/><path d="M15.5 15.5 21 21M7.5 10.5h6M10.5 7.5v6"/>',
    fav: '<path d="M18 21l-6-4.6L6 21V4.5h12z"/>', stats: '<path d="M4 20h16M6.5 16v-5M12 16V5M17.5 16V9"/>', rename: '<path d="M4 20h4L19 9l-4-4L4 16zM13 7l4 4"/>',
    pl: '<path d="M4 6h12M4 11h12M4 16h7M15 15h6M18 12v6"/>', // playlist-v1: Add to playlist
  };
  function tool(act, icon, label, on) {
    const b = btn(`es-ml-tool${on ? " on" : ""}`, undefined, act);
    b.setAttribute("aria-label", label);
    if (act === "fav") b.setAttribute("aria-pressed", String(!!on));
    b.innerHTML = `<svg viewBox="0 0 24 24" aria-hidden="true">${ICONS[icon]}</svg>`;
    b.append(el("span", "tip", label));
    return b;
  }

  // entry-scene-v1: one compact vertical row per real fact from the drill plan / settings.
  const ROWIC = {
    Targets: '<circle cx="12" cy="12" r="7"/><circle cx="12" cy="12" r="2"/>',
    Aggro: '<path d="M12 3l9 9-9 9-9-9z"/><circle cx="12" cy="12" r="2"/>',
    AtOnce: '<rect x="4" y="4" width="7" height="7" rx="1"/><rect x="13" y="13" width="7" height="7" rx="1"/>',
    Movement: '<path d="M4 12h14M13 6l6 6-6 6"/>',
    Hitbox: '<circle cx="12" cy="12" r="7"/><path d="M12 5v14M5 12h14"/>',
    Limit: '<circle cx="12" cy="12" r="8"/><path d="M12 7v5l3 2"/>',
  };
  function paintIntel(g, p) {
    const grid = root.querySelector(".es-ml-intelgrid"), extra = root.querySelector(".es-ml-intelextra");
    const tools = root.querySelector(".es-ml-bptools"), bctl = root.querySelector(".es-ml-bpctl");
    if (!tools || !bctl || !grid || !extra) return;
    if (!g) { grid.replaceChildren(); extra.replaceChildren(); extra.hidden = true; tools.replaceChildren(); bctl.replaceChildren(); return; }
    const bots = window.__aimRushPicks?.get(g.code), t = tweakOf(g.code), track = trackCodes.get(g.code);
    const cells = [];
    if (p && p.spots) {
      const n = bots ? bots.bots : p.count, word = p.people ? ["bot", "bots"] : ["target", "targets"];
      cells.push(["Targets", "Targets", n === 1 ? `1 ${word[0]}` : `${n} ${word[1]}`]);
      const state = rank.cards?.get(g.code), ranks = rank.ranks;
      if (state?.eligible && ranks && !track) {
        const r = ranks[Math.max(0, ranks.findIndex((x) => x.id === state.rank))];
        const agg = bots && bots.mirror ? "Copies you" : r.id === "off" ? "Passive" : r.reaction ? `${r.name} · ${((r.reaction[0] + r.reaction[1]) / 2).toFixed(2)}s` : r.name;
        cells.push(["Aggro", "Aggro", agg]);
      } else if (track) cells.push(["Aggro", "Aggro", "Passive"]);
      if (p.spots > p.count && !bots) cells.push(["AtOnce", "At once", String(p.count)]);
      if (track) {
        const m = TRACK_ROWS[2][2].find((x) => x[0] === (t?.trMove || "stopgo"));
        cells.push(["Movement", "Movement", m ? m[1] : "Stop-go"]);
      } else cells.push(["Movement", "Movement", p.moving ? "Moving" : "Static"]);
    }
    if (/^Aim (Rush|Reflex)$/.test(g.v.map)) cells.push(["Hitbox", "Hitbox", t?.heads ? "Headshots only" : "Body + head"]);
    if (p && (p.seconds || t?.seconds)) cells.push(["Limit", "Time limit", sayLen(t?.seconds || p.seconds)]);
    grid.replaceChildren(...cells.slice(0, 6).map(([key, k, v]) => {
      const c = el("div", "es-ml-icell"), ic = el("i", "es-ml-ii");
      ic.innerHTML = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${ROWIC[key] || ROWIC.Targets}</svg>`;
      c.append(ic, el("span", "es-ml-ik", k), el("b", "es-ml-iv", v));
      return c;
    }));
    const more = [];
    if (g.v.best) { const b = el("span", "best"); b.append(el("span", "", "Best"), el("b", "", g.v.best)); more.push(b); }
    const played = window.__aimHours?.get().codes?.[g.code]; // hours-played-v1
    if (played >= 60) { const b = el("span", "best"); b.append(el("span", "", "Played"), el("b", "", window.__aimHours.say(played))); more.push(b); }
    extra.replaceChildren(...more);
    extra.hidden = !more.length;
    // whole-map toggle lives at the blueprint's bottom right; the rest sit in the header
    const whole = p && p.map && p.bots.length ? full ? tool("whole", "in", "Zoom in") : tool("whole", "out", "Whole map") : null;
    bctl.replaceChildren(...(whole ? [whole] : []));
    const items = [tool("fav", "fav", g.fav ? "Favorited" : "Favorite", g.fav), tool("stats", "stats", "Stats")];
    if (window.__aimPlaylist) items.push(tool("addpl", "pl", "Add to playlist"));
    if (rank.cards?.get(g.code)?.renamable) items.push(tool("rename", "rename", "Rename"));
    const had = tools.contains(document.activeElement) && document.activeElement.dataset.act;
    tools.replaceChildren(...items);
    if (had) tools.querySelector(`[data-act="${had}"]`)?.focus({ preventScroll: true });
  }

  function groupName(tag, g) {
    const title = el(tag, "", g.name);
    if (g.v.authored) title.setAttribute("data-aim-no-translate", "");
    return title;
  }

  // lobby-concept-v1: the warmup-playlist strip and the two launch buttons in the dock.
  function launch(g) {
    const box = el("div", "es-ml-launch"), col = el("div", "es-ml-plcol"), head = el("div", "es-ml-plhead");
    const name = btn("es-ml-plname", "Playlist", "pls");
    let lists = [], selId = "";
    try { lists = JSON.parse(localStorage.getItem("es-playlists-v1") || "[]"); selId = JSON.parse(localStorage.getItem("es-playlist-sel-v1") || '""'); } catch {}
    if (!Array.isArray(lists)) lists = [];
    const p = lists.find((x) => x.id === selId) || lists[0], items = p && Array.isArray(p.items) ? p.items : [];
    if (p) name.textContent = p.name;
    head.append(name);
    if (p) head.append(el("span", "es-ml-plcount", `(${items.length})`), el("span", "es-ml-pldash", "—"));
    const chips = el("div", "es-ml-plchips");
    if (p && items.length) {
      for (const it of items.slice(0, 4)) {
        const d = groups.find((x) => x.vers.some((v) => v.code === it.code)) || window.__aimLobby?.drills().find((x) => x.code === it.code || x.codes.includes(it.code));
        const chip = btn("es-ml-plchip", undefined, "pls");
        chip.append(el("span", "", d?.name || "Missing drill"), el("small", "", `${it.rounds || 1}×`));
        chip.title = d ? `${d.name} · ${it.rounds || 1} rounds` : it.code;
        chips.append(chip);
      }
      if (items.length > 4) chips.append(el("span", "es-ml-plmore", `+${items.length - 4}`));
    } else chips.append(btn("es-ml-plchip is-empty", "+ New playlist", "pls"));
    // entry-scene-v1: queued-rounds progress track (the playlist's real items; nothing is done until launch)
    const rounds = items.reduce((n, it) => n + Math.max(1, Number(it.rounds) || 1), 0);
    const prog = el("div", "es-ml-plprog"), stat = el("span", "es-ml-plstat", items.length ? `Ready · 0 / ${rounds} ${rounds === 1 ? "round" : "rounds"}` : "No rounds queued");
    const track = el("div", "es-ml-pltrack");
    if (items.length) items.slice(0, 24).forEach((it, i) => { const seg = el("i", i === 0 ? "is-next" : ""); seg.title = `Queued item ${i + 1}${it.rounds > 1 ? ` · ${it.rounds} rounds` : ""}`; track.append(seg); });
    else track.append(el("i", "is-empty"));
    prog.append(stat, track);
    col.append(head, chips, prog);
    const acts = el("div", "es-ml-launchacts");
    acts.append(btn("es-ml-queue", "+ Queue to Playlist", "addpl"));
    const go = btn("es-ml-go", undefined, "start"), copy = el("span", "es-ml-gocopy");
    copy.append(el("b", "", "Start training"), el("small", "", "(Enter)"));
    const play = el("span", "es-ml-playic"); play.setAttribute("aria-hidden", "true");
    go.append(play, copy);
    acts.append(go);
    box.append(col, acts);
    return box;
  }

  function paintStage() {
    if (S.map === PL) { PLX().stage(root.querySelector(".es-ml-plan"), root.querySelector(".es-ml-foot")); paintBoards(null); return; } // playlist-v3
    const head = root.querySelector(".es-ml-bphead"), foot = root.querySelector(".es-ml-foot"), g = sel();
    if (!g) { head.replaceChildren(); foot.replaceChildren(); root.querySelector(".es-ml-plan").replaceChildren(); paintIntel(null); paintBoards(null); return; }
    // blueprint header: title + stars + scenario details line + briefing badge
    const row = el("div", "es-ml-bptitlerow"), title = groupName("h1", g);
    title.title = desc(g.v);
    row.append(title, stars(g.v.level, "is-bp"));
    const sub = el("div", "es-ml-bpsub", `SCENARIO DETAILS // ${(g.v.map || "RANGE").toUpperCase()} // ${(g.v.type || "DRILL").toUpperCase()}`);
    if (g.v.map === MINE && desc(g.v)) sub.textContent += ` // ${desc(g.v)}`;
    sub.title = desc(g.v) || sub.textContent;
    const badge = el("span", "es-ml-bpbadge", `BRIEFING // ${(g.v.type || "SCENARIO").toUpperCase()}`);
    head.replaceChildren(row, sub, badge, el("div", "es-ml-bptools es-ml-tools"));
    // entry-scene-v1: the FPP scenario preview window shows this drill's real map art
    const pip = root.querySelector(".es-ml-pip");
    if (pip) {
      const art = g.v.src || mapArt(mapKey(g.v)) || "", img = pip.querySelector("img");
      pip.classList.toggle("is-empty", !art);
      if (art) { const src = pick(art); if (img.getAttribute("src") !== src) img.src = src; img.hidden = false; }
      else { img.removeAttribute("src"); img.hidden = true; }
      pip.querySelector("b").textContent = g.v.type === "Tracking" ? "TRK" : "FPP";
      pip.title = `${g.v.map || "Scenario"} ${g.v.type || ""} preview`.trim();
    }
    controls(g); // fills the BOT RANK / BOTS slots; WEAPON / settings are filled by paintPlan
    foot.replaceChildren(launch(g));
    paintPlan();
    paintBoards(g);
  }

  function paint(keep = true) {
    if (!root) return;
    const list = root.querySelector(".es-ml-list"), top = keep ? list.scrollTop : 0;
    const plx = keep ? root.querySelector(".es-plx") : null, plxTop = plx ? plx.scrollTop : 0;
    paintFilters();
    paintList();
    list.scrollTop = top;
    paintStage();
    if (keep && plxTop) {
      const nextPlx = root.querySelector(".es-plx");
      if (nextPlx) nextPlx.scrollTop = plxTop;
    }
  }

  // ---- Actions ----
  const SHOWN = 20; // runs in the chart
  function runsOf(g) {
    let all = [];
    try { all = JSON.parse(localStorage.getItem("al-workshop-runs-v1") || "[]"); } catch {}
    const timed = /^s/i.test(g.v.unit || "");
    return { timed, runs: (Array.isArray(all) ? all : []).filter((r) => r && r.shareCode === g.code && !r.deletedAt && (timed ? r.end === "cleared" && num(r.seconds) : num(r.score))).sort((a, b) => a.createdAt - b.createdAt) };
  }
  const num = (n) => typeof n === "number" && Number.isFinite(n);
  function chart(runs, timed, bestAll) {
    const W = 520, H = 320, L = 12, R = W - 12, top = 44, low = 262;
    const val = (r) => (timed ? r.seconds : r.score), say = (n) => (timed ? `${n.toFixed(1)}s` : Math.round(n).toLocaleString("en-US"));
    const list = runs.slice(-SHOWN), vals = list.map(val), max = Math.max(...vals, bestAll), min = timed ? Math.min(...vals, bestAll) : 0;
    const X = (i) => (list.length === 1 ? W / 2 : L + (i * (R - L)) / (list.length - 1)), span = max - min || 1;
    const Y = (n) => (timed ? top + ((n - min) / span) * (low - top) : low - ((n - min) / span) * (low - top)); // better is always higher
    const svg = shape("svg", { viewBox: `0 0 ${W} ${H}`, role: "img" });
    const label = (x, y, txt, anchor, cls) => { const t = shape("text", { x, y, "text-anchor": anchor, class: cls || "" }); t.textContent = txt; return t; };
    svg.append(shape("path", { d: `M0 ${Y(bestAll)}H${W}`, stroke: "#3a404b", "stroke-dasharray": "2 5" }), label(W, 18, say(bestAll), "end", "hi"), label(W - say(bestAll).length * 9 - 8, 18, "Best", "end"));
    if (list.length > 1) svg.append(shape("polyline", { points: vals.map((n, i) => `${X(i).toFixed(1)},${Y(n).toFixed(1)}`).join(" "), fill: "none", stroke: "#eceef1", "stroke-width": 2, "stroke-linejoin": "round" }));
    list.forEach((r, i) => {
      const n = vals[i], best = n === bestAll, x = X(i), y = Y(n), g = shape("g", { class: "pt" });
      g.append(shape("circle", { cx: x, cy: y, r: 13, fill: "transparent" }), shape("circle", { cx: x, cy: y, r: list.length > 12 ? 4 : 5, fill: best ? "#c4b5fd" : "#1c1928", stroke: best ? "#c4b5fd" : "#eceef1", "stroke-width": 2 }),
        label(Math.min(R - 22, Math.max(L + 22, x)), y < top + 60 ? y + 27 : y - 15, say(n), "middle", "tip"));
      svg.append(g);
    });
    if (list.length > 1) svg.append(label(0, H - 8, "Oldest", "start"), label(W, H - 8, "Latest", "end"));
    return svg;
  }
  // ---- right column: a real global/local board and the performance lab (lobby-board-v1) ----
  let boardCode = "", boardData = null, boardState = "idle";
  let lbTab = store.get("es-ml-lbtab", "global") === "local" ? "local" : "global";
  const isNum = (v) => typeof v === "number" && Number.isFinite(v);
  const fmtNum = (v) => isNum(v) ? Math.round(v).toLocaleString("en-US") : "—";
  const boardNote = (txt) => el("div", "es-ml-lbnote", txt);

  function boardRow(r, timed) {
    const row = el("div", `es-ml-lbrow${r.mine ? " you" : ""}${r.rank === 1 ? " is-first" : ""}`);
    const rk = el("span", "es-ml-lbrk", r.rank === 1 ? "♛" : String(r.rank ?? "—"));
    const who = el("span", "es-ml-lbplayer"), nm = el("span", "es-ml-lbname", r.mine ? "You" : r.name || "Player");
    who.append(nm);
    if (r.mine) who.append(el("span", "es-ml-you", "YOU"));
    row.append(rk, who, el("span", "es-ml-lbsc", timed && isNum(r.seconds) ? `${r.seconds.toFixed(2)}s` : fmtNum(r.score)),
      el("span", "es-ml-lbac", isNum(r.accuracy) ? `${r.accuracy.toFixed(1)}%` : "—"));
    row.title = `${nm.textContent} · rank #${r.rank ?? "—"}${isNum(r.seconds) ? ` · ${r.seconds.toFixed(2)} s` : ""}`;
    return row;
  }
  function fetchBoard(code) {
    const api = window.__aimDesktop?.workshop;
    if (!api?.scores) { boardState = "offline"; paintBoards(sel()); return; }
    boardState = "loading";
    api.scores(code, { limit: 12 }).then((data) => {
      if (boardCode !== code) return;
      boardData = data && typeof data === "object" ? data : null;
      boardState = boardData?.failed ? "error" : boardData?.top?.length ? "ready" : "empty";
      paintBoards(sel());
    }).catch(() => { if (boardCode !== code) return; boardData = null; boardState = "error"; paintBoards(sel()); });
  }
  function renderBoard(lb, g) {
    if (lbTab === "local") {
      const { runs, timed } = runsOf(g);
      const list = runs.slice().sort((a, b) => timed ? a.seconds - b.seconds : (b.score || 0) - (a.score || 0)).slice(0, 5);
      if (!list.length) { lb.replaceChildren(boardNote("No local runs yet — play a round on this drill to start your board.")); return; }
      lb.replaceChildren(...list.map((r, i) => boardRow({ rank: i + 1, mine: true, name: "You", score: r.score, seconds: r.seconds, accuracy: r.accuracy }, timed)));
      return;
    }
    if (boardCode !== g.code) { boardCode = g.code; boardData = null; fetchBoard(g.code); }
    if (boardState === "loading" || boardState === "idle") {
      lb.replaceChildren(...Array.from({ length: 5 }, () => el("div", "es-ml-lbrow is-skeleton")));
      return;
    }
    if (boardState === "offline") { lb.replaceChildren(boardNote("The global board needs the desktop app. Open openVaim from the app to see it.")); return; }
    if (boardState === "error") { lb.replaceChildren(boardNote("Leaderboard unavailable right now. Check your connection and try again.")); return; }
    const top = (boardData?.top || []).slice(0, 5);
    if (!top.length) { lb.replaceChildren(boardNote("No scores yet — be the first to set a record on this drill.")); return; }
    if (boardData.me && !top.some((r) => r.mine)) { if (top.length >= 5) top.pop(); top.push(boardData.me); }
    lb.replaceChildren(...top.map((r) => boardRow(r, false)));
  }
  function labEmpty() {
    const box = el("div", "es-ml-labempty");
    box.append(el("span", "es-ml-labcross", "⊕"), el("span", "", "Play a round on this drill to unlock your performance lab."));
    return box;
  }
  function metric(title, readout, svg) {
    const box = el("div", "es-ml-sub"), head = el("div", "es-ml-smhead"), viz = el("div", "es-ml-smviz");
    head.append(el("span", "es-ml-smtitle", title), el("span", "es-ml-smread", readout));
    viz.append(svg);
    box.append(head, viz);
    return box;
  }
  function paintLab(lab, g) {
    const { runs } = runsOf(g);
    if (!runs.length) { lab.replaceChildren(labEmpty()); return; }
    const avg = (k) => { const v = runs.map((r) => Number(r[k])).filter(isNum); return v.length ? v.reduce((a, b) => a + b, 0) / v.length : null; };
    const acc = avg("accuracy"), rt = avg("avgKillTime"), fs = avg("firstShotHitRate");
    const hsRuns = runs.filter((r) => isNum(r.headshots) && isNum(r.humanoidHits) && r.humanoidHits > 0);
    const hs = hsRuns.length ? hsRuns.reduce((n, r) => n + r.headshots, 0) / hsRuns.reduce((n, r) => n + r.humanoidHits, 0) * 100 : null;
    // 1. hit rate gauge
    const g1 = shape("svg", { viewBox: "0 0 110 76", "aria-hidden": "true" }), pct = Math.max(0, Math.min(100, acc || 0));
    g1.append(shape("circle", { cx: 55, cy: 38, r: 27, fill: "none", stroke: "rgba(255,255,255,.1)", "stroke-width": 7 }),
      shape("circle", { cx: 55, cy: 38, r: 27, fill: "none", stroke: "#a78bfa", "stroke-width": 7, "stroke-linecap": "round", "stroke-dasharray": `${(pct * 169.6 / 100).toFixed(1)} 169.6`, transform: "rotate(-90 55 38)" }));
    const gv = shape("text", { x: 55, y: 42, "text-anchor": "middle", fill: "#f4f4f8", "font-size": "13", "font-weight": "700" }); gv.textContent = `${Math.round(pct)}%`; g1.append(gv);
    // 2. reaction-time bars from the last runs
    const rtVals = runs.slice(-8).map((r) => isNum(r.avgKillTime) ? r.avgKillTime : 0), mx = Math.max(1, ...rtVals);
    const g2 = shape("svg", { viewBox: "0 0 112 64", "aria-hidden": "true" });
    rtVals.forEach((v, i) => g2.append(shape("rect", { x: 5 + i * 13, y: 58 - (v / mx) * 50, width: 8, height: Math.max(2, (v / mx) * 50), rx: 2, fill: i === rtVals.length - 1 ? "#c4b5fd" : "#7c5bc4" })));
    // 3. shot dispersion: one dot per run, angle by order and radius by that run's accuracy
    const g3 = shape("svg", { viewBox: "0 0 110 76", "aria-hidden": "true" });
    g3.append(shape("circle", { cx: 55, cy: 38, r: 30, fill: "none", stroke: "rgba(255,255,255,.1)" }), shape("circle", { cx: 55, cy: 38, r: 18, fill: "none", stroke: "rgba(255,255,255,.08)" }),
      shape("circle", { cx: 55, cy: 38, r: 8, fill: "rgba(167,139,250,.14)", stroke: "rgba(167,139,250,.5)" }));
    runs.slice(-12).forEach((r, i) => {
      const a = i * 137.5 * Math.PI / 180, rad = 4 + (1 - Math.min(1, (r.accuracy || 0) / 100)) * 24;
      const dot = shape("circle", { cx: (55 + Math.cos(a) * rad).toFixed(1), cy: (38 + Math.sin(a) * rad).toFixed(1), r: 2, fill: "#c4b5fd" });
      const tip = shape("title"); tip.textContent = `Run ${i + 1} · accuracy ${isNum(r.accuracy) ? r.accuracy.toFixed(1) + "%" : "—"}`; dot.append(tip); g3.append(dot);
    });
    // 4. consistency waveform from the accuracy values
    const accs = runs.slice(-10).map((r) => isNum(r.accuracy) ? r.accuracy : 0), lo = Math.min(...accs), hi = Math.max(...accs), span = hi - lo || 1;
    const g4 = shape("svg", { viewBox: "0 0 116 64", "aria-hidden": "true" });
    g4.append(shape("polyline", { points: accs.map((v, i) => `${(4 + i * (108 / Math.max(1, accs.length - 1))).toFixed(1)},${(56 - ((v - lo) / span) * 46).toFixed(1)}`).join(" "), fill: "none", stroke: "#a78bfa", "stroke-width": 2, "stroke-linejoin": "round" }));
    const mean = accs.reduce((a, b) => a + b, 0) / accs.length, sd = Math.sqrt(accs.reduce((a, b) => a + (b - mean) ** 2, 0) / accs.length);
    lab.replaceChildren(
      metric("Hit rate", isNum(acc) ? `${acc.toFixed(1)}%` : "—", g1),
      metric("Reaction time", isNum(rt) ? `${Math.round(rt)}ms` : "—", g2),
      metric("Shot dispersion", isNum(hs) ? `${Math.round(hs)}% HS` : isNum(fs) ? `${Math.round(fs)}% first` : "—", g3),
      metric("Consistency", `${Math.max(0, 100 - sd).toFixed(1)}%`, g4)
    );
  }
  function paintBoards(g) {
    const lb = root?.querySelector(".es-ml-lbbody"), lab = root?.querySelector(".es-ml-labbod");
    if (!lb || !lab) return;
    for (const b of root.querySelectorAll(".es-ml-seg button")) {
      const on = b.dataset.val === lbTab;
      b.classList.toggle("on", on); b.setAttribute("aria-pressed", String(on));
    }
    const title = root.querySelector(".es-ml-lb .es-ml-phead h2");
    if (title) title.textContent = lbTab === "local" ? "Local Leaderboard" : "Global Leaderboard";
    const full = root.querySelector(".es-ml-lbfoot button");
    if (full) full.disabled = !g;
    if (!g) { lb.replaceChildren(boardNote("Pick a drill to see its board.")); lab.replaceChildren(labEmpty()); return; }
    renderBoard(lb, g);
    paintLab(lab, g);
  }

  function stats(g) {
    document.querySelector(".es-ml-stats")?.remove();
    const { runs, timed } = runsOf(g), from = document.activeElement;
    const wrap = el("div", "es-ml-stats"), pan = el("div", "pan"), x = el("button", "x", "✕");
    wrap.setAttribute("role", "dialog"); wrap.setAttribute("aria-modal", "true"); wrap.setAttribute("aria-label", "Stats");
    x.setAttribute("aria-label", "Close");
    const shownRuns = Math.min(SHOWN, runs.length);
    const played = window.__aimHours?.get().codes?.[g.code] || 0; // hours-played-v1
    const sub = !runs.length ? "No runs yet" : shownRuns === 1 ? "1 run" : `Last ${shownRuns} runs`;
    pan.append(groupName("h2", g), el("p", "", played >= 60 ? `${sub} · ${window.__aimHours.say(played)} played` : sub), x);
    if (runs.length) { const vals = runs.map((r) => (timed ? r.seconds : r.score)); pan.append(chart(runs, timed, timed ? Math.min(...vals) : Math.max(...vals))); }
    wrap.append(pan);
    const close = () => { wrap.remove(); document.removeEventListener("keydown", keys, true); from?.focus?.({ preventScroll: true }); };
    const keys = (e) => { if (!wrap.isConnected) { document.removeEventListener("keydown", keys, true); return; } if (e.key === "Escape") { e.preventDefault(); e.stopPropagation(); close(); } };
    document.addEventListener("keydown", keys, true);
    wrap.addEventListener("click", (e) => { if (e.target === wrap || e.target === x) close(); e.stopPropagation(); });
    root.append(wrap);
    x.focus({ preventScroll: true });
  }

  function rename(g) {
    const h1 = root.querySelector(".es-ml-bphead h1, .es-ml-foot h1");
    if (!h1) return;
    const input = el("input", "es-ml-name");
    input.value = g.v.full;
    input.maxLength = 55;
    input.spellcheck = false;
    h1.replaceWith(input);
    input.focus(); input.select();
    let done = false;
    const finish = async (ok) => {
      if (done) return;
      done = true;
      const name = input.value.replace(/\s+/g, " ").trim();
      if (ok && name && name !== g.v.full) {
        const pair = !g.explore && g.vers.length > 1;
        let err = "";
        for (const code of pair ? g.vers.map((x) => x.code) : [g.code]) {
          const pre = { 1: "Easy-", 3: "Hard-" }[byCode.get(code).level];
          err = err || (await window.__aimEnemyRank.rename(code, pair && pre ? pre + name : name));
        }
        if (err) { done = false; input.title = err; input.classList.add("is-bad"); input.focus(); return; }
      }
      input.remove(); // sync() waits while the box is open
      signature = "";
      sync();
    };
    input.addEventListener("keydown", (e) => { e.stopPropagation(); if (e.key === "Enter") finish(true); if (e.key === "Escape") finish(false); });
    input.addEventListener("blur", () => finish(true));
  }

  function act(b) {
    const { act: a, val } = b.dataset, g = sel();
    if (a === "intro") { // the tty mark replays the drill-library boot intro
      if (window.__aimBoot?.isActive()) return;
      if (menu) { menu = ""; paintFilters(); }
      window.__aimBoot?.play();
      return;
    }
    const had = menu;
    if (a !== "menu") menu = "";
    if (a === "create") return location.assign("/studio/");
    // entry-scene-v1: the three tactical stage buttons (Focus cycles the real type filter, Grid toggles the blueprint grid, Reset clears filters)
    if (a === "grid") { gridOff = !gridOff; root.classList.toggle("is-nogrid", gridOff); store.set("es-ml-grid", !gridOff); return; }
    if (a === "reset") {
      S.map = S.type = S.only = S.q = S.sort = S.sel = ""; full = false; gridOff = false;
      root.classList.remove("is-nogrid", "is-gun");
      const inp = root.querySelector(".es-ml-search input"); if (inp) { inp.value = ""; inp.blur(); }
      save(); paint(false); return;
    }
    if (a === "focusmodes") {
      if (S.map === PL) return;
      const types = [...new Set(groups.filter((x) => !S.map || x.v.map === S.map).map((x) => x.v.type).filter(Boolean))];
      const list = ["", ...types], at = list.indexOf(S.type);
      S.type = list[(at + 1) % list.length] || "";
      S.sel = ""; save(); paint(false); return;
    }
    // playlist-v3: rows, New, and every button playlist.js puts in the stage (data-act="pl", data-val = what).
    if (a === "plpick") { PLX()?.select(val); root.querySelectorAll(".es-ml-row").forEach((r) => r.classList.toggle("on", r.dataset.val === val)); paintStage(); return; }
    if (a === "plnew") { PLX()?.create(); paint(); return; }
    if (a === "pl") { PLX()?.act(val, b); return; }
    if (a === "start" && S.map === PL) { PLX()?.play(); return; }
    if (a === "pls") { window.__aimLobby.showPlaylists(); return; } // launch dock: open the Playlists map
    if (a === "lbtab") { lbTab = val === "local" ? "local" : "global"; store.set("es-ml-lbtab", lbTab); paintBoards(sel()); return; }
    if (a === "fullboard") { if (g) window.__aimOpenLeaderboard?.(g.code); return; }
    if (a === "gun") {
      const p = planOf(g.code);
      menu = "gun";
      if (p) { setGun(g, p, val); paintGuns(g, p); root.querySelector(`.es-ml-guns [data-val="${val}"]:not(:disabled)`)?.focus({ preventScroll: true }); }
      return;
    }
    if (had === "gun" && a !== "menu") root.classList.remove("is-gun");
    if (a === "more") { moreMaps = !moreMaps; paintFilters(); return; }
    if (a === "menu") { menu = had === val ? "" : val; paintFilters(); if (menu === "map") root.querySelector(".es-ml-band.on")?.focus({ preventScroll: true }); return; }
    if (a === "pick") { S.sel = val; S.at[S.map] = val; full = false; save(); if (had) paintFilters(); root.querySelectorAll(".es-ml-row").forEach((r) => r.classList.toggle("on", r.dataset.val === val)); paintStage(); return; }
    // Picking a map: the picker slides away and the list shows that map (no leftover search or filter), with the drill
    // picked there last time, or its first one, ready on the right.
    if (a === "map") {
      S.map = val; S.type = S.only = S.q = ""; S.sel = S.at[val] || ""; full = false;
      root.querySelector(".es-ml-search input").value = "";
      paint(false);
      save();
      root.querySelector(".es-ml-row.on")?.scrollIntoView({ block: "nearest" });
      document.activeElement?.blur?.();
      return;
    }
    if (a === "type") { S.type = val; save(); return paint(false); }
    if (a === "sort") { S.sort = val; save(); return paint(false); }
    if (a === "only") { S.only = S.only === val ? "" : val; save(); return paint(false); }
    if (!g) return;
    if (a === "ver") { opened.delete(g.key); S.ver[g.key] = val; g.code = val; g.v = byCode.get(val); save(); return paint(); }
    if (a === "whole") { full = !full; return paintPlan(); }
    if (a === "start") { save(); cardOf(g.code)?.querySelector(".al-wk-split-go")?.click(); return; }
    if (a === "fav") { for (const code of g.fav ? g.vers.map((x) => x.code).filter((k) => byCode.get(k).fav) : [g.code]) cardOf(code)?.querySelector(".al-wk-fav")?.click(); return; } // sync() repaints when the card changes
    if (a === "stats") return stats(g);
    if (a === "addpl") return window.__aimPlaylist?.add(g.code, b); // playlist-v1
    if (a === "rename") return rename(g);
    if (a === "len") { const p = planOf(g.code), n = Number(val); setTweak(g.code, { seconds: p && n === p.seconds ? 0 : n }); return paintStage(); }
    if (a === "track") { const [k, v] = String(val).split(":"); setTweak(g.code, { [k]: v }); return paintStage(); } // tracking-settings-v1
    if (a === "heads") { const t = tweakOf(g.code); if (t) setTweak(g.code, { heads: !t.heads }); return paintStage(); }
    if (a === "rank") { window.__aimEnemyRank?.set(g.code, val); return paintStage(); }
    if (a === "bots") { const p = window.__aimRushPicks?.get(g.code); if (p) window.__aimRushPicks.change(g.code, { bots: p.bots + Number(val) }); return paintStage(); }
    if (a === "mirror") { const p = window.__aimRushPicks?.get(g.code); if (p) window.__aimRushPicks.change(g.code, { mirror: !p.mirror }); return paintStage(); }
  }

  function mount(view) {
    root = el("div", "es-ml");
    root.innerHTML = `<svg class="es-ml-defs" width="0" height="0" aria-hidden="true"><filter id="es-ml-flat" color-interpolation-filters="sRGB" x="0" y="0" width="1" height="1"><feColorMatrix type="saturate" values="0"/><feComponentTransfer><feFuncR type="discrete" tableValues=".13 .13 .13 .13 .14 .14 .17 .30 .48 .48"/><feFuncG type="discrete" tableValues=".11 .11 .11 .11 .12 .12 .15 .26 .42 .42"/><feFuncB type="discrete" tableValues=".19 .19 .19 .19 .20 .20 .25 .40 .68 .68"/></feComponentTransfer></filter></svg>
<i class="es-ml-frame" aria-hidden="true"><b class="t"></b><b class="r"></b><b class="b"></b><b class="l"></b></i>
<aside class="es-ml-side"><div class="es-ml-sidehead"><div class="es-ml-playhead"><h1 class="es-ml-playtitle">PLAY</h1><span class="es-ml-playsub"></span></div><span class="es-ml-drillcount"></span></div><button type="button" class="es-ml-banner" data-act="menu" data-val="map"></button><div class="es-ml-under"><label class="es-ml-search"><svg width="14" height="14" viewBox="0 0 14 14" fill="none" stroke="currentColor" stroke-width="1.6" aria-hidden="true"><circle cx="6" cy="6" r="4.4"/><path d="m9.4 9.4 4 4"/></svg><input type="text" placeholder="Search drills" aria-label="Search drills" spellcheck="false"></label><div class="es-ml-sort"></div></div><div class="es-ml-tabs"></div><div class="es-ml-mapchips"></div><div class="es-ml-list"></div><button type="button" class="es-ml-newdrill" data-act="create"><span class="es-ml-newleft"><span class="plus">+</span><span>New drill</span></span></button></aside>
<main class="es-ml-center">
  <section class="es-ml-stage">
    <div class="es-ml-blueprint-bg"></div><i class="es-ml-corner tl"></i><i class="es-ml-corner tr"></i><i class="es-ml-corner bl"></i><i class="es-ml-corner br"></i>
    <div class="es-ml-bphead"><div class="es-ml-bptitlerow"></div><div class="es-ml-bpsub"></div><span class="es-ml-bpbadge"></span><div class="es-ml-bptools es-ml-tools"></div></div>
    <div class="es-ml-plan"></div>
    <div class="es-ml-pip" aria-hidden="true"><div class="es-ml-piphead"><span>SCENARIO PREVIEW</span><b>FPP</b></div><div class="es-ml-pipview"><img alt="" draggable="false"><i class="es-ml-pipring"></i><i class="es-ml-pipdot"></i><span class="es-ml-piptag">REC</span></div></div>
    <div class="es-ml-intel"><div class="es-ml-intelhead">Scenario Intel // Bot Parameters</div><div class="es-ml-intelgrid"></div><div class="es-ml-intelextra" hidden></div><div class="es-ml-intelacts"><button type="button" data-act="focusmodes" title="Cycle the scenario type filter">Focus</button><button type="button" data-act="grid" title="Toggle the blueprint grid">Grid</button><button type="button" data-act="reset" title="Clear every filter and go back to All maps">Reset</button></div></div>
    <div class="es-ml-bpctl"></div>
  </section>
  <section class="es-ml-zconfig">
    <section class="es-ml-cfg is-weapon"><div class="es-ml-cfgtop"><span>Weapon</span><em>Change</em></div><div class="es-ml-gun es-ml-cfgbody"></div></section>
    <section class="es-ml-cfg is-rank"><div class="es-ml-cfgtop"><span>Bot rank</span><em>Cycle</em></div><div class="es-ml-rank es-ml-cfgbody"></div></section>
    <section class="es-ml-cfg is-duration"><div class="es-ml-cfgtop"><span>Duration</span><em>Round</em></div><div class="es-ml-duration es-ml-cfgbody"></div></section>
    <section class="es-ml-cfg is-bots"><div class="es-ml-cfgtop"><span>Bots</span><em>Count</em></div><div class="es-ml-bots es-ml-cfgbody"></div></section>
    <section class="es-ml-cfg is-mode"><div class="es-ml-cfgtop"><span>Mode</span><em>Hitbox</em></div><div class="es-ml-mode es-ml-cfgbody"></div></section>
    <section class="es-ml-cfg is-extra"><div class="es-ml-cfgtop"><span class="es-ml-extralabel">Tracking</span><em class="es-ml-extraem">Profile</em></div><div class="es-ml-extra es-ml-cfgbody"></div></section>
  </section>
  <section class="es-ml-foot"></section>
</main>
<aside class="es-ml-right"><section class="es-ml-panel es-ml-lb"><div class="es-ml-phead"><h2>Global Leaderboard</h2><div class="es-ml-seg"><button type="button" data-act="lbtab" data-val="global">Global</button><button type="button" data-act="lbtab" data-val="local">Local</button></div></div><div class="es-ml-lbcols"><span>Rank</span><span>Player</span><span>Score</span><span>Acc</span></div><div class="es-ml-lbbody"></div><div class="es-ml-lbfoot"><button type="button" data-act="fullboard">Open full board →</button></div></section><section class="es-ml-panel es-ml-lab"><div class="es-ml-phead"><h2>Performance Lab</h2><span class="es-ml-pill">This drill</span></div><div class="es-ml-labbod"></div></section></aside>
<div class="es-ml-scene" aria-hidden="true"><i></i><img alt="" draggable="false" hidden><div><span class="es-ml-scenekick">MAP SELECT // PREVIEW</span><h2></h2><p></p><span class="es-ml-scenehint">Hover a map to preview · click to browse its drills</span></div></div><div class="es-ml-fanedge"></div><div class="es-ml-fan" inert></div>`;
    // tui-tabbar-v1: an rmpc-style tab strip, each tab clicking the app's real page button.
    const sectionNames = ["training", "workshop", "community", "history", "collection", "settings"];
    const tabbar = el("nav", "es-ml-tabbar");
    tabbar.setAttribute("aria-label", "Main sections");
    sectionNames.forEach((name, i) => {
      const b = el("button", `es-ml-maintab${i === 0 ? " is-on" : ""}`, name);
      b.type = "button";
      if (i === 0) b.setAttribute("aria-current", "page");
      const real = document.querySelectorAll(".hall-tabs .hall-tab")[i];
      b.title = (real?.textContent.trim() || name) + " — open this page";
      // Resolve the real nav button when clicked: some tabs are mounted later than the lobby.
      b.onclick = () => document.querySelectorAll(".hall-tabs .hall-tab")[i]?.click();
      tabbar.append(b);
    });
    const led = el("span", "es-ml-barmeta");
    led.innerHTML = '<i aria-hidden="true"></i><span>local</span>';
    tabbar.append(led);
    root.prepend(tabbar);
    root.classList.toggle("is-nogrid", gridOff);
    root.querySelector(".es-ml-banner").addEventListener("pointerenter", () => {
      const g = S.map && groups.find((x) => x.v.map === S.map);
      warm(g ? mapKey(g.v) : "all");
    });
    new ResizeObserver(() => { if (root && groups.length) paintPlan(); }).observe(root.querySelector(".es-ml-plan"));
    root.querySelector("input").addEventListener("input", (e) => { S.q = e.target.value; paint(false); });
    root.querySelector("input").addEventListener("keydown", (e) => {
      if (e.key === "Escape") { e.target.value = ""; S.q = ""; e.target.blur(); paint(false); }
      if (!/^(ArrowUp|ArrowDown|Enter)$/.test(e.key)) e.stopPropagation();
    });
    root.addEventListener("click", (e) => {
      const b = e.target.closest("button[data-act]");
      if (b && !b.disabled) act(b);
      else if (menu && !e.target.closest(".es-ml-guns")) { menu = ""; paintFilters(); }
    });
    root.addEventListener("dblclick", (e) => { if (e.target.closest(".es-ml-row")) root.querySelector(".es-ml-go")?.click(); });
    view.append(root);
    document.documentElement.classList.add("es-ml-on");
  }

  // Keys: / search, up / down pick, Enter start. Only while the lobby page is in front.
  const free = () => !window.__aimBoot?.isActive() && root?.isConnected && !document.documentElement.classList.contains("aim-trainer-open") && root.checkVisibility?.() && !document.pointerLockElement && !document.body.classList.contains("al-training-active")
    && !document.querySelector(".al-wkr, .es-workshop-scrim, .hall-dialog, [role=dialog], [aria-modal=true]");
  document.addEventListener("keydown", (e) => {
    if (e.ctrlKey || e.altKey || e.metaKey || !free()) return;
    const inSearch = e.target === root.querySelector(".es-ml-search input");
    if (!inSearch && /^(INPUT|TEXTAREA|SELECT)$/.test(e.target.tagName)) return;
    if (menu === "map" && !/^(Arrow(Up|Down)|Escape)$/.test(e.key)) return;
    if (e.key === "/" && !inSearch) { e.preventDefault(); e.stopPropagation(); root.querySelector("input").focus(); return; }
    if (e.key === "Escape" && menu) { menu = ""; paintFilters(); return; }
    if (e.key === "Enter" && (inSearch || e.target === document.body || e.target.closest?.(".es-ml-row"))) { e.preventDefault(); root.querySelector(".es-ml-go")?.click(); return; }
    if (e.key !== "ArrowDown" && e.key !== "ArrowUp") return;
    if (menu === "map") {
      const bands = [...root.querySelectorAll(".es-ml-band")], at = bands.indexOf(document.activeElement);
      e.preventDefault();
      bands[Math.min(bands.length - 1, Math.max(0, at + (e.key === "ArrowDown" ? 1 : -1)))]?.focus();
      return;
    }
    if (S.map === PL) { e.preventDefault(); PLX()?.step(e.key === "ArrowDown" ? 1 : -1, S.type, S.q); paint(); root.querySelector(".es-ml-row.on")?.scrollIntoView({ block: "nearest" }); return; }
    const list = shown(), i = list.findIndex((g) => g.key === S.sel), n = list[Math.min(list.length - 1, Math.max(0, i + (e.key === "ArrowDown" ? 1 : -1)))];
    if (!n) return;
    e.preventDefault();
    const row = [...root.querySelectorAll(".es-ml-row")].find((r) => r.dataset.val === n.key);
    if (row) { act(row); row.scrollIntoView({ block: "nearest" }); }
  }, true);

  // ---- Keep up with the game's page ----
  let booted = false;
  function sync() {
    if (document.body.classList.contains("al-training-active")) return;
    const view = document.querySelector("section.al-wk");
    if (!view) {
      if (root) { root = null; signature = ""; document.documentElement.classList.remove("es-ml-on"); }
      return;
    }
    if (!root || root.parentElement !== view) {
      root?.remove();
      mount(view);
      signature = "";
    }
    // A drill opened from elsewhere (Creator, history): the game filters its own page to that map and marks the card.
    const spot = view.querySelector(".al-wk-card.is-spot");
    const focus = spot?.dataset.shareCode || "";
    const all = view.querySelector(".al-wk-slice.is-all");
    if (focus && byCode.has(focus)) {
      const g = groups.find((x) => x.vers.some((y) => y.code === focus));
      if (g && sync.focus !== focus) { sync.focus = focus; S.map = S.type = S.only = S.q = ""; S.sel = g.key; opened.set(g.key, focus); signature = ""; save(); }
    } else if (!focus) sync.focus = "";
    if (all && !all.classList.contains("is-on")) { all.click(); return; } // the hidden page must list every drill
    const cards = view.querySelectorAll(".al-wk-card[data-share-code]");
    let sig = "";
    for (const c of cards) {
      const st = rank.cards?.get(c.dataset.shareCode), p = window.__aimRushPicks?.get(c.dataset.shareCode);
      sig += `${c.dataset.shareCode}${c.querySelector(".al-wk-fav")?.getAttribute("aria-pressed") === "true" ? 1 : 0}${c.querySelector(".al-wk-tag-v b")?.textContent || ""}${c.querySelector(".al-wk-body h3")?.textContent || ""}${st ? st.rank : ""}${p ? p.bots + "" + p.mirror : ""};`;
    }
    if (booted && gunRaw !== null && sig === signature) { let raw = ""; try { raw = localStorage.getItem(GUNS_KEY) ?? ""; } catch {} const g = sel(); if (raw !== gunRaw && g) paintGuns(g, planOf(g.code)); }
    if (sig === signature || !cards.length) return;
    if (root.querySelector(".es-ml-name")) return; // renaming
    signature = sig;
    read(view);
    window.__aimBoot?.setCounts(groups.length, new Set(groups.map((g) => g.v.map)).size);
    // dashboard-first-v1 (19 Dec 2026, user): the lobby opens straight on the dashboard. The map picker is only
    // opened on purpose (the MAP LIBRARY banner, the map cards, `+ more` stays inline). Creator's Lobby button and
    // the end of a run no longer force it open either.
    if (!booted) try { sessionStorage.removeItem("es-ml-picker"); } catch {}
    if (!booted) { let first = false; try { first = !sessionStorage.getItem("es-ml-launched"); sessionStorage.setItem("es-ml-launched", "1"); } catch {} if (first) { S.map = S.type = S.only = ""; save(); } }
    if (!booted || !byKey.has(S.sel)) { booted = true; if (!byKey.has(S.sel)) S.sel = shown()[0]?.key || groups[0]?.key || ""; }
    paint();
    root.querySelector(".es-ml-row.on")?.scrollIntoView({ block: "nearest" });
    setTimeout(shrink, 1200);
  }

  // playlist-v1: what playlist.js needs from the lobby (the drills it lists, Start for one drill).
  window.__aimLobby = {
    root: () => root,
    ready: () => !!(root && root.isConnected && groups.length && !document.body.classList.contains("al-training-active")),
    drills: () => groups.map((g) => ({ code: g.code, codes: g.vers.map((x) => x.code), name: g.name, map: g.v.map, mapId: g.v.mapId, type: g.v.type, best: g.v.best, unit: g.v.unit, src: g.v.src })),
    start(code) { const b = cardOf(code)?.querySelector(".al-wk-split-go"); if (!b) return false; b.click(); return true; },
    // playlist-v3: open the Playlists map (from Add to playlist, the end of a run, the paused bar).
    showPlaylists() { if (!root) return; S.map = PL; S.type = S.only = S.q = ""; menu = ""; full = false; const i = root.querySelector(".es-ml-search input"); if (i) i.value = ""; save(); paint(false); },
    repaint() { if (root && S.map === PL) paint(); },
    plan: planSvg, // plan-share-v1: (code, width, height, whole) -> <svg> of the drill's flat map, or null
    isOpen: () => !!(root && S.map === PL),
    // playlist-length-v1 (5 Dec 2026): a drill's round length for playlist rows. length(code) -> { def, lobby, lengths }
    // (def = the drill's own length, lobby = the lobby's saved pick or 0); setLength(code, seconds) saves the lobby's pick
    // (playlist.js sets it for a playlist round and puts the old one back after). null = drill has no round length.
    async length(code) {
      for (let i = 0; i < 100; i++) { planOf(code); tweakOf(code); if (!(plans.get(code) instanceof Promise) && !(tweaks.get(code) instanceof Promise)) break; await new Promise((r) => setTimeout(r, 50)); }
      const p = plans.get(code), t = tweaks.get(code);
      if (!p || !p.seconds || !t || t instanceof Promise) return null;
      return { def: p.seconds, lobby: t.seconds || 0, lengths: [...new Set([...LENGTHS, p.seconds])].sort((a, b) => a - b) };
    },
    async setLength(code, seconds) {
      const info = await window.__aimLobby.length(code);
      if (!info) return false;
      await setTweak(code, { seconds: seconds && seconds !== info.def ? seconds : 0 });
      if (root && sel()?.code === code) paintStage();
      return true;
    },
  };

  let queued = false;
  const schedule = (records) => {
    if (queued) return;
    if (records && records.length && root && records.every((r) => root.contains(r.target))) return; // our own repaint
    queued = true;
    requestAnimationFrame(() => { queued = false; sync(); });
  };
  if (window.__aimWatchPage) window.__aimWatchPage(schedule, { childList: true, subtree: true, attributes: true, attributeFilter: ["aria-pressed"] });
  else new MutationObserver(schedule).observe(document.documentElement, { childList: true, subtree: true });
  schedule();
})();

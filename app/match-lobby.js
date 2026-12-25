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

  const BIG = new Set(["ascent", "bonsai", "duality", "jam", "juliett", "pitt", "plummet", "port", "rook", "triad"]);
  // Agent duel drills by share code (names change and are translated; COUNTER RAZE ULT was RAZE INTERCEPT until 30 Nov).
  const DUELS = new Set(["a17a0060000001c0", "a17a0070000001c1", "b07c4a1e8d2f0612" /* bot-tracking-v1: BOT TRACKING */, "b07c4a1e8d2f0613" /* bot-orbit-v1: BOT TRACKING 360 */, "b07c4a1e8d2f0614" /* air-tracking-v1: AIR TRACKING */, "b07c4a1e8d2f0615" /* hush-flow-bot-v1: HUSH TRACKING */]) /* the two "records your runs / duels" drills were removed 30 Nov */;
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
  let groups = [], byKey = new Map(), root = null, signature = "", menu = "", full = false;

  const russian = window.__aimLang?.code === "ru";
  const text = el => (russian ? window.__aimLang.sourceText(el) : el?.textContent || "").trim();
  const plays = (s) => { const m = /([\d.]+)\s*([KM]?)/i.exec(s.replace(/,/g, "")); return m ? Number(m[1]) * ({ K: 1e3, M: 1e6 }[m[2].toUpperCase()] || 1) : 0; };
  // one index of the run log: per drill its last run, number of runs, best and last score; runs per day; new bests.
  let runsRaw = null, lastRun = new Map(), runIx = new Map(), dayIx = new Map(), runLog = [];
  const dayKey = (t) => { const d = new Date(t); return `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, "0")}-${String(d.getDate()).padStart(2, "0")}`; };
  function readRuns() {
    const raw = localStorage.getItem("al-workshop-runs-v1") || "[]";
    if (raw === runsRaw) return;
    runsRaw = raw;
    lastRun = new Map(); runIx = new Map(); dayIx = new Map(); runLog = [];
    let all = [];
    try { all = JSON.parse(raw); } catch {}
    runLog = (Array.isArray(all) ? all : []).filter((r) => r && r.shareCode && !r.deletedAt).sort((a, b) => (a.createdAt || 0) - (b.createdAt || 0));
    for (const r of runLog) {
      const c = r.shareCode, x = runIx.get(c) || { n: 0, best: 0, last: 0 }, day = dayKey(r.createdAt || 0), d = dayIx.get(day) || { runs: 0, pbs: 0 };
      lastRun.set(c, Math.max(lastRun.get(c) || 0, r.createdAt || 0));
      x.n++; d.runs++;
      if (typeof r.score === "number" && Number.isFinite(r.score)) { if (x.n > 1 && r.score > x.best) d.pbs++; x.best = Math.max(x.best, r.score); x.last = r.score; }
      runIx.set(c, x); dayIx.set(day, d);
    }
  }
  /** "20 min ago", "3 h ago", "Yesterday", "4 days ago", "12 Nov" */
  function ago(t) {
    if (!t) return "";
    const s = (Date.now() - t) / 1000;
    if (s < 90) return T("Just now");
    if (s < 3600) return `${Math.round(s / 60)} min ago`;
    if (dayKey(t) === dayKey(Date.now())) return `${Math.round(s / 3600)} h ago`;
    const a = new Date(), b = new Date(t), days = Math.round((new Date(a.getFullYear(), a.getMonth(), a.getDate()) - new Date(b.getFullYear(), b.getMonth(), b.getDate())) / 864e5);
    return days <= 1 ? T("Yesterday") : days < 14 ? `${days} days ago` : b.toLocaleDateString("en-GB", { day: "numeric", month: "short" });
  }
  const count = (n, one, many = `${one}s`) => `${n} ${n === 1 ? one : many}`;
  /** A drill's runs over all its versions: { n, code, best, last } (best and last of the version played last). */
  function runsOfGroup(g) {
    let n = 0, top = null, at = -1;
    for (const x of g.vers) { const r = runIx.get(x.code); if (!r) continue; n += r.n; const t = lastRun.get(x.code) || 0; if (t > at) { at = t; top = { code: x.code, ...r }; } }
    return top ? { ...top, n } : null;
  }
  const isTimed = (g) => /^s/i.test(g.v.unit || "");
  const big = (n) => Math.round(n).toLocaleString("en-US");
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
      g.runs = runsOfGroup(g);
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
  // home-kinds-v1: the drill type picked on the home (or in a map's tabs) stays picked on the way into a map and back.
  // kind() is what applies on a map: a map without that type shows all its drills, and the pick itself is kept.
  const kind = (map = S.map) => (S.type && map !== PL && (!map || groups.some((g) => g.v.map === map && g.v.type === S.type)) ? S.type : "");
  const kindList = (map) => groups.filter((g) => (!map || g.v.map === map) && (!S.type || g.v.type === S.type)); // the home's own counts: no match = empty
  function shown(skipType) {
    const q = S.q.trim().toLowerCase(), K = skipType ? "" : kind();
    let list = groups.filter((g) => (!S.map || g.v.map === S.map) && (!K || g.v.type === K)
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
  // icons v1: every icon is the one vc-ui set (sprite from vc-ui/icons.js; <use> resolves once it is in)
  const VCI = (n, c = "") => `<svg class="vci vci-${n}${c ? " " + c : ""}" viewBox="0 0 24 24" aria-hidden="true" focusable="false"><use href="#vci-${n}"/></svg>`;
  const ibtn = (cls, icon, act, val, label) => { const b = btn(cls, undefined, act, val); b.innerHTML = VCI(icon); if (label) b.setAttribute("aria-label", label); return b; };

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
  const DRAWN = { playlists: "playlist", replays: "replay", all: "map", aimrush1: "blocks", fastreflex: "bolt", duel: "duel", range: "range", create: "plus" }; // playlist-v1
  const mapKey = (v) => (v.map === MINE ? "range" : v.map === "Aim Rush" ? "aimrush1" : v.map === "Agent duels" ? "duel" : v.mapId);
  const mapArt = (id) => (id === "all" ? "" : id === "replays" ? (window.__aimReplays?.cover() || "") : id === "playlists" ? "/local/loading/maps/playlists.cover.svg" : ART[id] ? `/local/loading/maps/${ART[id]}.cover.webp` : id === "range" ? "/local/loading/maps/mydrills.cover.webp" : `/aim-maps/${id}.cover.webp`);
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
    if (DRAWN[id]) { icon.classList.add("is-drawn"); icon.innerHTML = VCI(DRAWN[id]); }
    else icon.style.webkitMaskImage = icon.style.maskImage = `url("${pick(`/aim-maps/${id}.minimap.png`)}")`;
    return icon;
  }

  // The picker's backdrop: the hovered map's picture, name and what you did there. Never a drill.
  // All maps shows the map you trained on last (Haven before the first round).
  function allArt() { const g = groups.reduce((a, x) => (x.last > (a?.last || 0) && BIG.has(mapKey(x.v)) ? x : a), null); return `/local/loading/maps/${g ? mapKey(g.v) : "triad"}.cover.webp`; }
  const sceneArt = (id) => (id === "create" ? "/local/loading/maps/create.cover.svg" : id === "all" || id === "playlists" ? allArt() : BIG.has(id) ? `/local/loading/maps/${id}.cover.webp` : mapArt(id));
  // Pictures are decoded before they are shown (a first decode during the wipe cost an 87 ms frame).
  const pics = new Map(); // src -> promise of the decoded Image
  const decoded = (src) => {
    if (!src) return null;
    if (!pics.has(src)) { const i = new Image(); i.src = src; pics.set(src, i.decode().catch(() => {}).then(() => i)); }
    return pics.get(src);
  };
  const warm = (id) => decoded(sceneArt(id));
  let wanted = "";
  /** One fact in the picker's header: value over a plain sentence. */
  const fact = (value, note, cls) => { const f = el("div", `es-ml-fact${cls ? ` ${cls}` : ""}`); f.append(el("b", "", value), el("span", "", note)); return f; };
  function sceneFacts(name, id) {
    if (id === "create") return [fact("Any map", "Place bots, walls and your start"), fact("Yours", "Saved here, playable right away")];
    if (id === "replays") { const R = window.__aimReplays, f = R?.fresh() || 0; return R?.connected() ? [fact(String(R.count()), R.count() === 1 ? "match on this PC" : "matches on this PC"), ...(f ? [fact(String(f), "new since you last looked", "is-hot")] : [])] : [fact("Your matches", "watch them again, round by round")]; }
    if (id === "playlists") return [fact("In a row", "Several drills, one after another")];
    const list = kindList(name), played = list.filter((g) => g.played).length, out = [];
    if (!list.length) return [fact("None here", "This map has other drill types")];
    if (!name) {
      const now = Date.now(), t = dayIx.get(dayKey(now)), y = dayIx.get(dayKey(now - 864e5)), sec = window.__aimHours?.get().days?.[dayKey(now)] || 0;
      const diff = (t?.runs || 0) - (y?.runs || 0);
      out.push(fact(count(t?.runs || 0, "round"), sec >= 60 ? `today, ${window.__aimHours.say(sec)} of training` : "played today"));
      if (y || t) out.push(fact(diff === 0 ? "Even" : `${diff > 0 ? "+" : "\u2212"}${Math.abs(diff)}`, `vs yesterday (${count(y?.runs || 0, "round")})`, diff > 0 ? "is-up" : ""));
      let pbs = 0; for (let i = 0; i < 7; i++) pbs += dayIx.get(dayKey(now - i * 864e5))?.pbs || 0;
      if (runLog.length) out.push(fact(String(pbs), pbs === 1 ? "new best in 7 days" : "new bests in 7 days", pbs ? "is-gold" : ""));
      return out;
    }
    out.push(fact(`${played} of ${list.length}`, played === list.length ? "drills played, all of them" : "drills played"));
    const main = list.filter((g) => g.runs).sort((a, b) => b.runs.n - a.runs.n)[0], last = list.reduce((a, g) => (g.last > (a?.last || 0) ? g : a), null);
    if (main) {
      const best = main.v.best || (isTimed(main) ? "" : big(main.runs.best));
      if (best) out.push(fact(best, `your best in ${main.name}`, "is-gold"));
    }
    out.push(last ? fact(ago(last.last), "last round here") : fact("New to you", "no rounds here yet"));
    return out;
  }
  async function scene(name, id, n) {
    wanted = id;
    if (root.classList.contains("is-fan")) { await warm(id); if (wanted !== id || !root) return; }
    const box = root.querySelector(".es-ml-scene");
    if (box.dataset.id === id && box.dataset.n === String(n) && box.dataset.runs === String(runLog.length) && box.dataset.kind === S.type) return;
    const swap = !!box.dataset.id && box.dataset.id !== id; // a real map change crossfades (lobby.css .r10-cut)
    box.dataset.id = id; box.dataset.n = n; box.dataset.runs = runLog.length; box.dataset.kind = S.type;
    if (swap && !still()) { box.classList.remove("r10-cut"); void box.offsetWidth; box.classList.add("r10-cut"); clearTimeout(box.__r10t); box.__r10t = setTimeout(() => box.classList.remove("r10-cut"), 650); }
    const src = sceneArt(id);
    box.querySelector("i").style.backgroundImage = src ? `url("${src}")` : "none";
    box.querySelector("h2").textContent = name || "All maps";
    const special = id === "create" || id === "playlists" || id === "replays";
    box.querySelector(".lead").textContent = id === "create" ? "Make your own drill" : id === "replays" ? "Your VALORANT matches" : id === "playlists" ? count(n, "playlist") : special || !S.type ? count(n, "drill") : `${count(kindList(name).length, "drill")} \u00b7 ${T(S.type)}`;
    box.querySelector(".es-ml-factrow").replaceChildren(...sceneFacts(name, id));
    root.__vcRelease?.(); root.__vcRelease = null; // nav-ghost-v1: the remounted picker may enter now
  }

  /** The picker's "carry on" button: the drill played last (or, with no rounds yet, the one most people play). */
  function resume() {
    const last = groups.reduce((a, g) => (g.last > (a?.last || 0) ? g : a), null), g = last || groups.slice().sort((a, b) => b.plays - a.plays)[0];
    if (!g) return null;
    const b = btn("es-ml-resume", undefined, "resume", g.key), pic = el("i", "pic"), txt = el("span", "tx");
    const art = mapArt(mapKey(g.v));
    if (art) pic.style.backgroundImage = `url("${pick(art)}")`;
    txt.append(el("small", "", last ? "Carry on where you left off" : "Good first drill: played the most"), groupName("b", g), el("em", "", [T(g.v.map), T(g.v.type), last ? ago(g.last) : ""].filter(Boolean).join(" \u00b7 ")));
    b.append(pic, txt);
    if (last && g.runs && !isTimed(g) && g.runs.best > 0) {
      const k = Math.max(0, Math.min(1, g.runs.last / g.runs.best)), s = el("span", "sc"), bar = el("i", "bar");
      s.style.setProperty("--k", k.toFixed(3));
      const a = el("span"), z = el("span");
      a.append(el("b", "", big(g.runs.last)), el("small", "", "last"));
      z.append(el("b", "", big(g.runs.best)), el("small", "", k >= 1 ? "best, just now" : "best"));
      s.append(a, z, bar); b.append(s);
    }
    b.append(el("i", "vc-chev"));
    b.title = `Open ${g.name}`;
    return b;
  }

  function paintFilters() {
    const maps = new Map(), ids = new Map();
    for (const g of groups) { maps.set(g.v.map, (maps.get(g.v.map) || 0) + 1); if (!ids.has(g.v.map)) ids.set(g.v.map, mapKey(g.v)); }
    if (S.map === PL && !PLX()) S.map = "";
    if (S.map && S.map !== PL && groups.length && !maps.has(S.map)) S.map = "";
    const types = new Map();
    if (S.map === PL) for (const [k, l] of PLX().tabs()) types.set(k, l);
    else for (const g of groups) if (!S.map || g.v.map === S.map) types.set(g.v.type, (types.get(g.v.type) || 0) + 1);
    if (S.type && groups.length && !groups.some((g) => g.v.type === S.type)) S.type = ""; // a saved type no drill has any more
    const K = kind();

    const banner = root.querySelector(".es-ml-banner"), id = S.map === PL ? "playlists" : S.map ? ids.get(S.map) : "all", n = S.map === PL ? PLX().count() : S.map ? maps.get(S.map) : groups.length;
    root.classList.toggle("is-pl", S.map === PL); // stage-bg-v2: stripes on the left panel too
    const donePlayed = S.map === PL ? 0 : groups.filter((g) => g.played && (!S.map || g.v.map === S.map)).length;
    const key = `${S.map}|${id}|${n}|${donePlayed}`;
    if (banner.dataset.key !== key) {
      banner.dataset.key = key;
      const wrap = el("span", "w"), who = el("span", "who"), txt = el("span");
      const word = S.map === PL ? "playlist" : "drill";
      txt.append(el("b", "", S.map || "All maps"), el("small", "", S.map === PL ? count(n, word) : `${donePlayed} of ${count(n, word)} played`));
      who.append(mapIcon(id), txt);
      const pic = mapPic(id);
      if (id === "all" || id === "playlists") pic.style.backgroundImage = `url("${pick(allArt())}")`;
      wrap.append(pic);
      paintDisk(); banner.replaceChildren(wrap, who, el("span", "ch", "Change map"));
      if (S.map !== PL) banner.append(progress(groups.filter((g) => !S.map || g.v.map === S.map)));
      const art = sceneArt(id); // vc-ui: the map's art behind the whole lobby
      root.querySelector(".es-ml-bg .art").style.backgroundImage = art ? `url("${pick(art)}")` : "none";
    }
    const tab = (label, val, c) => { const b = btn(K === val ? "on" : "", label, "type", val); if (c) b.append(el("em", "", String(c))); b.setAttribute("aria-pressed", String(K === val)); return b; };
    if (S.map === PL) root.querySelector(".es-ml-tabs").replaceChildren(...[...types].map(([k, l]) => tab(l, k)));
    else root.querySelector(".es-ml-tabs").replaceChildren(tab("All", "", S.map ? maps.get(S.map) : groups.length), ...[...types].map(([t, c]) => tab(t, t, c)));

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
    if (open && (!was || root.__vcScene)) { root.__vcScene = false; scene(S.map, id, n); } // a remount starts as is-fan (nav-ghost-v1)
    if (open !== was && booted) intro(open ? "vc-fanin" : "vc-enter");
    root.classList.toggle("is-fan", open); document.documentElement.classList.toggle("es-ml-picker", open); // on <html> too: the Discord dock's rules read it there
    fan.inert = !open;
    root.querySelector(".es-ml-side").inert = root.querySelector(".es-ml-stage").inert = open;
    if (!open) return;
    // two groups. The maps hang as wide banners (their art is the picture, their drills are pips); everything that is
    // not a map (all drills, modes, playlists, replays, Create) sits in the dock under them.
    const rows = [...maps].map(([m, c]) => ({ m, n: c, id: ids.get(m) })).sort((a, b) => (ORDER.indexOf(a.id) + 1 || 99) - (ORDER.indexOf(b.id) + 1 || 99));
    const MODES = new Set(["aimrush1", "fastreflex", "duel", "range"]);
    const head = btn("es-ml-fanhead", undefined, "menu", "map");
    head.append(el("small", "", "Esc"), el("span", "", "Back"));
    const hang = el("div", "es-ml-maps"), dock = el("div", "es-ml-dock");
    let at = 0;
    const band = (cls, act, val, show) => {
      const b = btn(`es-ml-band ${cls}`, undefined, act, val);
      b.style.setProperty("--i", at++);
      b.addEventListener("pointerenter", show);
      b.addEventListener("focus", show);
      return b;
    };
    const mapBand = (r, mode) => {
      const on = S.map === r.m, b = band(`${mode ? "is-mode" : "is-map"}${on ? " on" : ""}`, "map", r.m, () => scene(r.m, r.id, r.n));
      const last = Math.max(0, ...groups.filter((g) => !r.m || g.v.map === r.m).map((g) => g.last));
      b.setAttribute("aria-pressed", String(on));
      const txt = el("span", "tx"), note = el("span", "n");
      txt.append(el("span", "nm", r.m || "All maps"), note);
      const content = window.__aimContent?.enabled && !mode && window.__aimContent.map(r.id);
      if (content) { b.dataset.contentMap = r.id; b.append(el("span", "dl")); paintBandFiles(b, content); }
      b.append(mapPic(r.id), mapIcon(r.id), txt);
      b.__fill = () => { // the picked type's drills on this map; in place, so the banner keeps its hover, focus and fades
        const list = kindList(r.m), n = list.length, played = list.filter((g) => g.played).length;
        b.classList.toggle("is-none", !n);
        b.title = n ? "" : `${T(r.m)}: ${T("None here")} (${T(S.type)})`;
        if (!mode) { txt.querySelector(".es-ml-pips")?.remove(); note.before(progress(list)); }
        if (!n) note.textContent = "None here";
        else if (S.type) note.replaceChildren(el("b", "", String(n)), ` ${n === 1 ? "drill" : "drills"}`);
        else note.textContent = mode ? `${played} of ${count(n, "drill")} played` : played ? `${played} of ${n} played` : `${n} new ${n === 1 ? "drill" : "drills"}`;
      };
      b.__fill();
      if (!mode && last) b.append(el("span", "when", ago(last)));
      return b;
    };
    const extra = (cls, act, val, id, name, note, show, hot) => {
      const b = band(`is-mode ${cls}`, act, val, show), txt = el("span", "tx");
      txt.append(el("span", "nm", name), el("span", `n${hot ? " is-new" : ""}`, note));
      if (id !== "create") b.append(mapPic(id));
      b.append(mapIcon(id), txt);
      return b;
    };
    for (const r of rows) if (!MODES.has(r.id)) hang.append(mapBand(r, false));
    hang.style.setProperty("--n", hang.childElementCount);
    dock.append(mapBand({ m: "", n: groups.length, id: "all" }, true));
    for (const r of rows) if (MODES.has(r.id)) dock.append(mapBand(r, true));
    // playlist-v1: Playlists (playlist.js owns the page).
    if (window.__aimPlaylist) {
      const c = PLX()?.count() || 0, pl = extra(`is-playlists${S.map === PL ? " on" : ""}`, "map", PL, "playlists", "Playlists", c ? count(c, "playlist") : "Make your first", () => scene(PL, "playlists", c));
      pl.setAttribute("aria-pressed", String(S.map === PL));
      dock.append(pl);
    }
    // replays-home-v1: Replays before Create (vc-ui/replays.js owns the screen; a replay source fills it).
    const RP = window.__aimReplays;
    if (RP) {
      const fresh = RP.fresh();
      dock.append(extra("is-replays", "replays", undefined, "replays", "Replays", RP.progress?.() ? RP.progress() : fresh ? `${fresh > 99 ? "99+" : fresh} new` : RP.connected() ? count(RP.count(), "match", "matches") : "Your matches", () => scene("Replays", "replays", RP.count()), !!fresh));
    }
    // lobby-create-v1: the Creator is the last one (it left the Tools menu).
    dock.append(extra("is-create", "create", undefined, "create", "Create", "Your own drill", () => scene("Create", "create", 0)));
    const go = resume();
    const held = document.activeElement?.closest?.(".es-ml-kinds") ? document.activeElement.dataset.val : null;
    fan.replaceChildren(head, ...(go ? [go] : []), kindRow(), hang, dock);
    if (held !== null) fan.querySelector(`.es-ml-kinds button[data-val="${CSS.escape(held)}"]`)?.focus({ preventScroll: true });
  }
  /** The home's drill types: All, then each type with its count on all maps. A second click on the picked one clears it. */
  function kindRow() {
    const row = el("div", "es-ml-kinds"), n = new Map();
    row.setAttribute("role", "group"); row.setAttribute("aria-label", T("Drill type"));
    for (const g of groups) n.set(g.v.type, (n.get(g.v.type) || 0) + 1);
    for (const [t, c] of [["", groups.length], ...[...n].sort((a, b) => b[1] - a[1])]) {
      const b = btn(S.type === t ? "on" : "", undefined, "kind", t);
      b.append(el("span", "", t ? T(t) : "All"), el("b", "", String(c)));
      if (t) b.insertAdjacentHTML("beforeend", VCI("close"));
      b.setAttribute("aria-pressed", String(S.type === t));
      row.append(b);
    }
    return row;
  }
  function pickKind(t) {
    S.type = S.type === t ? "" : t; save();
    for (const b of root.querySelectorAll(".es-ml-kinds button")) { const on = b.dataset.val === S.type; b.classList.toggle("on", on); b.setAttribute("aria-pressed", String(on)); }
    for (const b of root.querySelectorAll(".es-ml-fan .es-ml-band")) b.__fill?.();
    scene("", "all", groups.length); // the counts are for all maps, so the header is too
  }
  /** One pip per drill: filled = played, bright = played in the last 7 days. Many drills become one bar. */
  function progress(list) {
    const p = el("i", "es-ml-pips"), week = Date.now() - 7 * 864e5, n = list.length;
    if (n > 24) { p.classList.add("is-bar"); p.style.setProperty("--k", (list.filter((g) => g.played).length / n).toFixed(3)); return p; }
    for (const g of list.slice().sort((a, b) => b.last - a.last || b.played - a.played)) p.append(el("i", g.last > week ? "is-fresh" : g.played ? "is-done" : ""));
    return p;
  }

  function paintList() {
    if (S.map === PL) { // playlist-v3
      const frag = document.createDocumentFragment(), on = PLX().selected();
      const list = PLX().rows("", S.q), cards = list.length > 0 && list.length <= 6;
      for (const r of list) {
        const b = btn(`es-ml-row${r.id === on ? " on" : ""}`, undefined, "plpick", r.id), who = el("div"), sub = el("p");
        for (const t of r.sub) sub.append(el("span", "", t));
        who.append(el("h3", "", r.name), sub);
        b.append(who);
        if (cards) { const pic = el("i", "es-ml-rowart"); if (r.src) pic.style.backgroundImage = `url("${pick(r.src)}")`; b.prepend(pic); } // like a short drill list
        if (r.right) b.append(el("b", "", r.right));
        frag.append(b);
      }
      { const nb = btn("es-ml-row es-ml-plnew", undefined, "plnew"); nb.innerHTML = `<span class="es-ml-plnew-l">${VCI("plus")}New playlist</span>`; frag.append(nb); }
      root.querySelector(".es-ml-list").classList.toggle("is-cards", cards);
      root.querySelector(".es-ml-list").replaceChildren(frag);
      return;
    }
    const list = shown(), box = root.querySelector(".es-ml-list");
    if (!list.some((g) => g.key === S.sel) && list.length) S.sel = list[0].key;
    const frag = document.createDocumentFragment(), cards = list.length > 0 && list.length <= 7;
    box.classList.toggle("is-cards", cards);
    for (const g of list) {
      const b = btn(`es-ml-row${g.key === S.sel ? " on" : ""}`, undefined, "pick", g.key);
      const who = el("div");
      const sub = el("p");
      if (!S.map) sub.append(el("span", "", g.v.map));
      sub.append(el("span", "", g.v.type));
      if (g.last) sub.append(el("span", "when", ago(g.last)));
      who.append(groupName("h3", g), sub);
      b.append(who);
      if (cards) { // a short list fills its column: every drill gets its picture and its own flat map
        const pic = el("i", "es-ml-rowart"), src = g.v.src || mapArt(mapKey(g.v));
        if (src) pic.style.backgroundImage = `url("${pick(src)}")`;
        if (g.v.pos) pic.style.backgroundPosition = g.v.pos;
        b.prepend(pic);
        planSvg(g.code, 200, 200).then((svg) => { if (svg && b.isConnected) { svg.setAttribute("aria-hidden", "true"); svg.classList.add("es-ml-rowplan"); pic.after(svg); } });
      }
      const best = g.v.best || (g.runs && g.runs.best && !isTimed(g) ? big(g.runs.best) : "");
      if (best) { const x = el("b", "", best); x.title = `Your best${g.runs ? `, ${count(g.runs.n, "round")}` : ""}`; b.append(x); }
      else if (rank.cards?.get(g.code)?.isNew) b.append(el("em", "es-ml-new", "NEW"));
      frag.append(b);
    }
    if (!list.length) frag.append(el("p", "es-ml-none", groups.length ? "No drills match." : ""));
    box.replaceChildren(frag);
  }

  // ---- Rank / bots: owned by enemy-rank-cards.js and aim-rush-bots-ui.js ----
  const rank = { get cards() { return window.__aimEnemyRank?.cards; }, get ranks() { return window.__aimEnemyRank?.ranks; } };

  // The right end of the bottom row: version, bots, mirror, enemy rank, Start.
  function controls(g) {
    const box = el("div", "es-ml-act");
    const bots = window.__aimRushPicks?.get(g.code), state = rank.cards?.get(g.code), ranks = rank.ranks;
    if (g.explore) {
      const row = el("div", "es-ml-vers");
      for (const x of g.vers) row.append(btn(x.code === g.code ? "on" : "", x.label, "ver", x.code));
      box.append(row);
    }
    const stepper = (label, value, act, lo, hi, canLess, canMore, icon) => {
      const row = el("div", "es-ml-step");
      const less = ibtn("", "chevron-l", act, lo, "Less"), more = ibtn("", "chevron", act, hi, "More"), mid = el("div");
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
      const sw = btn("es-ml-flag", undefined, "mirror");
      sw.setAttribute("role", "switch"); sw.setAttribute("aria-checked", String(bots.mirror)); sw.setAttribute("aria-label", "Mirror");
      sw.title = "Bots copy your moves, aim and shots. The rank does nothing then.";
      sw.append(el("b", "", bots.mirror ? "On" : "Off"), el("small", "", "Mirror"));
      box.append(row, sw);
    }
    if (state && state.eligible && ranks) {
      const at = Math.max(0, ranks.findIndex((x) => x.id === state.rank)), r = ranks[at];
      let icon = null;
      if (r.id !== "off") { icon = el("img"); icon.src = `/studio/icons/ranks/${r.id}.png`; icon.alt = ""; icon.draggable = false; }
      const row = stepper("Enemy rank", r.id === "off" ? "Off" : r.name, "rank", ranks[Math.max(0, at - 1)].id, ranks[Math.min(ranks.length - 1, at + 1)].id, at > 0, at < ranks.length - 1, icon);
      row.classList.add("es-ml-rank"); row.firstChild.setAttribute("aria-label", "Lower enemy rank"); row.lastChild.setAttribute("aria-label", "Higher enemy rank");
      if (bots && bots.mirror) row.classList.add("is-dim");
      row.title = bots && bots.mirror ? "Copies your aim, shots and moves"
        : r.reaction ? `Reacts ${((r.reaction[0] + r.reaction[1]) / 2).toFixed(2)} s · ${r.heads ? "goes for your head" : "aims at your body"}` : "Bots don't shoot back";
      box.append(row);
    }
    box.prepend(el("div", "es-ml-gun"), el("div", "es-ml-tweaks")); // drill-tweaks-v1: filled by paintTweaks once the plan is here
    const go = btn("es-ml-go", undefined, "start"); // vc-ui: label + chevron as parts (the bar grows first, then they fade in)
    go.append(el("span", "", "Start training"), el("i", "vc-chev"));
    paintGo(go, g.v.mapId);
    box.append(go);
    return box;
  }

  // a map's banner says what the map costs, then how far its download is
  function paintBandFiles(b, s) {
    const C = window.__aimContent, tag = b.querySelector(".dl"), busy = s.state === "downloading" || s.state === "queued";
    b.classList.toggle("is-absent", s.state !== "installed"); b.classList.toggle("is-getting", busy);
    b.style.setProperty("--dl", C.percent(s) + "%");
    tag.textContent = s.state === "installed" ? "" : s.state === "queued" ? "Waiting" : busy ? C.percent(s) + "%" : s.state === "error" ? "Failed" : C.size(s.bytes);
  }
  // the picked map's files, over its drills: how much disk they take; the second click deletes them
  let diskArmed = "", diskTimer = 0, diskNote = "";
  const pickedMap = () => { const g = S.map && S.map !== PL && groups.find((x) => x.v.map === S.map); return g ? mapKey(g.v) : ""; };
  function paintDisk() {
    const b = root?.querySelector(".es-ml-disk"); if (!b) return;
    const C = window.__aimContent, id = pickedMap(), s = C?.enabled && id ? C.map(id) : null;
    b.hidden = !(s && s.state === "installed" && s.bytes > 0);
    if (b.hidden) return;
    const armed = diskArmed === id;
    b.classList.toggle("is-armed", armed);
    b.textContent = diskNote || (armed ? "Click again to delete" : `Delete map, ${C.size(s.bytes)}`);
    b.title = "Frees the space. Your drills and scores stay, and you can download the map again.";
  }
  async function deleteMap() {
    const id = pickedMap(); clearTimeout(diskTimer); diskNote = "";
    if (diskArmed !== id) { diskArmed = id; diskTimer = setTimeout(() => { diskArmed = ""; paintDisk(); }, 3000); return paintDisk(); }
    diskArmed = "";
    const r = await window.__aimContent.remove("map", id);
    if (!r?.ok) { diskNote = r?.error || "Could not delete the map."; diskTimer = setTimeout(() => { diskNote = ""; paintDisk(); }, 6000); }
    paintDisk();
  }

  // on-demand-content-v1: a drill on a map that is not downloaded has Download (then the progress) where Start is.
  function paintGo(go, mapId) {
    const C = window.__aimContent, s = C?.map(mapId);
    if (!s) return;
    const busy = s.state === "downloading" || s.state === "queued", text = s.state === "installed" ? "Start training" : s.state === "missing" ? "Download map" : C.label(s);
    if (go.firstChild.textContent !== text) go.firstChild.textContent = text;
    go.classList.toggle("is-content", s.state !== "installed");
    go.classList.toggle("is-loading", busy);
    go.classList.toggle("is-failed", s.state === "error");
    // the line under the word: how big it is, how far it is, what went wrong
    if (s.state === "installed") delete go.dataset.sub;
    else go.dataset.sub = s.state === "error" ? s.error || "The download stopped" : s.state === "queued" ? "Click to cancel" : s.state === "downloading" ? `${C.size(s.done)} of ${C.size(s.total || s.bytes)}, click to cancel` : `${C.size(s.bytes)}, once for every drill on this map`;
    go.style.setProperty("--dl", C.percent(s) + "%");
    go.title = s.state === "error" ? s.error : go.classList.contains("is-loading") ? "Click to cancel" : s.state === "missing" ? "This drill needs a map you haven't downloaded" : "";
  }
  window.addEventListener("aim-content", (e) => {
    if (!root || e.detail.kind !== "map") return;
    const go = root.querySelector('.es-ml-go[data-act="start"]'), g = sel();
    if (go && g && S.map !== PL && g.v.mapId === e.detail.id) paintGo(go, g.v.mapId);
    const band = root.querySelector(`.es-ml-band[data-content-map="${e.detail.id}"]`);
    if (band) paintBandFiles(band, e.detail);
    paintDisk();
  });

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
    if (!p || !p.weapon || p.weapon === "melee") { slot.replaceChildren(); return; }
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
    root.querySelector(".es-ml-foot").append(pan);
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
  function paintTweaks(g, p) {
    const slot = root.querySelector(".es-ml-tweaks");
    if (!slot) return;
    const t = tweakOf(g.code);
    if (!p || !t) { slot.replaceChildren(); return; }
    const out = [];
    if (p.seconds) {
      const list = [...new Set([...LENGTHS, p.seconds])].sort((a, b) => a - b), now = t.seconds || p.seconds, at = list.indexOf(now);
      const row = el("div", "es-ml-step");
      const less = ibtn("", "chevron-l", "len", String(list[Math.max(0, at - 1)]), "Shorter"), more = ibtn("", "chevron", "len", String(list[Math.min(list.length - 1, at + 1)])), mid = el("div"), txt = el("span");
      less.disabled = at <= 0; more.disabled = at >= list.length - 1;
      less.setAttribute("aria-label", "Shorter round"); more.setAttribute("aria-label", "Longer round");
      txt.append(el("b", "", sayLen(now)), el("small", "", "Round"));
      mid.append(txt);
      row.append(less, mid, more);
      row.classList.add("is-short");
      if (now !== p.seconds) row.classList.add("is-changed"); // red value = not the drill's own length
      row.title = `Drill default: ${sayLen(p.seconds)}`;
      out.push(row);
    }
    if (/^Aim (Rush|Reflex)$/.test(g.v.map)) { // headshots-only-scope-v1: Aim Rush and Aim Reflex only
      const sw = btn("es-ml-flag", undefined, "heads");
      sw.setAttribute("role", "switch"); sw.setAttribute("aria-checked", String(!!t.heads)); sw.setAttribute("aria-label", "Headshots only");
      sw.title = "Only headshots hurt the bots. Body and leg hits do nothing.";
      sw.append(el("b", "", t.heads ? "On" : "Off"), el("small", "", "Headshots only"));
      out.push(sw);
    }
    if (trackCodes.has(g.code)) { // tracking-settings-v1
      const kind = trackCodes.get(g.code), ring = kind === "ring";
      for (const [k, label, list, def, tips0] of TRACK_ROWS) {
        if (kind === "air" ? k !== "trSpeed" && k !== "trBots" : k === "trBots") continue;
        const tips = kind === "air" && k === "trSpeed" ? { slow: "Hops at 7-9 m/s", normal: "Hops at 9-12 m/s", fast: "Hops at 11-14 m/s" } : tips0;
        const now = t[k] || def, at = Math.max(0, list.findIndex((x) => x[0] === now));
        const row = el("div", "es-ml-step");
        const less = ibtn("", "chevron-l", "track", `${k}:${list[Math.max(0, at - 1)][0]}`, "Previous"), more = ibtn("", "chevron", "track", `${k}:${list[Math.min(list.length - 1, at + 1)][0]}`, "Next"), mid = el("div"), txt = el("span");
        less.disabled = at <= 0; more.disabled = at >= list.length - 1;
        less.setAttribute("aria-label", `${label}: less`); more.setAttribute("aria-label", `${label}: more`);
        txt.append(el("b", "", list[at][1]), el("small", "", label));
        mid.append(txt); row.append(less, mid, more);
        if (now !== def) row.classList.add("is-changed");
        row.title = k === "trDist" ? (ring ? { near: "4 m circle", normal: "6 m circle", far: "9 m circle" } : { near: "5 m away", normal: "8 m away", far: "12 m away" })[now] : tips[now];
        out.push(row);
      }
      root.querySelector(".es-ml-gun")?.replaceChildren(); // no gun in these drills
      root.querySelector(".es-ml-guns")?.remove();
      root.querySelector(".es-ml-rank")?.remove(); // the bot doesn't shoot
    }
    slot.replaceChildren(...out);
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
    paintFacts(g, p);
    // r9 motion: until the plan is drawn the card shows the map's own art, washed (motion.css), never an empty black frame
    const art = mapArt(mapKey(g.v)), artUrl = art ? `url("${pick(art)}")` : "none";
    if (box.style.getPropertyValue("--vcm-plan-art") !== artUrl) box.style.setProperty("--vcm-plan-art", artUrl);
    if (plans.get(g.code) instanceof Promise) return; // keep the last map until this one is here
    const tok = (paintPlan.tok = (paintPlan.tok || 0) + 1);
    if (!p) { box.replaceChildren(); return; }
    const svg = drawPlan(p, box.clientWidth, box.clientHeight, full);
    if (!svg) { box.replaceChildren(); return; }
    // the minimap is decoded before the plan replaces what is there (an undecoded <image> drew as a black frame for ~0.3 s)
    const put = () => { if (tok !== paintPlan.tok || !root || !box.isConnected) return; if (!box.firstElementChild) svg.classList.add("vcm-plan-in"); box.classList.remove("is-model"); box.replaceChildren(svg); if (!full) model(box, g.code, () => tok === paintPlan.tok); };
    const mm = svg.querySelector("image")?.getAttribute("href"), ready = mm && decoded(mm);
    if (ready) ready.then(put); else put();
  }
  // plan-model-v1: over the flat map stands the drill's model (vc-ui/drillview.js), tilting up out of the plan. No model: the flat map stays.
  async function model(box, code, mine) {
    const V = window.__vcDrill; if (!V || !document.documentElement.hasAttribute("data-vc-native")) return;
    const p = await V.plan(code).catch(() => null); if (!p || p.field || !mine() || !box.isConnected) return;
    const cv = document.createElement("canvas"), o = { turn: -1.2, fw: 0.98, fh: 0.86, cy: 0.54, flat: 1, rest: 0.12, unit: 8, pad: 4 }; cv.className = "es-ml-model"; cv.setAttribute("aria-hidden", "true"); box.append(cv);
    const calm = matchMedia("(prefers-reduced-motion: reduce)").matches || document.documentElement.dataset.vcMotion === "off" || model.last === code; model.last = code;
    o.flat = 0; let best = null; // the side that shows the drill largest on an upright card
    for (const turn of [-1.2, -0.7, -1.9, -0.3, -2.4]) { o.turn = turn; const k = V.draw(cv, p, o)?.k || 0; if (!best || k > best[0] * 1.06) best = [k, turn]; }
    o.turn = best[1]; o.flat = calm ? 0 : 1; if (!best[0] || !V.draw(cv, p, o)) { cv.remove(); return; } box.classList.add("is-model"); if (calm) return;
    const t0 = performance.now() + 160, step = (t) => { if (!cv.isConnected) return; const k = Math.max(0, Math.min(1, (t - t0) / 620)); o.flat = Math.pow(1 - k, 3); V.draw(cv, p, o); if (k < 1) requestAnimationFrame(step); };
    requestAnimationFrame(step);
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
    const w = Math.max(x1 - x0, (y1 - y0) * asp, (mm ? 44 : 20) * per), h = w / asp, u = w / pw, L = (x0 + x1) / 2 - w / 2, Tp = (y0 + y1) / 2 - h / 2;
    const svg = shape("svg", { viewBox: [L, Tp, w, h].map((n) => n.toFixed(1)).join(" "), role: "img", "aria-label": "Where you start and where the bots are" });
    if (mm) svg.append(shape("image", { href: mm.src, x: 0, y: 0, width: mm.w, height: mm.h, filter: "url(#es-ml-flat)" }));
    // arena-plan-v1: arenas without a minimap, in the minimaps' colours: floor, thick wall lines, thin crate lines.
    const FLOOR = "#1f222a", WALL = "#545963", THIN = "#4e535f", VOID = "#0b0d11", thick = (u * 4.5).toFixed(2), thin = (u * 1.8).toFixed(2);
    if (p.floor && p.floor.length > 2) svg.append(shape("polygon", { points: p.floor.map((q) => `${X(q[0])},${Y(q[1])}`).join(" "), fill: FLOOR, stroke: WALL, "stroke-width": thick, "stroke-linejoin": "round" }));
    (p.holes || []).forEach((r, i) => svg.append(shape("rect", { x: X(r[0]), y: Y(r[1]), width: (r[2] - r[0]) * per, height: (r[3] - r[1]) * per, fill: i % 2 ? FLOOR : VOID, stroke: WALL, "stroke-width": thick })));
    for (const b of p.boxes) {
      const line = Math.min(b[2], b[3]) < 0.7, solid = !line && Math.max(b[2], b[3]) >= 8; // a wall, or a long block
      svg.append(shape("rect", { x: X(b[0]) - (b[2] * per) / 2, y: Y(b[1]) - (b[3] * per) / 2, width: b[2] * per, height: b[3] * per, fill: line ? WALL : solid ? VOID : FLOOR, stroke: line || solid ? WALL : THIN,
        "stroke-width": solid ? thick : line ? thin : thin, transform: `rotate(${((-b[4] * 180) / Math.PI).toFixed(1)} ${X(b[0])} ${Y(b[1])})` }));
    }
    const many = p.spots > p.count, at = (q) => `${X(q[0]).toFixed(1)},${Y(q[1]).toFixed(1)}`;
    for (const b of p.bots) if (b.length > 1) svg.append(shape("polyline", { points: b.map(at).join(" "), fill: "none", stroke: "#ff4655", "stroke-opacity": many ? 0.32 : 0.55, "stroke-width": (u * 1.6).toFixed(2), "stroke-linejoin": "round" }));
    for (const b of p.bots) svg.append(shape("circle", { cx: X(b[0][0]).toFixed(1), cy: Y(b[0][1]).toFixed(1), r: (u * (whole ? 4 : 5.5)).toFixed(2), fill: "#ff4655" }));
    for (const q of p.starts) svg.append(shape("path", { d: "M0-11 8.5 8.5 0 4.2-8.5 8.5Z", fill: "#fff", transform: `translate(${at(q).replace(",", " ")}) rotate(${((-q[2] * 180) / Math.PI).toFixed(1)}) scale(${(whole ? u * 0.8 : u).toFixed(3)})` }));
    return svg;
  }
  async function planSvg(code, w, h, whole) { // plan-share-v1
    planOf(code); const have = plans.get(code); const p = have instanceof Promise ? (await have, plans.get(code)) : have;
    return p ? drawPlan(p, w, h, !!whole) : null;
  }

  // row-icons-v1: the row's tools are icons; the word shows on hover.
  const ICONS = { out: "zoom-out", in: "zoom-in", fav: "bookmark", stats: "stats", rename: "edit", pl: "playlist-add" }; // playlist-v1: pl = Add to playlist
  function tool(act, icon, label, on) {
    const b = btn(`es-ml-tool${on ? " on" : ""}`, undefined, act);
    b.setAttribute("aria-label", label);
    if (act === "fav") b.setAttribute("aria-pressed", String(!!on));
    b.innerHTML = VCI(ICONS[icon]);
    b.append(el("span", "tip", label));
    return b;
  }

  function paintFacts(g, p) {
    const line = root.querySelector(".es-ml-facts");
    if (!line) return;
    const bots = window.__aimRushPicks?.get(g.code);
    // the plan's legend over the card: what the red dots and the arrow are, with their real numbers
    const key = root.querySelector(".es-ml-head"), kids = [];
    if (p && p.spots) {
      const n = bots ? bots.bots : p.count, dot = el("span", "bots"), extraSpots = p.spots > p.count && !bots;
      dot.append(el("i"), el("b", "", p.people ? count(n, "bot") : count(n, "target")));
      if (extraSpots) dot.append(el("small", "", `on ${p.spots} possible spots`));
      kids.push(dot);
    }
    if (p && p.starts?.length) { const st = el("span", "start"); st.append(el("i"), el("b", "", p.starts.length > 1 ? `${p.starts.length} possible starts` : "You start here")); kids.push(st); }
    key.replaceChildren(...kids);
    // drill-tweaks-v1: the round length has its own stepper now (paintTweaks)
    paintGuns(g, p); // the gun has its own button (start-weapon-v1)
    paintTweaks(g, p);
    const big4 = root.querySelector(".es-ml-big"); // the drill in numbers
    if (big4) {
      const t = tweakOf(g.code), len = t?.seconds || p?.seconds, n = bots ? bots.bots : p?.count;
      const rows = [[p?.people ? "Bots" : "Targets", p?.spots && n ? String(n) : ""], ["Possible spots", p?.spots > n ? String(p.spots) : ""], ["Round", len ? sayLen(len) : ""],
        ["Your starts", p?.starts?.length > 1 ? String(p.starts.length) : ""], ["Difficulty", g.vers.length > 1 && !g.explore ? "" : T(g.v.diff || "")]];
      big4.replaceChildren(...rows.filter((r) => r[1]).slice(0, 4).map(([k, v]) => { const r = el("div"); r.append(el("dt", "", k), el("dd", "", v)); return r; }));
    }
    const out = [];
    const tools = el("span", "es-ml-tools");
    if (p && p.map && p.bots.length) tools.append(full ? tool("whole", "in", "Zoom in") : tool("whole", "out", "Whole map"));
    tools.append(tool("fav", "fav", g.fav ? "Favorited" : "Favorite", g.fav), tool("stats", "stats", "Stats"));
    if (window.__aimPlaylist) tools.append(tool("addpl", "pl", "Add to playlist"));
    if (rank.cards?.get(g.code)?.renamable) tools.append(tool("rename", "rename", "Rename"));
    out.push(tools);
    const had = line.contains(document.activeElement) && document.activeElement.dataset.act;
    line.replaceChildren(...out);
    if (had) line.querySelector(`[data-act="${had}"]`)?.focus({ preventScroll: true });
  }

  function groupName(tag, g) {
    const title = el(tag, "", g.name);
    if (g.v.authored) title.setAttribute("data-aim-no-translate", "");
    return title;
  }

  // vc-ui: the lobby-load deck around the drill's flat map: the ready card's band, and two slot cards on each side:
  // the drills before and after this one (click = pick). The list goes round, so there is always a next one.
  function paintDeck(g) {
    root.querySelector(".es-ml-cardband small").textContent = g ? T(g.v.map) : "";
    root.querySelector(".es-ml-cardband b").textContent = g ? T(g.v.type) : "";
    const list = g ? shown() : [], n = list.length, at = list.findIndex((x) => x.key === g?.key);
    const slot = (k, side) => {
      const x = at >= 0 && n > 2 * Math.abs(k) ? list[(at + k + n) % n] : null;
      if (!x) { const e = el("div", "es-ml-slot is-empty"); e.style.setProperty("--k", Math.abs(k)); return e; }
      const b = btn(`es-ml-slot is-${side}`, undefined, "pick", x.key), pic = el("i", "pic");
      const src = x.v.src || mapArt(mapKey(x.v));
      if (src) pic.style.backgroundImage = `url("${pick(src)}")`;
      if (x.v.pos) pic.style.backgroundPosition = x.v.pos;
      b.style.setProperty("--k", Math.abs(k));
      b.title = x.name;
      const best = x.v.best || (x.runs?.best && !isTimed(x) ? big(x.runs.best) : "");
      b.append(pic, groupName("b", x), el("small", "", S.map ? T(x.v.type) : T(x.v.map)), el("em", best ? "is-best" : "", best ? `Best ${best}` : x.played ? "Played" : "Not played yet"));
      planSvg(x.code, 130, 300).then((svg) => { if (svg && b.isConnected) { svg.setAttribute("aria-hidden", "true"); pic.after(svg); } }); // its own flat map: every drill on a map looks different
      return b;
    };
    root.querySelector(".es-ml-slots.is-l").replaceChildren(slot(-2, "l"), slot(-1, "l"));
    root.querySelector(".es-ml-slots.is-r").replaceChildren(slot(1, "r"), slot(2, "r"));
  }
  function swap() { // vc-ui: one short re-entry of the ready card when the drill changes
    if (!root) return;
    root.classList.remove("is-swap"); void root.offsetWidth; root.classList.add("is-swap");
    clearTimeout(swap.t); swap.t = setTimeout(() => root?.classList.remove("is-swap"), 900);
  }

  // the drill card's lower half: your last score against your best, the last runs as bars, what is known about
  // the drill, and the lobby's keys. Reads the same run log as the stats sheet (runsOf); pure display.
  function intel(g) {
    const box = el("div", "es-ml-intel"), { timed, runs } = runsOf(g), list = runs.slice(-14);
    const fmt = (n) => (timed ? `${n.toFixed(1)}s` : big(n));
    if (list.length) {
      const all = runs.map((r) => (timed ? r.seconds : r.score)), vals = all.slice(-14), best = timed ? Math.min(...all) : Math.max(...all), last = all[all.length - 1], lo = Math.min(...vals), hi = Math.max(...vals);
      const gap = timed ? (last - best) / best : (best - last) / best, top = el("div", "es-ml-now");
      const a = el("div"), z = el("div");
      a.append(el("small", "", "Your best"), el("b", "", fmt(best)));
      z.append(el("small", "", `Last, ${ago(runs[runs.length - 1].createdAt).toLowerCase()}`), el("b", "", fmt(last)));
      top.append(a, z);
      const prev = all.slice(-6, -1), avg = prev.reduce((x, y) => x + y, 0) / (prev.length || 1), better = timed ? last < avg : last > avg;
      const say = last === best && all.length > 1 ? "Your last round was your best one." : !prev.length ? "One round so far. Play it again to compare." : `${Math.round(Math.abs(last - avg) / avg * 100)}% ${better ? "above" : "below"} your last ${prev.length === 1 ? "round" : `${prev.length} rounds`}, ${Math.max(1, Math.round(gap * 100))}% off your best.`;
      const line = el("p", `es-ml-say ${last === best || better ? "is-up" : ""}`, say);
      const bars = el("div", "es-ml-bars");
      vals.forEach((v, i) => {
        const k = hi === lo ? 1 : timed ? (hi - v) / (hi - lo) : (v - lo) / (hi - lo), b = el("i", `${v === best ? "is-best" : ""}${i === vals.length - 1 ? " is-last" : ""}`);
        b.style.setProperty("--h", (0.14 + 0.86 * k).toFixed(3));
        b.title = `${fmt(v)}, ${ago(list[i].createdAt)}`;
        bars.append(b);
      });
      const cap = el("div", "es-ml-cap");
      cap.append(el("span", "", runs.length > list.length ? `Last ${list.length} of ${runs.length} rounds` : count(runs.length, "round")), el("span", "", "Latest"));
      box.append(top, line, bars, cap);
    } else {
      const empty = el("div", "es-ml-iempty");
      empty.append(el("b", "", "Not played yet"), el("span", "", "Your first round sets the score to beat."));
      box.append(empty);
    }
    box.append(el("dl", "es-ml-big")); // filled by paintFacts once the drill's plan is read
    const spec = el("dl", "es-ml-spec"), sec = window.__aimHours?.get().codes?.[g.code] || 0; // hours-played-v1
    const rows = [["Time here", sec >= 60 ? window.__aimHours.say(sec) : ""], ["Rounds by everyone", g.plays ? big(g.plays) : ""]];
    for (const [k, v] of rows) if (v) { const r = el("div"); r.append(el("dt", "", k), el("dd", "", v)); spec.append(r); }
    if (spec.childElementCount) box.append(spec);
    const keys = el("div", "es-ml-keys");
    for (const [k, t] of [["\u2191\u2193", "Pick"], ["Enter", "Start"], ["/", "Search"]]) { const kb = el("kbd", "", k === "\u2191\u2193" ? undefined : k); if (k === "\u2191\u2193") kb.innerHTML = VCI("caret-u") + VCI("caret-d"); keys.append(kb, el("span", "", t)); }
    box.append(keys);
    return box;
  }

  function paintStage() {
    if (S.map === PL) { PLX().stage(root.querySelector(".es-ml-plan"), root.querySelector(".es-ml-foot")); return; } // playlist-v3
    const foot = root.querySelector(".es-ml-foot"), g = sel();
    paintDeck(g);
    if (!g) { foot.replaceChildren(); root.querySelector(".es-ml-plan").replaceChildren(); return; }
    const who = el("div", "es-ml-who"), title = groupName("h1", g), art = el("i", "es-ml-art");
    title.title = desc(g.v);
    if (g.v.src) { art.style.backgroundImage = `url("${pick(g.v.src)}")`; if (g.v.pos) art.style.backgroundPosition = g.v.pos; } // vc-ui: the drill card's picture header
    const line = el("p", "es-ml-kind");
    line.append(el("span", "", T(g.v.map)), el("span", "", T(g.v.type)));
    who.append(art, line, title);
    // description-v1 (3 Dec 2026): My scenarios (downloaded workshop drills, Creator drills) show their creator's description
    // under the name, one line; the whole text on hover.
    // every drill shows it (up to three lines), so you know what you are starting.
    if (desc(g.v)) {
      const d = el("p", "es-ml-desc", desc(g.v));
      d.title = desc(g.v);
      if (g.v.authored) d.setAttribute("data-aim-no-translate", "");
      who.append(d);
    }
    who.append(el("div", "es-ml-facts"), intel(g));
    foot.replaceChildren(who, controls(g));
    paintPlan();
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
      g.append(shape("circle", { cx: x, cy: y, r: 13, fill: "transparent" }), shape("circle", { cx: x, cy: y, r: list.length > 12 ? 4 : 5, fill: best ? "#ff4655" : "#0c0f14", stroke: best ? "#ff4655" : "#eceef1", "stroke-width": 2 }),
        label(Math.min(R - 22, Math.max(L + 22, x)), y < top + 60 ? y + 27 : y - 15, say(n), "middle", "tip"));
      svg.append(g);
    });
    if (list.length > 1) svg.append(label(0, H - 8, "Oldest", "start"), label(W, H - 8, "Latest", "end"));
    return svg;
  }
  function stats(g) {
    document.querySelector(".es-ml-stats")?.remove();
    const { runs, timed } = runsOf(g), from = document.activeElement;
    const wrap = el("div", "es-ml-stats"), pan = el("div", "pan"), x = el("button", "x"); x.innerHTML = VCI("close");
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
    const h1 = root.querySelector(".es-ml-foot h1");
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
    const had = menu;
    if (a === "replays") return window.__aimReplays?.open(); // replays-home-v1: over the picker; Esc comes back to it
    if (a === "kind") return pickKind(val); // the picker stays open
    if (a !== "menu") menu = "";
    if (a === "create") return location.assign("/studio/");
    if (a === "resume") { // the picker's "carry on": that drill, on its own map
      const x = byKey.get(val);
      if (!x) return paintFilters();
      S.map = x.v.map; S.only = S.q = ""; if (S.type !== x.v.type) S.type = ""; S.sel = val; S.at[S.map] = val; full = false;
      root.querySelector(".es-ml-search input").value = "";
      paint(false); save();
      root.querySelector(".es-ml-row.on")?.scrollIntoView({ block: "nearest" });
      document.activeElement?.blur?.();
      return;
    }
    // playlist-v3: rows, New, and every button playlist.js puts in the stage (data-act="pl", data-val = what).
    if (a === "plpick") { PLX()?.select(val); root.querySelectorAll(".es-ml-row").forEach((r) => r.classList.toggle("on", r.dataset.val === val)); paintStage(); return; }
    if (a === "plnew") { PLX()?.create(); paint(); return; }
    if (a === "pl") { PLX()?.act(val, b); return; }
    if (a === "start" && S.map === PL) { PLX()?.play(); return; }
    if (a === "gun") {
      const p = planOf(g.code);
      menu = "gun";
      if (p) { setGun(g, p, val); paintGuns(g, p); root.querySelector(`.es-ml-guns [data-val="${val}"]:not(:disabled)`)?.focus({ preventScroll: true }); }
      return;
    }
    if (had === "gun" && a !== "menu") root.classList.remove("is-gun");
    if (a === "menu") { menu = had === val ? "" : val; paintFilters(); if (menu === "map") root.querySelector(".es-ml-band.on")?.focus({ preventScroll: true }); return; }
    if (a === "pick") { S.sel = val; S.at[S.map] = val; full = false; save(); if (had) paintFilters(); root.querySelectorAll(".es-ml-row").forEach((r) => r.classList.toggle("on", r.dataset.val === val)); root.querySelector(".es-ml-row.on")?.scrollIntoView({ block: "nearest" }); paintStage(); swap(); return; }
    // Picking a map: the picker slides away and the list shows that map (no leftover search or filter), with the drill
    // picked there last time, or its first one, ready on the right.
    if (a === "map") {
      S.map = val; S.only = S.q = ""; S.sel = S.at[val] || ""; full = false;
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
    if (a === "mapfiles") return void deleteMap();
    if (!g) return;
    if (a === "ver") { opened.delete(g.key); S.ver[g.key] = val; g.code = val; g.v = byCode.get(val); save(); return paint(); }
    if (a === "whole") { full = !full; return paintPlan(); }
    if (a === "start") {
      const C = window.__aimContent, map = g.v.mapId, s = C?.map(map).state;
      if (s === "missing" || s === "error") return void C.download("map", map);
      if (s === "queued" || s === "downloading") return void C.cancel("map", map);
    }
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

  // vc-ui: one-shot entries, played by lobby.css on a class. vc-intro = the lobby-load clip (first lobby of the
  // session, once the startup screen lifts), vc-enter = back from the picker or a round, vc-fanin = the picker opens.
  const INTRO_MS = { "vc-intro": 3000, "vc-enter": 1300, "vc-fanin": 1500 };
  const still = () => !!(window.__vcChoreo?.motionOff?.(document) || document.documentElement.dataset.esUi === "performance");
  function intro(kind) {
    const r = root;
    if (!r) return;
    for (const k in INTRO_MS) r.classList.remove(k);
    if (still() || document.body.classList.contains("al-training-active")) return;
    void r.offsetWidth;
    r.classList.add(kind);
    clearTimeout(intro.t);
    intro.t = setTimeout(() => r.classList.remove(kind), INTRO_MS[kind]);
  }
  let introPlayed = false;
  function firstIntro() {
    if (introPlayed || !root) return;
    if (document.querySelector(".es-startup:not(.su-cover):not(.is-done)")) return; // aim-startup-done calls again
    introPlayed = true;
    intro("vc-intro");
  }
  addEventListener("aim-startup-done", firstIntro);
  addEventListener("aim-local-result", () => { signature = ""; }); // scores and "last played" on the rows and banners follow the new round
  // replays-home-v1: a replay source connected, left or sent new matches: the Replays strip shows the new count.
  addEventListener("aim-replays-changed", () => { if (root?.isConnected && menu === "map" && !document.body.classList.contains("al-training-active")) { const f = root.querySelector(".es-ml-fan"), y = f?.scrollTop; paintFilters(); if (f) f.scrollTop = y; } });
  // nav-ghost-v1: hold the remounted picker hidden (.vcm-wait, match-lobby.css) until scene() has its decoded art, then play
  // vc-fanin once. A reveal that comes after the user already switched tabs again (window.__vcNav token) is dropped.
  function waitFan() {
    const r = root, nav = window.__vcNav?.token?.() ?? 0;
    if (still()) return;
    r.classList.add("vcm-wait");
    const go = () => {
      if (!r.classList.contains("vcm-wait")) return;
      r.classList.remove("vcm-wait");
      if (r === root && r.isConnected && (window.__vcNav?.token?.() ?? 0) === nav) intro("vc-fanin");
    };
    r.__vcRelease = go;
    setTimeout(go, 600);
  }
  window.__vcLobbyIntro = (kind = "vc-intro") => intro(kind);

  function mount(view) {
    root = el("div", "es-ml");
    root.innerHTML = `<svg class="es-ml-defs" width="0" height="0" aria-hidden="true"><filter id="es-ml-flat" color-interpolation-filters="sRGB" x="0" y="0" width="1" height="1"><feColorMatrix type="saturate" values="0"/><feComponentTransfer><feFuncR type="discrete" tableValues=".12 .12 .12 .12 .125 .125 .14 .26 .33 .33"/><feFuncG type="discrete" tableValues=".135 .135 .135 .135 .14 .14 .155 .28 .35 .35"/><feFuncB type="discrete" tableValues=".165 .165 .165 .165 .17 .17 .19 .32 .39 .39"/></feComponentTransfer></filter></svg>
<div class="es-ml-side"><button type="button" class="es-ml-banner" data-act="menu" data-val="map"></button><button type="button" class="es-ml-disk" data-act="mapfiles" hidden></button><div class="es-ml-tabs"></div><div class="es-ml-list"></div>
<div class="es-ml-under"><label class="es-ml-search">${VCI("search")}<input type="text" placeholder="Search drills" aria-label="Search drills" spellcheck="false"></label><div class="es-ml-sort"></div></div></div>
<section class="es-ml-stage"><div class="es-ml-head"></div>
<div class="es-ml-deck"><div class="es-ml-slots is-l"></div><div class="es-ml-card"><div class="es-ml-plan"></div><div class="es-ml-cardband" aria-hidden="true"><small></small><b></b></div><i class="es-ml-tip" aria-hidden="true"></i></div><div class="es-ml-slots is-r"></div></div><div class="es-ml-foot"></div></section>
<div class="es-ml-scene" aria-hidden="true"><i></i><header><div class="ttl"><p class="lead"></p><h2 class="vc-sh-title"></h2></div><div class="es-ml-factrow"></div></header></div><div class="es-ml-fan" inert></div>`;
    // vc-ui: behind everything the map's own art, with one coral and one indigo plane of light over it.
    root.insertAdjacentHTML("afterbegin", `<div class="es-ml-bg" aria-hidden="true"><i class="art"></i><i class="sh a"></i><i class="sh b"></i></div>`);
    root.querySelector(".es-ml-banner").addEventListener("pointerenter", () => {
      const g = S.map && groups.find((x) => x.v.map === S.map);
      warm(g ? mapKey(g.v) : "all");
    });
    const planBox = root.querySelector(".es-ml-plan");
    new ResizeObserver(() => { if (root && groups.length) paintPlan(); }).observe(planBox);
    new MutationObserver(() => planBox.classList.toggle("has-plan", !!planBox.querySelector(":scope > svg"))).observe(planBox, { childList: true }); // motion.css: art until a plan is drawn (was :has(> svg))
    root.querySelector("input").addEventListener("input", (e) => { S.q = e.target.value; paint(false); });
    root.querySelector("input").addEventListener("keydown", (e) => {
      if (e.key === "Escape") { e.target.value = ""; S.q = ""; e.target.blur(); paint(false); }
      if (!/^(ArrowUp|ArrowDown|Enter)$/.test(e.key)) e.stopPropagation();
    });
    root.addEventListener("click", (e) => {
      const b = e.target.closest("button[data-act]");
      if (b && !b.disabled) act(b);
      else if (menu && menu !== "map" && !e.target.closest(".es-ml-guns")) { menu = ""; paintFilters(); }
    });
    root.addEventListener("dblclick", (e) => { if (e.target.closest(".es-ml-row")) root.querySelector(".es-ml-go")?.click(); });
    // nav-ghost-v1: a remount while the picker is the open menu (back from another tab) starts in the picker.
    // Before, the new root drew the drill deck with the vc-enter intro and paint() then faded it out for the fan a few
    // frames later: a drill the user never asked for appeared and went away on every quick tab switch.
    const fan = menu === "map";
    if (fan) { root.__vcScene = true; root.classList.add("is-fan"); document.documentElement.classList.add("es-ml-picker"); root.querySelector(".es-ml-side").inert = root.querySelector(".es-ml-stage").inert = true; }
    view.append(root);
    document.documentElement.classList.add("es-ml-on");
    if (!introPlayed) firstIntro();
    else if (fan) waitFan(); // the picker's entry waits for its map art (scene() releases it), at most 600 ms
    else intro("vc-enter");
  }

  // Keys: / search, up / down pick, Enter start. Only while the lobby page is in front.
  const free = () => root?.isConnected && !document.documentElement.classList.contains("aim-trainer-open") && root.checkVisibility?.() && !document.pointerLockElement && !document.body.classList.contains("al-training-active")
    && !document.querySelector(".al-wkr, .es-workshop-scrim, .hall-dialog, [role=dialog], [aria-modal=true]");
  document.addEventListener("keydown", (e) => {
    if (e.ctrlKey || e.altKey || e.metaKey || !free()) return;
    const inSearch = e.target === root.querySelector(".es-ml-search input");
    if (!inSearch && /^(INPUT|TEXTAREA|SELECT)$/.test(e.target.tagName)) return;
    if (menu === "map" && !/^(Arrow(Up|Down|Left|Right)|Escape)$/.test(e.key)) return;
    if (e.key === "/" && !inSearch) { e.preventDefault(); e.stopPropagation(); root.querySelector("input").focus(); return; }
    if (e.key === "Escape" && menu) { menu = ""; paintFilters(); return; }
    if (e.key === "Enter" && (inSearch || e.target === document.body || e.target.closest?.(".es-ml-row"))) { e.preventDefault(); root.querySelector(".es-ml-go")?.click(); return; }
    if (menu === "map") { // left / right along the banners and the dock, up / down between the two (the nearest one)
      if (!e.key.startsWith("Arrow")) return;
      const bands = [...root.querySelectorAll(".es-ml-band")], cur = document.activeElement, at = bands.indexOf(cur);
      e.preventDefault();
      const ci = cur?.dataset.act === "kind" ? [...cur.parentElement.children] : null; // on a drill type: left / right along the row, down to the banners
      if (ci && e.key !== "ArrowDown") { if (e.key !== "ArrowUp") ci[Math.min(ci.length - 1, Math.max(0, ci.indexOf(cur) + (e.key === "ArrowRight" ? 1 : -1)))].focus(); return; }
      if (at < 0) { (root.querySelector(".es-ml-band.on") || bands[0])?.focus(); return; }
      if (e.key === "ArrowLeft" || e.key === "ArrowRight") { bands[Math.min(bands.length - 1, Math.max(0, at + (e.key === "ArrowRight" ? 1 : -1)))].focus(); return; }
      const mid = (x) => { const r = x.getBoundingClientRect(); return r.left + r.width / 2; }, x0 = mid(cur);
      const chips = [...root.querySelectorAll(".es-ml-kinds button")], up = e.key === "ArrowUp";
      const near = (list) => list.slice().sort((a, b) => Math.abs(mid(a) - x0) - Math.abs(mid(b) - x0))[0]?.focus();
      if (cur.classList.contains("is-map") && up) return near(chips); // the drill types sit above the banners
      const inDock = cur.classList.contains("is-mode");
      if (inDock === (e.key === "ArrowDown")) return;
      bands.filter((x) => x.classList.contains("is-mode") !== inDock).sort((a, b) => Math.abs(mid(a) - x0) - Math.abs(mid(b) - x0))[0]?.focus();
      return;
    }
    if (e.key !== "ArrowDown" && e.key !== "ArrowUp") return;
    if (S.map === PL) { e.preventDefault(); PLX()?.step(e.key === "ArrowDown" ? 1 : -1, "", S.q); paint(); root.querySelector(".es-ml-row.on")?.scrollIntoView({ block: "nearest" }); return; }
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
      if (root) { root = null; signature = ""; document.documentElement.classList.remove("es-ml-on", "es-ml-picker"); }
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
    if (!booted && !store.get(PICKS, null)) menu = "map";
    // lobby-launch-maps-v1 (30 Nov 2026, user): each time the game starts, the lobby opens on the map picker with
    // All maps, not on the map picked last time. sessionStorage lives until the game closes, so coming back from a
    // round keeps the map you were on.
    // creator-back-picker-v1: the Creator's Lobby button opens the lobby on the map picker.
    if (!booted) try { if (sessionStorage.getItem("es-ml-picker")) { sessionStorage.removeItem("es-ml-picker"); menu = "map"; } } catch {}
    if (!booted) { let first = false; try { first = !sessionStorage.getItem("es-ml-launched"); sessionStorage.setItem("es-ml-launched", "1"); } catch {} if (first) { S.map = S.type = S.only = ""; menu = "map"; save(); } }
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
    // drills-browser-v1 (vc-ui/workshop.js): a drill picked in the Drills browser is shown here, list on All maps.
    select(code) {
      const g = groups.find((x) => x.vers.some((y) => y.code === code));
      if (!g || !root) return false;
      S.map = S.type = S.only = S.q = ""; menu = ""; full = false;
      const i = root.querySelector(".es-ml-search input"); if (i) i.value = "";
      S.sel = g.key; opened.set(g.key, code); signature = ""; save(); read(document.querySelector("section.al-wk") || root.parentElement); paint(false);
      root.querySelector(".es-ml-row.on")?.scrollIntoView({ block: "nearest" });
      return true;
    },
    // lobby-filter-v1: the drill list, filtered: filter({ type: "Pre-aim", map: "Ascent" }); both optional, words as in
    // drills(). For the picker's type names. false = nothing to show for that pick (the list stays as it is).
    filter({ type = "", map = "" } = {}) {
      if (!root || !groups.some((g) => (!map || g.v.map === map) && (!type || g.v.type === type))) return false;
      S.map = map; S.type = type; S.only = S.q = ""; menu = ""; full = false;
      const i = root.querySelector(".es-ml-search input"); if (i) i.value = "";
      const list = shown(); if (!list.some((g) => g.key === S.sel)) S.sel = list[0].key;
      save(); paint(false);
      root.querySelector(".es-ml-row.on")?.scrollIntoView({ block: "nearest" });
      return true;
    },
    // playlist-v3: open the Playlists map (from Add to playlist, the end of a run, the paused bar).
    showPlaylists() { if (!root) return; S.map = PL; S.only = S.q = ""; menu = ""; full = false; const i = root.querySelector(".es-ml-search input"); if (i) i.value = ""; save(); paint(false); },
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

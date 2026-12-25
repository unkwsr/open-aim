// vc-ui workshop: the Community Workshop tab as ONE drill browser (r9, drills-browser-v1). Premade
// (VALORANT Training) drills, your own Creator drills, AI · drills from Coach and community drills share one list, one
// search, one set of filters and one sort; the source is a quiet tag on each card. Premade drills paint at once from the
// local list (/prod-api/.../workshop); the community catalog (/prod-api/.../pw/items) streams in after without blocking.
// Favorites are not a page: a star on every card, a pinned Saved row on top and a Saved filter (the game's own store,
// localStorage "aim-offline-favorites-v1": ws-<code> premade, pw-<code> community; the top bar's Favorites opens here).
// The game's page (section.pw, Vue) stays mounted underneath for what it still owns: the drill panel (?pw=<code>
// drawer), Review uploads / Refresh and its router. Ranked (leaderboards.js, section.pw.es-lb-on) is one click away in
// the header and replaces this view in place; Esc comes back.
// r9 bug fix: leaderboards.js opened the tab on Ranked (pw.es-lb-on hides everything but the Ranked page) while this
// view hid everything but itself (pw.vcw-on): with both on, the tab showed nothing (only with the desktop API, so not
// in a plain browser).
(() => {
  if (window.__vcWorkshop) return;
  window.__vcWorkshop = true;
  const ROOT = document.documentElement;
  if (!ROOT.hasAttribute("data-vc-native")) return;
  // drills-mode-v1: the one-list browser is optional (Settings > General > "Drills browser"), so the classic Community
  // Workshop layout keeps working and this file can be left out as a whole. localStorage "vc-workshop": "0" = separate
  // tabs (the game's own Community Workshop, untouched), anything else = one list (default). Switches live: off unmounts
  // this view and gives section.pw back to the game.
  const MODE_KEY = "vc-workshop";
  const enabled = () => { try { return localStorage.getItem(MODE_KEY) !== "0"; } catch { return true; } };
  // leaderboards.js: land on the drills (one list) or on the classic page (separate tabs)
  Object.defineProperty(window, "__vcDrills", { configurable: true, get: enabled });

  const api = window.__aimDesktop?.workshop || null;
  const T = (s) => (window.__aimLang && typeof window.__aimLang.t === "function" ? window.__aimLang.t(s) : s);
  const sourceText = (n) => window.__aimLang?.sourceText?.(n) ?? n?.textContent ?? "";
  const ITEMS = "/prod-api/api/v1/public/val/aimlab/pw/items";
  const STOCK = "/prod-api/api/v1/public/val/aimlab/workshop";
  const FAV_KEY = "aim-offline-favorites-v1";
  const MAPS = { ascent: "Ascent", bonsai: "Split", triad: "Haven", plummet: "Summit", jam: "Lotus", infinity: "Abyss", rook: "Corrode",
    duality: "Bind", juliett: "Sunset", pitt: "Pearl", port: "Icebox", canyon: "Fracture", foxtrot: "Breeze" };
  const MODES = { aimrush1: "Aim Rush", aimrush2: "Aim Rush", boxyard: "Aim Rush", fastreflex: "Aim Reflex", range: "Range" };
  // map-cover-v1: every map takes its pictures from drill-catalog.js, best first; a card walks down the list when one is
  // missing. (Abyss was not in this file's own list of maps with a cover, so its drills had an empty card.)
  const CAT = window.__aimDrillCatalog;
  const HERO_MAPS = new Set(["ascent", "bonsai", "canyon", "duality", "jam", "juliett", "pitt", "plummet", "port", "rook", "triad"]);
  const TYPES = { aim: "Pre-aim", hold: "Angle holding", flash: "Anti-flash", ball: "Fundamentals", basic: "Fundamentals", moment: "Scenarios" };
  const WEAPONS = { vandal: "Vandal", phantom: "Phantom", sheriff: "Sheriff", operator: "Operator", ghost: "Ghost", guardian: "Guardian",
    warden: "Warden", bandit: "Bandit", marshal: "Marshal", classic: "Classic", spectre: "Spectre", outlaw: "Outlaw" };
  const SRC = { stock: "Premade", community: "Community", mine: "Yours", ai: "AI Coach" };
  const coachOn = () => ROOT.dataset.vcCoach === "on";
  const V = window.__vcDrill; // drillview.js: the drill's layout as a picture, and your stored runs
  const newest = (a, b) => b.time - a.time;
  const rec = (d) => V.record(d.vers ? d.vers.map((v) => v.code) : [d.code]);
  const lastPlayed = (d) => rec(d)?.lastAt || 0;
  const gapOf = (d) => { const r = rec(d); return r && r.last != null ? r.share(r.last) : 9; };
  const SORTS = {
    rec: (a, b) => a.order - b.order,
    plays: (a, b) => (b.plays - a.plays) || newest(a, b),
    new: newest,
    liked: (a, b) => (b.likes - a.likes) || (b.week - a.week) || (b.plays - a.plays),
    az: (a, b) => a.title.localeCompare(b.title),
    last: (a, b) => (lastPlayed(b) - lastPlayed(a)) || a.order - b.order,
    gap: (a, b) => (gapOf(a) - gapOf(b)) || a.order - b.order,
    map: (a, b) => mapLabel(a.mapId).localeCompare(mapLabel(b.mapId)) || a.order - b.order,
  };
  // id, label, what it does (shown in the list)
  const SORT_LABELS = [["rec", "Recommended", "Premade and community, mixed"], ["map", "By map", "One section per map"], ["last", "Last played", "Your latest drills first"], ["gap", "Off your best", "Where your last run fell furthest short"],
    ["plays", "Most played", "By everyone's plays"], ["new", "Newest", "Latest uploads first"], ["liked", "Most liked", "Community likes"], ["az", "A–Z", "By name"]];
  const PAGE = 36;

  const playing = () => !!document.pointerLockElement || !!document.querySelector(".al-trainer-shell.al-session-active") ||
    document.body?.classList.contains("al-training-active");
  const reduced = () => window.__vcChoreo?.motionOff?.(document) || ROOT.getAttribute("data-vc-motion") === "reduced";
  const el = (tag, cls, text) => { const n = document.createElement(tag); if (cls) n.className = cls; if (text != null) n.textContent = text; return n; };
  const btn = (cls, text, onClick, label) => {
    const b = el("button", cls);
    b.type = "button";
    if (text != null) b.append(el("span", "", text));
    if (label) { b.setAttribute("aria-label", label); b.title = label; }
    if (onClick) b.addEventListener("click", onClick);
    return b;
  };
  const chev = () => el("i", "vc-chev");
  const svg = (name, size = 16) => { // icons v1: the one vc-ui set (sprite from vc-ui/icons.js)
    const s = document.createElementNS("http://www.w3.org/2000/svg", "svg");
    s.setAttribute("viewBox", "0 0 24 24"); s.setAttribute("width", size); s.setAttribute("height", size);
    s.setAttribute("class", `vci vci-${name}`); s.setAttribute("aria-hidden", "true"); s.setAttribute("focusable", "false");
    s.style.width = s.style.height = size + "px";
    const u = document.createElementNS("http://www.w3.org/2000/svg", "use"); u.setAttribute("href", `#vci-${name}`); s.append(u);
    return s;
  };
  const compact = (n) => (n >= 1e6 ? (n / 1e6).toFixed(1).replace(/\.0$/, "") + "M" : n >= 10000 ? Math.round(n / 1000) + "K" : n >= 1000 ? (n / 1000).toFixed(1).replace(/\.0$/, "") + "K" : String(n || 0));
  const hash = (s) => { let h = 7; for (const c of String(s)) h = (h * 31 + c.charCodeAt(0)) >>> 0; return h; };
  const short = (code) => String(code || "").slice(0, 6).toUpperCase();
  const lc = (c) => String(c || "").toLowerCase();
  const mapLabel = (mapId) => (mapId ? T(MAPS[mapId] || MODES[mapId] || mapId) : T("Range"));
  const weapon = (w) => (w ? WEAPONS[w] || w[0].toUpperCase() + w.slice(1) : "");
  const length = (s) => (s >= 60 && s % 60 === 0 ? s / 60 + "m" : s + "s");

  // ---- state ----
  const S = { items: [], stockRaw: [], loaded: false, failed: false, stockLoaded: false, src: "", saved: false, map: "", type: "", state: "", shelf: "", sort: "rec", q: "", shown: PAGE,
    hero: 0, heroCodes: [], identity: undefined, offline: false, downloads: new Set(), favs: new Set(), introDone: false };
  const narrowed = () => !!(S.q.trim() || S.map || S.src || S.saved || S.type || S.state);

  // ---- favorites: the game's own store, so the lobby, the drill panel and this view agree ----
  function readFavs() {
    try { const a = JSON.parse(localStorage.getItem(FAV_KEY) || "[]"); S.favs = new Set(Array.isArray(a) ? a : []); } catch { S.favs = new Set(); }
  }
  const favId = (d, code = d.code) => (d.src === "community" ? "pw-" : "ws-") + code;
  const isFav = (d) => (d.vers || [{ code: d.code }]).some((v) => S.favs.has(favId(d, v.code)));
  let vueStale = false;
  function toggleFav(d) {
    readFavs();
    const on = !isFav(d);
    const ids = on ? [favId(d)] : (d.vers || [{ code: d.code }]).map((v) => favId(d, v.code));
    for (const id of ids) on ? S.favs.add(id) : S.favs.delete(id);
    try { localStorage.setItem(FAV_KEY, JSON.stringify([...S.favs])); } catch { toast(T("Could not save the favorite.")); return; }
    vueStale = true;
    syncVueFavs();
    paintFavs();
    paintSaved(true);
    paintBar();
    if (S.saved) paintGrid(false);
  }
  // The game keeps its favorites in a Vue ref it reads once. Any of its own star buttons rewrites that ref from storage:
  // one press flips a drill there and in storage, a second press flips it back, which leaves storage as we wrote it and
  // the game's list equal to it. Hidden Workshop cards are always there with the catalog; else the lobby's cards, later.
  function syncVueFavs() {
    if (!vueStale) return;
    const b = document.querySelector("section.pw .pw-card-heart, section.al-wk .al-wk-card .al-wk-fav");
    if (!b) return;
    vueStale = false;
    b.click(); b.click();
  }

  // ---- data ----
  let loadingStock = null, loading = null;
  function loadStock(force) {
    if (loadingStock && !force) return loadingStock;
    loadingStock = fetch(STOCK).then((r) => r.json()).then((r) => { S.stockRaw = Array.isArray(r?.data) ? r.data : []; })
      .catch(() => {}).then(() => { S.stockLoaded = true; rebuild(); render("stock"); });
    return loadingStock;
  }
  function load(force) {
    if (loading && !force) return loading;
    loading = (async () => {
      S.failed = false;
      const all = [];
      for (let page = 1; page <= 20; page++) {
        const r = await fetch(`${ITEMS}?pageNum=${page}&pageSize=100&sort=LATEST`).then((x) => x.json()).catch(() => null);
        if (!r) { if (page === 1) S.failed = true; break; }
        const list = r?.data?.list || [];
        all.push(...list);
        if (list.length < 100 || all.length >= (r?.data?.total || 0)) break;
      }
      S.items = all.filter((i) => i && i.code);
      S.loaded = true;
      window.__vcWorkshopItems = S.items; // workshop-3d-covers.js reads it for our cards
      window.dispatchEvent(new Event("aim-workshop-items"));
      rebuild();
      render("community");
      return S.items;
    })();
    return loading;
  }
  function loadDownloads() {
    if (!api?.downloads) return;
    api.downloads().then((list) => { S.downloads = new Set((list || []).map(lc)); rebuild(); paintDownloads(); }).catch(() => {});
  }
  function loadIdentity() {
    if (!api?.status) { S.identity = null; return; }
    api.status().then((s) => { S.identity = s?.user || null; S.offline = !!s?.offline; paintAccount(); })
      .catch(() => { S.identity = null; paintAccount(); });
  }

  // One shape for every drill: { key, code, src, title, mapId, kind, by, desc, plays, likes, week, time, facts, vers, ... }
  let ALL = [], byKey = new Map();
  function rebuild() {
    const community = new Map(S.items.map((i) => [lc(i.code), i]));
    const out = [], groups = new Map();
    let order = 0;
    for (const i of S.items) {
      out.push({ key: "c:" + i.code, code: i.code, src: "community", title: i.title || T("Untitled creation"), mapId: i.mapId || null,
        kind: TYPES[i.type] ? T(TYPES[i.type]) : i.mapId ? "" : T("Target scene"), by: i.authorName || "", desc: i.description || "", plays: i.plays || 0, likes: i.favorites || 0,
        week: i.playersWeek || 0, time: Date.parse(String(i.publishedTime || "").replace(" ", "T") + "Z") || 0, facts: i.facts || {},
        featured: !!i.featured, coach: !!i.coach, ranked: !!i.ranked, fresh: !!i.fresh, item: i, order: 5000 + order++ });
    }
    for (const r of S.stockRaw) {
      const code = r?.shareCode;
      if (!code || community.has(lc(code))) continue;
      const name = String(r.name || "");
      const studio = /^studio-/.test(r.sceneKey || "");
      const src = S.downloads.has(lc(code)) ? "community" : studio ? (CAT.isAi(name) ? "ai" : "mine") : "stock";
      const time = Date.parse(String(r.createTime || "").replace(" ", "T")) || 0;
      if (src !== "stock") {
        out.push({ key: "s:" + code, code, src, title: (src === "ai" ? CAT.bare(name) : name) || T("Untitled drill"), mapId: r.mapId || null, kind: T(TYPES[r.type] || ""), by: r.authorNickname || "",
          desc: r.description || "", plays: r.playCount || 0, likes: 0, week: 0, time, facts: r.facts || {}, featured: false, coach: false, ball: r.type === "ball" && !r.mapId, order: order++ });
        continue;
      }
      // Easy- / Hard- versions of one drill are one card (the lobby's rows do the same); Play takes Easy.
      const m = /^(Easy|Hard)-(?=\S)/.exec(name);
      const base = m ? name.slice(m[0].length) : name;
      const gk = (r.mapId || "") + "|" + base.toLowerCase();
      let g = groups.get(gk);
      if (!g) {
        const title = base.replace(/^[^—]{2,24} — /, "").replace(/,? pre-aim$/i, "").replace(/,? pre-aim (\(.*\))$/i, " $1") || base;
        g = { key: "s:" + code, code, src: "stock", title, mapId: r.mapId || null, kind: T(r.type === "ball" ? CAT.find(code)?.type || "" : TYPES[r.type] || ""), by: "", desc: r.description || "", ball: r.type === "ball",
          plays: 0, likes: 0, week: 0, time, facts: {}, featured: false, coach: false, vers: [], order: order++ };
        groups.set(gk, g);
        out.push(g);
      }
      g.vers.push({ label: m ? m[1] : "Play", code });
      g.plays += r.playCount || 0;
      if (m && m[1] === "Easy") g.code = code;
    }
    for (const d of out) if (d.vers && d.vers.length < 2) d.vers = null;
    // Recommended mixes the sources hand in hand: two premade / your drills, then the next community pick.
    let a = 0, b = 0;
    for (const d of out.filter((x) => x.src !== "community")) d.order = a++;
    for (const d of out.filter((x) => x.src === "community").sort((x, y) => (y.featured - x.featured) || (y.coach - x.coach) || (y.week - x.week) || (y.likes - x.likes))) d.order = b++ * 2 + 1.5;
    ALL = out;
    byKey = new Map(out.map((d) => [d.key, d]));
  }
  const counts = () => { const c = { stock: 0, community: 0, mine: 0, ai: 0 }; for (const d of ALL) c[d.src]++; return c; };

  // ---- actions ----
  function openDrill(code) { // community: the game's drill panel
    if (typeof window.__aimOpenWorkshopDrill === "function") return window.__aimOpenWorkshopDrill(code);
    const router = document.querySelector("#app")?.__vue_app__?.config?.globalProperties?.$router;
    if (!router) { location.assign("/aim?pw=" + encodeURIComponent(code)); return; }
    ROOT.classList.add("es-quiet-nav");
    router.push({ path: "/aim", query: { ...(router.currentRoute?.value?.query || {}), pw: code } })
      .finally(() => setTimeout(() => ROOT.classList.remove("es-quiet-nav"), 1200));
  }
  // Premade / your drills live in VALORANT Training (target scenes in Target Workshop): go there, pick the drill
  // (and start it for Play), so loadout, rank and length stay the lobby's.
  const tabNamed = (re) => [...document.querySelectorAll(".hall-topnav .hall-tab")].find((t) => re.test(sourceText(t)));
  async function toLobby(d, start) {
    const code = d.code, target = d.ball;
    const tab = tabNamed(target ? /target workshop/i : /valorant training/i);
    if (!tab) return;
    tab.click();
    for (let n = 0; n < 60; n++) {
      await new Promise((r) => setTimeout(r, 80));
      if (target) {
        // Target Workshop is one focal task + a rail; it picks (and starts) the task itself.
        if (window.__aimTargetWorkshop?.show) { if (window.__aimTargetWorkshop.show(code, start)) return; continue; }
        const c = document.querySelector(`.tw-root .tw-card[data-code="${CSS.escape(code)}"]`);
        if (!c) continue;
        c.click();
        c.scrollIntoView?.({ block: "nearest" });
        if (start) setTimeout(() => c.querySelector('[data-act="play"]')?.click(), 60);
        return;
      }
      const lobby = window.__aimLobby;
      if (!lobby?.ready?.() || !document.querySelector(`.al-wk-card[data-share-code="${CSS.escape(code)}"]`)) continue;
      lobby.select?.(code);
      if (start) setTimeout(() => lobby.start(code), 60);
      return;
    }
  }
  function details(d) { if (d.src === "community") openDrill(d.code); else toLobby(d, false); }
  function play(d, code) { // code: one version (Easy / Hard) of a premade pair
    if (d.src !== "community") return toLobby(code ? { ...d, code } : d, true);
    if (typeof window.__aimPlayWorkshopDrill === "function") return window.__aimPlayWorkshopDrill(d.code);
    openDrill(d.code);
  }
  async function toggleDownload(code, button) {
    if (!api?.download || button?.getAttribute("aria-busy") === "true") return;
    code = lc(code);
    const on = !S.downloads.has(code);
    for (const b of document.querySelectorAll(`#vc-ws [data-dl="${code}"]`)) b.setAttribute("aria-busy", "true");
    try {
      await api.download(code, on);
      if (on) S.downloads.add(code); else S.downloads.delete(code);
      window.dispatchEvent(new CustomEvent("aim-downloads-changed"));
    } catch (error) {
      toast(String(error?.message || "").replace(/^Error invoking remote method '[^']*': (?:Error: )?/, "") || T("The drill could not be downloaded."));
    }
    for (const b of document.querySelectorAll(`#vc-ws [data-dl="${code}"]`)) b.removeAttribute("aria-busy");
    paintDownloads();
  }
  function toast(text) {
    const t = el("div", "vcw-toast vc-root", text);
    document.body.append(t);
    setTimeout(() => t.remove(), 3200);
  }
  function refresh(button) {
    button?.setAttribute("aria-busy", "true");
    const theirs = document.querySelector(".pw .es-refresh");
    if (theirs) theirs.click();
    else Promise.resolve(api?.refresh?.()).catch(() => {}).then(() => window.__aimPwReload?.());
    setTimeout(() => { Promise.all([load(true), loadStock(true)]).finally(() => button?.removeAttribute("aria-busy")); loadDownloads(); }, 900);
  }
  function ranked() { document.querySelector("section.pw .es-lb-switch [data-mode='lb']")?.click(); window.scrollTo?.(0, 0); }

  // ---- the page ----
  let view = null, parts = {};
  function build() {
    view = el("div", "vc-root");
    view.id = "vc-ws";
    parts = {
      bg: backdrop(), head: el("header", "vcw-head"), hero: el("section", "vcw-hero"), maps: el("nav", "vcw-maps"), bar: el("div", "vcw-bar"),
      saved: el("section", "vcw-saved"), coach: el("div", "vcw-shelves"), grid: el("section", "vcw-all"), make: el("section", "vcw-make vc-bg-key"),
    };
    parts.hero.setAttribute("aria-label", T("Featured drills"));
    parts.saved.setAttribute("aria-label", T("Saved drills"));
    buildHead(); buildBar(); buildMake();
    view.append(parts.bg, parts.head, parts.hero, parts.maps, parts.bar, parts.saved, parts.coach, parts.grid, parts.make);
    return view;
  }
  function backdrop() { // static light, painted by the CSS
    const b = el("div", "vcw-bg");
    b.setAttribute("aria-hidden", "true");
    return b;
  }

  // ---- header: the shared .vc-sh pattern; meta = two numbers, Ranked and the keys ----
  function buildHead() {
    const h = parts.head;
    h.className = "vc-sh vcw-head";
    const row = el("div", "vc-sh-row");
    const main = el("div", "vc-sh-main");
    const title = el("h1", "vc-sh-title", T("Drills"));
    parts.kick = el("p", "vc-sh-kicker", T("Every drill in one place"));
    main.append(title, parts.kick);
    parts.meta = el("div", "vc-sh-meta");
    row.append(main, parts.meta);
    h.append(row);
  }
  const kbd = (k) => el("kbd", "vc-kbd vcw-kbd", k);
  function paintHead() {
    const m = parts.meta;
    if (!m) return;
    const c = counts();
    const stat = (num, label, cls = "") => { const d = el("div", "vc-sh-stat " + cls); d.append(el("b", "", num), el("span", "", label)); return d; };
    const live = el("div", "vc-sh-stat vcw-mstatus");
    const state = !S.loaded ? ["busy", T("Loading")] : S.failed ? ["down", T("Offline")] : ["ok", compact(c.community)];
    live.dataset.state = state[0];
    const lb = el("b", "");
    if (state[0] !== "ok") { const dot = el("i", "vc-dot"); dot.dataset.health = state[0] === "busy" ? "degraded" : "down"; lb.append(dot); }
    lb.append(document.createTextNode(state[1]));
    live.append(lb, el("span", "", T("Community")));
    const rk = btn("vcw-rankbtn", T("Ranked"), ranked, T("Ranked boards: the community's leaderboards"));
    rk.prepend(svg("trophy", 18));
    rk.append(chev());
    const keys = el("div", "vc-sh-keys");
    keys.append(kbd("/"), el("span", "", T("Search")), kbd("Esc"), el("span", "", T("Back")));
    const done = ALL.filter((d) => rec(d)).length;
    const mine = stat(S.stockLoaded ? String(done) : "—", T("Played by you"));
    if (S.stockLoaded) mine.firstChild.append(el("small", "", `/${ALL.length}`));
    m.replaceChildren(mine, stat(S.stockLoaded ? String(c.stock) : "—", T("Premade")), live, rk, keys);
    const fav = ALL.filter(isFav).length, maps = new Set(ALL.map((d) => MAPS[d.mapId]).filter(Boolean)).size;
    parts.kick.textContent = `${T("Premade and community drills")} · ${maps} ${T("maps")}${fav ? " · " + fav + " " + T("saved") : ""}`;
  }

  // ---- hero: one focal drill on its map. Today's premade pick first (no wait), community picks join the pager ----
  function heroPool() {
    const day = Math.floor(Date.now() / 864e5);
    const stock = ALL.filter((d) => d.src === "stock" && HERO_MAPS.has(d.mapId));
    const picks = [];
    if (stock.length) picks.push(stock[day % stock.length]);
    const comm = ALL.filter((d) => d.src === "community").sort((a, b) => (b.featured - a.featured) || (b.week - a.week) || (b.likes - a.likes));
    picks.push(...comm.slice(0, 3));
    if ((S.loaded || S.failed) && picks.length < 4 && stock.length > 1) picks.push(...stock.filter((d) => !picks.includes(d)).sort((a, b) => b.plays - a.plays).slice(0, 4 - picks.length));
    return picks;
  }
  function heroList() {
    // The codes shown stay put once painted (a late catalog only adds to the pager, the focal drill never swaps).
    if (!S.stockLoaded) return [];
    const pool = heroPool();
    for (const d of pool) if (S.heroCodes.length < 4 && !S.heroCodes.includes(d.key)) S.heroCodes.push(d.key);
    return S.heroCodes.map((k) => byKey.get(k)).filter(Boolean);
  }
  const heroArt = (d) => (d.src === "community" && d.item?.coverCode ? window.__aimWorkshopPicture?.(d.item) || "" : HERO_MAPS.has(d.mapId) ? `/local/loading/maps/${d.mapId}.cover.webp` : cover(d));
  // The facts of a drill, as far as known: community drills say them in the catalog, premade ones in their layout.
  function factsOf(d, p) {
    const f = d.facts || {}, out = [], bots = f.bots || (p?.people ? p.count : 0), balls = f.balls || (p && !p.people ? p.count : 0), secs = f.duration || p?.seconds, gun = weapon(f.weapon || p?.weapon);
    if (bots) out.push(["bot", String(bots), bots === 1 ? T("bot") : T("bots"), p && p.spots > bots ? `${p.spots} ${T("spots they can appear in")}` : ""]);
    else if (balls) out.push(["target", String(balls), balls === 1 ? T("target") : T("targets"), ""]);
    if (secs) out.push(["timer", length(secs), "", T("Round length")]);
    if (gun) out.push(["rifle", gun, "", T("Weapon")]);
    return out;
  }
  const playsOf = (d) => (d.plays ? [["user", compact(d.plays), T("plays"), ""]] : []);
  const factEls = (list, cls) => list.map(([ic, a, b, tip]) => { const s = el("span", cls); s.append(svg(ic, 15), el("b", "", a)); if (b) s.append(el("i", "", b)); if (tip) s.title = tip; return s; });
  // "A Lobby → A Main · A Site": the named places on the minimap nearest to your start and to the bots.
  function routeOf(p) {
    if (!p?.places?.length) return "";
    const to = p.places.map((x) => x.name).filter((n) => n !== p.from);
    return (p.from ? p.from + "  →  " : "") + (to.length > 3 ? to.slice(0, 2).join(", ") + ` +${to.length - 2}` : to.join(", ") || p.from);
  }
  // Your last runs as bars (share of your best; the best one is gold), oldest first.
  function bars(r, max) {
    const b = el("span", "vcw-bars"), list = r.values.slice(-max);
    list.forEach((v) => { const i = el("i", v === r.best ? "is-best" : ""); i.style.setProperty("--h", Math.max(12, Math.round((r.share(v) - 0.5) * 200)) + "%"); b.append(i); });
    b.title = `${T("Your last runs, against your best")}`;
    return b;
  }
  function deltaEl(r) {
    if (r.delta == null || Math.abs(r.delta) < 0.05) return null;
    const e = el("em", r.delta > 0 ? "is-up" : "is-down"); e.append(svg(r.delta > 0 ? "caret-u" : "caret-d", 10), document.createTextNode(Math.abs(r.delta).toFixed(1) + "%")); e.title = T("Against the run before");
    return e;
  }
  // The hero is the drill itself: its part of the map as a model, over the map's own art. Names sit on the real callouts.
  function heroModel(d, stage, canvas) {
    const o = { cx: 0.5, cy: 0.54, fw: 0.8, fh: 0.74, reach: 1.15, rest: 0.1, unit: Math.max(6, canvas.clientHeight / 58) };
    V.plan(d.code, d.item?.version).then((p) => {
      if (!stage.isConnected || parts.hero.dataset.key !== d.key) return;
      const facts = parts.hero.querySelector(".vcw-hfacts"), route = parts.hero.querySelector(".vcw-hroute");
      if (facts) facts.replaceChildren(...factEls([...factsOf(d, p), ...playsOf(d)], "vcw-hfact"));
      if (route) route.textContent = routeOf(p) || mapLabel(d.mapId);
      stage.classList.toggle("is-flat", !p || !!p.field);
      if (!p) return;
      const paint = () => {
        if (!canvas.isConnected || playing()) return;
        o.unit = Math.max(6, canvas.clientHeight / 58);
        const cam = V.draw(canvas, p, o), box = stage.querySelector(".vcw-names");
        if (!cam || !box) return;
        box.replaceChildren();
        const used = [], put = (x, z, text, cls) => {
          const [px, py] = cam.at([x, z]);
          if (px < 60 || px > canvas.clientWidth - 60 || py < 34 || py > canvas.clientHeight - 24 || used.some(([a, b]) => Math.abs(a - px) < 116 && Math.abs(b - py) < 30)) return;
          used.push([px, py]);
          const n = el("span", "vcw-name " + cls, text); n.style.left = Math.round(px) + "px"; n.style.top = Math.round(py) + "px"; box.append(n);
        };
        if (p.starts[0]) put(p.starts[0][0], p.starts[0][1], T("You start here"), "is-start");
        for (const c of [...(p.places || [])].sort((a, b) => b.n - a.n).slice(0, 6)) put(c.x, c.z, c.name, "");
      };
      paint();
      stage.classList.add("is-drawn");
      heroModel.paint = paint;
    });
  }
  addEventListener("resize", () => { clearTimeout(heroModel.t); heroModel.t = setTimeout(() => heroModel.paint?.(), 160); });
  function paintHero(soft) {
    const list = heroList();
    const h = parts.hero;
    if (!list.length) { h.replaceChildren(); h.hidden = !S.stockLoaded ? false : true; if (!S.stockLoaded) h.classList.add("is-wait"); return; }
    h.hidden = false; h.classList.remove("is-wait");
    if (S.hero >= list.length) S.hero = 0;
    const d = list[S.hero];
    if (soft && h.dataset.key === d.key) { h.querySelector(".vcw-pager")?.replaceWith(pager(list)); return; }
    h.dataset.key = d.key;
    h.replaceChildren();
    h.dataset.src = d.src;
    const st = el("div", "vcw-stage");
    st.setAttribute("aria-hidden", "true");
    st.dataset.vc = "60";
    const art = heroArt(d);
    if (art) { const img = el("img", "vcw-stage-img"); img.alt = ""; img.decoding = "async"; img.src = art; img.onerror = () => img.remove(); st.append(img); }
    const canvas = el("canvas", "vcw-model");
    st.append(el("i", "vcw-vig"), canvas, el("div", "vcw-names"), el("i", "vcw-slash"));
    const info = el("div", "vcw-info");
    const meta = el("div", "vcw-meta");
    meta.dataset.vc = "220";
    meta.append(el("span", "vcw-heyebrow", S.hero === 0 && d.src === "stock" ? T("Today's drill") : d.featured ? T("Pick of the week") : d.src === "community" ? T("Trending in the workshop") : T("Most played")),
      el("span", "vcw-hsub", [mapLabel(d.mapId), d.src === "community" ? `${T("by")} ${d.by || T("Creator")}` : d.kind].filter(Boolean).join(" · ")));
    const title = el("h2", "vc-display vcw-htitle", d.title);
    title.title = d.title;
    title.dataset.vc = "260";
    const route = el("p", "vcw-hroute", mapLabel(d.mapId)); route.dataset.vc = "320";
    const desc = el("p", "vcw-hdesc", d.desc || ""); desc.dataset.vc = "350";
    const facts = el("div", "vcw-hfacts"); facts.dataset.vc = "380";
    facts.append(...factEls([...factsOf(d), ...playsOf(d)], "vcw-hfact"));
    const r = rec(d), mine = el("div", "vcw-hrec"); mine.dataset.vc = "440";
    if (r) {
      const num = (v, label, cls) => { const s = el("span", cls || ""); s.append(el("b", "", v), el("small", "", label)); return s; };
      const last = num(r.lastText, `${T("last run")} · ${T(V.ago(r.lastAt))}`), dl = deltaEl(r); if (dl) last.firstChild.append(dl);
      mine.append(num(r.bestText, T("your best"), "is-best"), last, bars(r, 12));
    } else mine.append(el("span", "vcw-hnew", T("You haven't played this one yet")));
    const acts = el("div", "vcw-hacts");
    acts.dataset.vc = "520";
    const go = btn("vc-cta vcw-hplay", d.vers ? T("Play") + " " + T(d.vers[0].label) : T("Play"), () => play(d, d.vers?.[0].code));
    go.append(chev());
    acts.append(go);
    if (d.vers) for (const v of d.vers.slice(1)) acts.append(btn("vc-btn vcw-hver", T("Play") + " " + T(v.label), () => play(d, v.code)));
    const more = btn("vc-btn-text vcw-hmore", T("Details"), () => details(d));
    more.append(chev());
    if (window.__aimPlaylist) { const pl = btn("vcw-star vcw-hstar vcw-hpl", null, (e) => window.__aimPlaylist.add(d.code, e.currentTarget), T("Add to playlist")); pl.append(svg("playlist-add", 17)); acts.append(pl); }
    acts.append(star(d, "vcw-hstar"), more);
    info.append(meta, title, route);
    if (d.desc) info.append(desc);
    info.append(facts, mine, acts);
    h.append(st, info, pager(list));
    heroModel.paint = null;
    if (canvas.clientWidth) heroModel(d, st, canvas); else requestAnimationFrame(() => heroModel(d, st, canvas));
    paintDownloads();
  }
  function pager(list) {
    const p = el("nav", "vcw-pager");
    p.setAttribute("aria-label", T("Featured drills"));
    p.dataset.vc = "640";
    if (list.length < 2) { p.hidden = true; return p; }
    list.forEach((d, n) => {
      const b = btn("vcw-page" + (n === S.hero ? " is-on" : ""), null, () => { if (S.hero !== n) { S.hero = n; paintHero(); intro(parts.hero, 0.55); } }, d.title);
      const pic = el("span", "vcw-page-pic"), src = cover(d);
      if (src) pic.style.backgroundImage = `url("${src}")`;
      const t = el("span", "vcw-page-t"); t.append(el("b", "", d.title), el("small", "", [mapLabel(d.mapId), SRC[d.src] ? T(SRC[d.src]) : ""].filter(Boolean).join(" · ")));
      b.append(pic, t);
      b.setAttribute("aria-pressed", String(n === S.hero));
      p.append(b);
    });
    return p;
  }

  // ---- filter bar: source, Saved, sort, search | Create; map chips below ----
  let search = null;
  function buildBar() {
    const b = parts.bar;
    b.setAttribute("role", "toolbar");
    b.setAttribute("aria-label", T("Browse drills"));
    const row = el("div", "vcw-bar-row");
    const tabs = el("div", "vc-tabs vcw-tabs");
    tabs.setAttribute("role", "tablist");
    tabs.dataset.vc = "640";
    const savedBtn = btn("vcw-savedbtn", T("Saved"), () => { S.saved = !S.saved; S.shown = PAGE; render(false, true); });
    savedBtn.prepend(svg("bookmark", 15));
    savedBtn.append(el("em", "vcw-n", "0"));
    savedBtn.dataset.vc = "690";
    // Sort: one quiet button with a drop list (five segments were a second toolbar).
    const seg = el("div", "vcw-sort");
    seg.dataset.vc = "720";
    const sortBtn = btn("vcw-sortbtn", "", () => openSort(sortList.hidden));
    sortBtn.setAttribute("aria-haspopup", "listbox");
    const sortList = el("div", "vcw-sortlist");
    sortList.setAttribute("role", "listbox");
    sortList.hidden = true;
    for (const [id, label, hint] of SORT_LABELS) {
      const o = btn("", null, () => { S.sort = id; S.shown = PAGE; openSort(false); paintBar(); paintGrid(true); });
      o.append(el("b", "", T(label)), el("small", "", T(hint)));
      o.dataset.sort = id;
      o.setAttribute("role", "option");
      sortList.append(o);
    }
    const openSort = (on) => { sortList.hidden = !on; if (on) { seg.classList.remove("is-up"); if (sortList.getBoundingClientRect().bottom > innerHeight - 56) seg.classList.add("is-up"); } sortBtn.setAttribute("aria-expanded", String(on)); if (on) sortList.querySelector('[aria-selected="true"]')?.focus(); };
    document.addEventListener("pointerdown", (e) => { if (!sortList.hidden && !seg.contains(e.target)) openSort(false); }, true);
    seg.addEventListener("keydown", (e) => { if (e.key === "Escape" && !sortList.hidden) { e.preventDefault(); e.stopPropagation(); openSort(false); sortBtn.focus(); } });
    seg.append(sortBtn, sortList);
    parts.sortBtn = sortBtn;
    const find = el("label", "vcw-search");
    find.dataset.vc = "760";
    search = el("input");
    search.type = "search";
    search.placeholder = T("Search drills, maps, creators or a code");
    search.maxLength = 60;
    search.spellcheck = false;
    search.setAttribute("aria-label", T("Search drills"));
    let timer = 0;
    search.addEventListener("input", () => { clearTimeout(timer); timer = setTimeout(() => { S.q = search.value; S.shown = PAGE; render(false, true); }, 120); });
    search.addEventListener("keydown", (e) => {
      e.stopPropagation(); // typed keys belong to the box, not to the game's shortcuts
      if (e.key === "Enter") {
        const code = search.value.trim().replace(/^no\.?\s*/i, "").replace(/[^0-9a-f]/gi, "").toUpperCase();
        if (/^\s*(no\.?)?\s*[0-9a-f]{4,16}\s*$/i.test(search.value)) {
          const hits = ALL.filter((d) => String(d.code).toUpperCase().startsWith(code));
          if (hits.length === 1) { details(hits[0]); return; }
        }
        parts.grid.scrollIntoView({ block: "start", behavior: reduced() ? "auto" : "smooth" });
      }
      if (e.key === "Escape") { // clears the box first, then leaves it and steps back one filter
        e.preventDefault();
        if (search.value) { search.value = ""; S.q = ""; render(false, true); } else { search.blur(); stepBack(); }
      }
    });
    for (const type of ["keyup", "keypress"]) search.addEventListener(type, (e) => e.stopPropagation());
    find.append(svg("search", 15), search);
    const side = el("div", "vcw-side");
    side.dataset.vc = "800";
    parts.account = el("div", "vcw-account");
    const refreshBtn = el("button", "vc-icon-btn vcw-refresh");
    refreshBtn.type = "button";
    refreshBtn.title = T("Load the newest drills, likes and covers");
    refreshBtn.setAttribute("aria-label", T("Refresh"));
    refreshBtn.append(svg("refresh", 16));
    refreshBtn.addEventListener("click", () => refresh(refreshBtn));
    parts.review = btn("vc-btn vc-btn-sm vcw-review", T("Review uploads"), () => document.querySelector(".pw .es-workshop-review")?.click());
    parts.review.hidden = true;
    const create = btn("vc-btn-primary vcw-create", T("Create & publish"), () => location.assign("/studio/"));
    create.append(chev());
    side.append(parts.account, parts.review, refreshBtn, create);
    row.append(tabs, find, seg, side);
    // Second line: what kind of drill, where you stand with it, and what is left of the list.
    const sub = el("div", "vcw-bar-sub");
    parts.types = el("div", "vcw-types"); parts.types.setAttribute("role", "group"); parts.types.setAttribute("aria-label", T("Type"));
    parts.states = el("div", "vcw-states"); parts.states.setAttribute("role", "group"); parts.states.setAttribute("aria-label", T("Your runs"));
    parts.left = el("div", "vcw-left"); parts.left.setAttribute("role", "status");
    sub.append(parts.types, parts.states, parts.left);
    b.append(row, sub);
    parts.maps.setAttribute("aria-label", T("Maps"));
    parts.maps.addEventListener("scroll", () => { parts.mapsX = parts.maps.scrollLeft; }, { passive: true });
    Object.assign(parts, { tabs, seg, savedBtn });
  }
  const inSource = (d) => !S.src || (S.src === "dl" ? S.downloads.has(lc(d.code)) : d.src === S.src);
  function paintBar() {
    if (!parts.tabs) return;
    readFavs();
    const c = counts();
    const tabs = [["", T("All"), ALL.length], ["stock", T("Premade"), c.stock], ["community", T("Community"), S.loaded ? c.community : null]];
    if (c.mine) tabs.push(["mine", T("Yours"), c.mine]);
    // ai-filter-v1: Coach's drills have their own filter, there when Coach is on or when it has made any.
    if (coachOn() || c.ai) tabs.push(["ai", T("AI Coach"), c.ai]); else if (S.src === "ai") S.src = "";
    if (api?.downloads && S.downloads.size) tabs.push(["dl", T("On this PC"), ALL.filter((d) => S.downloads.has(lc(d.code))).length]);
    parts.tabs.replaceChildren(...tabs.map(([id, label, n]) => {
      const t = btn("vc-tab", label, () => { S.src = id; S.shown = PAGE; render(false, true); });
      t.setAttribute("role", "tab");
      t.dataset.src = id || "all";
      t.setAttribute("aria-selected", String(S.src === id));
      if (n == null) { const w = el("i", "vcw-wait"); w.title = T("Loading the community catalog"); t.append(w); t.setAttribute("aria-busy", "true"); }
      else t.append(el("em", "vcw-n", String(n)));
      return t;
    }));
    const fav = ALL.filter(isFav).length;
    parts.savedBtn.querySelector(".vcw-n").textContent = String(fav);
    parts.savedBtn.setAttribute("aria-pressed", String(S.saved));
    parts.savedBtn.classList.toggle("is-on", S.saved);
    for (const s of parts.seg.querySelectorAll("[data-sort]")) s.setAttribute("aria-selected", String(s.dataset.sort === S.sort));
    parts.sortBtn.replaceChildren(el("small", "", T("Sort")), el("span", "", T(SORT_LABELS.find((x) => x[0] === S.sort)?.[1] || "")), svg("chevron-d", 12));
    // Maps: a strip of the maps' own pictures; the line under a map is how many of its drills you have played.
    const n = {}, done = {};
    for (const d of ALL) if (inSource(d)) { const k = MAPS[d.mapId] ? d.mapId : "range"; n[k] = (n[k] || 0) + 1; if (rec(d)) done[k] = (done[k] || 0) + 1; }
    const ids = [...Object.keys(MAPS), "range"].filter((id) => n[id]);
    const band = (id, label, count, got) => {
      const ch = btn("vcw-map" + (S.map === id ? " is-on" : ""), null, () => { S.map = S.map === id ? "" : id; S.shown = PAGE; render(false, true); }, `${label}: ${count} ${count === 1 ? T("drill") : T("drills")}, ${got} ${T("played")}`);
      ch.setAttribute("aria-pressed", String(S.map === id));
      if (id) ch.style.setProperty("--pic", id === "range" ? 'url("/local/loading/maps/range.cover.webp")' : id === "juliett" ? 'url("/aim-maps/juliett.cover.webp")' : `url("/aim-maps/${id}.slice.webp")`);
      ch.style.setProperty("--n", parts.maps.childElementCount);
      ch.style.setProperty("--got", count ? got / count : 0);
      const num = el("span", "vcw-map-n"); num.append(el("b", "", String(count))); if (got) num.append(el("i", "", `${got} ${T("played")}`));
      ch.append(el("strong", "", label), num);
      return ch;
    };
    const sum = (o) => Object.values(o).reduce((a, b) => a + b, 0), keepX = parts.mapsX || 0; // kept by its scroll event: reading it here would force a layout
    parts.maps.replaceChildren();
    parts.maps.append(band("", T("All maps"), sum(n), sum(done)));
    for (const id of ids) parts.maps.append(band(id, id === "range" ? T("Range") : T(MAPS[id]), n[id], done[id] || 0));
    if (keepX) parts.maps.scrollLeft = keepX;
    // Types and states count what the other filters leave, so a chip never promises drills that aren't there.
    const rest = matches({ type: "" }), kinds = {};
    for (const d of rest) if (d.kind) kinds[d.kind] = (kinds[d.kind] || 0) + 1;
    if (S.type && !kinds[S.type]) kinds[S.type] = 0;
    const opt = (cls, on, label, count, go) => { const x = btn(cls + (on ? " is-on" : ""), label, go); x.append(el("em", "vcw-n", String(count))); x.setAttribute("aria-pressed", String(on)); return x; };
    parts.types.replaceChildren(...Object.entries(kinds).sort((a, b) => b[1] - a[1]).map(([k, c]) => opt("vcw-opt", S.type === k, k, c, () => { S.type = S.type === k ? "" : k; S.shown = PAGE; render(false, true); })));
    const st = matches({ state: "" }), played = st.filter((d) => rec(d)).length;
    const state = (id, label, c) => opt("vcw-opt is-state", S.state === id, label, c, () => { S.state = S.state === id ? "" : id; S.shown = PAGE; render(false, true); });
    parts.states.replaceChildren(state("new", T("Not played"), st.length - played), state("played", T("Played"), played), parts.savedBtn);
    const hits = results().length;
    parts.left.replaceChildren(el("b", "", String(hits)), el("span", "", hits === ALL.length ? T("drills") : `${T("of")} ${ALL.length} ${T("drills")}`));
    if (narrowed()) { const clear = btn("vc-btn-text vcw-clear", T("Clear filters"), clearFilters); clear.append(svg("close", 10)); parts.left.append(clear); }
    paintAccount();
  }
  function clearFilters() { S.q = ""; S.map = ""; S.src = ""; S.type = ""; S.state = ""; S.saved = false; S.shown = PAGE; if (search) search.value = ""; render(false, true); }
  function stepBack() { // Esc: one filter at a time, the newest first
    if (S.q.trim()) { S.q = ""; if (search) search.value = ""; }
    else if (S.state) S.state = "";
    else if (S.type) S.type = "";
    else if (S.map) S.map = "";
    else if (S.saved) S.saved = false;
    else if (S.src) S.src = "";
    else return false;
    S.shown = PAGE;
    render(false, true);
    return true;
  }
  function signIn() { api?.login?.().catch(() => {}); }
  function paintAccount() {
    const box = parts.account;
    if (!box) return;
    box.replaceChildren();
    if (!api?.status || S.identity === undefined) return;
    if (S.identity) {
      const who = el("span", "vcw-who" + (S.offline ? " is-offline" : ""));
      const dot = el("i", "vc-dot");
      dot.dataset.health = S.offline ? "degraded" : "ok";
      who.append(dot, el("b", "", S.identity.name || S.identity.username || T("Signed in")));
      who.title = S.offline ? T("The workshop service could not be reached. You stay signed in on this computer.") : T("Signed in with Discord");
      box.append(who);
    } else if (!S.offline && api.login) {
      const b = btn("vc-icon-btn vcw-signin", null, signIn, T("Sign in with Discord to like drills, publish and get on the boards"));
      b.append(svg("discord", 16));
      box.append(b);
    }
    if (parts.review) parts.review.hidden = !document.querySelector(".pw .es-workshop-review");
  }

  // ---- cards: a poster tile (art, title over it, a quiet source tag, a star) ----
  const cover = (d) => {
    if (d.src === "community" && d.item) return window.__aimWorkshopPicture?.(d.item) || (d.item.coverCode ? `${ITEMS.replace("/items", "")}/covers/${d.item.coverCode}.jpg` : CAT.covers(d.mapId)[0]);
    return CAT.covers(d.mapId)[0];
  };
  function star(d, cls = "") {
    const on = isFav(d);
    const b = btn("vcw-star " + cls, null, (e) => { e.stopPropagation(); toggleFav(d); }, on ? T("Saved: click to remove") : T("Save this drill"));
    b.dataset.fav = d.key;
    b.setAttribute("aria-pressed", String(on));
    b.append(svg("bookmark", 16));
    return b;
  }
  // A card: the drill's own layout (its bots, your start) cut out of the map, over the map's art; a community drill with its own
  // picture keeps that and shows the layout on hover. Under it: what it is, what is in it, and where you stand.
  function card(d, n) {
    const c = el("article", "vcw-tile vcw-c");
    c.dataset.key = d.key;
    c.dataset.src = d.src;
    c.style.setProperty("--vc-i", n);
    const hit = btn("vcw-hit", null, () => details(d), `${d.title}${d.by ? ", " + T("by") + " " + d.by : ""}`);
    hit.removeAttribute("title");
    const cv = el("div", "vcw-cv");
    const src = cover(d), own = d.src === "community" && !!d.item?.coverCode;
    if (src) {
      const img = el("img", "vcw-img");
      img.alt = ""; img.loading = "lazy"; img.decoding = "async"; img.src = src;
      const rest = CAT.covers(d.mapId).filter((x) => x !== src);
      img.onerror = () => { const next = rest.shift(); if (next) img.src = next; else { img.remove(); cv.classList.add("is-blank"); } };
      cv.append(img);
    } else cv.classList.add("is-blank");
    if (own) c.classList.add("is-own");
    const facts = el("div", "vcw-cfacts"), route = el("p", "vcw-croute", d.src === "community" ? `${mapLabel(d.mapId)}${d.by ? " · " + T("by") + " " + d.by : ""}` : d.desc);
    const fill = (p) => {
      facts.replaceChildren(...factEls(factsOf(d, p).slice(0, 3), "vcw-cfact"));
      if (d.plays) { const pl = el("span", "vcw-cfact is-plays"); pl.append(svg("user", 13), el("b", "", compact(d.plays))); pl.title = `${d.plays.toLocaleString("en-US")} ${T("plays")}`; facts.append(pl); }
      const way = d.src === "community" ? "" : routeOf(p); if (way) { route.textContent = way; route.title = d.desc || way; }
    };
    fill(null);
    const model = el("canvas", "vcw-plan"); model.setAttribute("aria-hidden", "true"); cv.append(model);
    V.mount(model, d.code, { version: d.item?.version }, (p) => { if (p) { c.classList.add("has-plan"); if (p.field) c.classList.add("is-wall"); fill(p); } });
    c.addEventListener("pointerenter", () => V.open(model, true)); c.addEventListener("pointerleave", () => V.open(model, false));
    const top = el("div", "vcw-ctop");
    top.append(el("span", "vcw-src", d.src === "stock" ? d.kind || T(SRC.stock) : T(SRC[d.src])));
    if (d.fresh) top.append(el("span", "vcw-flag is-new", T("New")));
    if (d.featured) top.append(el("span", "vcw-flag is-pick", T("Pick")));
    if (d.ranked) top.append(el("span", "vcw-flag is-ranked", T("Ranked")));
    if (d.coach) { const k = el("span", "vcw-flag is-coach", T("Coach")); k.title = T("Verified coach"); top.append(k); }
    if (d.src === "community") { const state = el("span", "vcw-dlstate"); state.dataset.dlstate = lc(d.code); top.append(state); }
    cv.append(top, el("span", "vcw-cplace", mapLabel(d.mapId)));
    const body = el("div", "vcw-cb");
    const t = el("h4", "vcw-ct", d.title);
    t.title = d.title;
    const r = rec(d), mine = el("div", "vcw-crec" + (r ? "" : " is-new"));
    if (r) {
      const best = el("span", "vcw-cbest"); best.append(el("b", "", r.bestText), el("small", "", T("best")));
      const last = el("span", "vcw-clast"); last.append(el("b", "", r.lastText)); const dl = deltaEl(r); if (dl) last.append(dl); last.append(el("small", "", T(V.ago(r.lastAt))));
      mine.append(bars(r, 8), best, last);
    } else mine.append(el("small", "", T("Not played yet")), d.vers ? el("small", "is-vers", d.vers.map((v) => T(v.label)).join(" / ")) : "");
    body.append(t, route, facts, mine);
    const quick = el("div", "vcw-quick");
    for (const v of d.vers || [{ label: "Play", code: null }]) {
      const go = btn("vcw-qplay", T(v.label), (e) => { e.stopPropagation(); play(d, v.code); }, d.vers ? `${T("Play")} ${T(v.label)}` : T("Play"));
      go.prepend(svg("play", 11));
      quick.append(go);
    }
    if (api?.download && d.src === "community") {
      const dl = btn("vcw-qdl", null, (e) => { e.stopPropagation(); toggleDownload(d.code, e.currentTarget); }, T("Download"));
      dl.dataset.dl = lc(d.code);
      dl.append(svg("download", 15));
      quick.append(dl);
    }
    if (window.__aimPlaylist) {
      const pl = btn("vcw-qdl vcw-qpl", null, (e) => { e.stopPropagation(); window.__aimPlaylist.add(d.code, e.currentTarget); }, T("Add to playlist"));
      pl.append(svg("playlist-add", 16));
      quick.append(pl);
    }
    c.append(cv, body, hit, quick, star(d));
    return c;
  }
  function paintFavs() {
    if (!view) return;
    for (const b of view.querySelectorAll("[data-fav]")) {
      const d = byKey.get(b.dataset.fav);
      if (!d) continue;
      const on = isFav(d);
      b.setAttribute("aria-pressed", String(on));
      b.title = on ? T("Saved: click to remove") : T("Save this drill");
      b.setAttribute("aria-label", b.title);
    }
  }
  function paintDownloads() {
    if (!view) return;
    for (const b of view.querySelectorAll("[data-dl]")) {
      const on = S.downloads.has(b.dataset.dl);
      b.classList.toggle("is-on", on);
      b.setAttribute("aria-pressed", String(on));
      const label = on ? T("Downloaded") : T("Download");
      b.title = on ? T("On this computer: VALORANT Training › My scenarios, and in playlists. Click to remove it.") : T("Download to play it from VALORANT Training and add it to your playlists");
      b.replaceChildren(svg(on ? "check" : "download", 15));
      b.setAttribute("aria-label", label);
    }
    for (const s of view.querySelectorAll("[data-dlstate]")) {
      const on = S.downloads.has(s.dataset.dlstate);
      s.classList.toggle("is-on", on);
      s.textContent = on ? T("On PC") : "";
    }
  }

  // ---- the shelf on top of the list: what you played last, or what you saved. Hidden while a filter is on ----
  function paintSaved(animate) {
    const box = parts.saved;
    if (!box) return;
    readFavs();
    const saved = ALL.filter(isFav).sort((a, b) => a.title.localeCompare(b.title)), recent = ALL.filter((d) => rec(d)).sort(SORTS.last).slice(0, 10);
    const which = S.shelf || (recent.length ? "recent" : "saved"), list = which === "recent" ? recent : saved;
    box.replaceChildren();
    box.hidden = narrowed();
    box.classList.toggle("is-empty", !list.length);
    const head = el("header", "vcw-sh");
    head.dataset.vc = animate === true ? "0" : "880";
    const tab = (id, label, count) => { const b = btn("vcw-shelftab" + (which === id ? " is-on" : ""), label, () => { S.shelf = id; paintSaved(true); }); b.append(el("em", "vcw-n", String(count))); b.setAttribute("aria-pressed", String(which === id)); return b; };
    if (recent.length) head.append(tab("recent", T("Jump back in"), recent.length));
    head.append(tab("saved", T("Saved"), saved.length));
    if (!list.length) {
      head.append(el("span", "vcw-skick", T("Bookmark any drill, premade or community: it waits here.")));
      box.append(head);
      return;
    }
    if (list.length > 5) { const all = btn("vc-btn-text vcw-seeall", T("Show all"), () => { if (which === "saved") S.saved = true; else { S.state = "played"; S.sort = "last"; } S.shown = PAGE; render(false, true); }); all.append(chev()); head.append(all); }
    const track = el("div", "vcw-track");
    list.forEach((d, n) => { const c = card(d, n); c.dataset.vc = String((animate === true ? 40 : 920) + Math.min(n, 8) * 45); track.append(c); });
    box.append(head, track);
    if (animate === true) intro(box, 1, true);
  }

  // ---- Coach picks: one band when verified coaches published (Add all → one playlist) ----
  function paintCoach() {
    const box = parts.coach;
    box.replaceChildren();
    const groups = new Map();
    for (const d of ALL) if (d.coach) { const k = d.by || T("Coach"); if (!groups.has(k)) groups.set(k, []); groups.get(k).push(d); }
    box.hidden = !groups.size || narrowed();
    for (const [name, list] of groups) {
      list.sort((a, b) => b.week - a.week || b.likes - a.likes);
      const sec = el("section", "vcw-shelf is-gold");
      const head = el("header", "vcw-sh");
      head.dataset.vc = "940";
      head.append(el("h3", "vc-display vcw-stitle", T("Coach picks")), el("span", "vcw-skick", T("by") + " " + name));
      const add = btn("vc-btn-text vcw-seeall", T("Add all to playlists"), (e) => addAll(name, list, e.currentTarget));
      add.append(chev());
      head.append(add);
      const track = el("div", "vcw-track");
      list.slice(0, 14).forEach((d, n) => { const c = card(d, n); c.dataset.vc = String(980 + Math.min(n, 8) * 45); track.append(c); });
      sec.append(head, track);
      box.append(sec);
    }
  }
  async function addAll(name, list, b) { // every drill downloaded, then one playlist "<coach> picks" (as workshop-layout.js)
    b.setAttribute("aria-busy", "true");
    const label = b.querySelector("span");
    try {
      if (api?.download) for (const d of list) { await api.download(d.code, true); S.downloads.add(lc(d.code)); }
      window.dispatchEvent(new CustomEvent("aim-downloads-changed"));
      const KEY = "es-playlists-v1", title = `${name} ${T("picks")}`.slice(0, 40);
      let all = [];
      try { all = JSON.parse(localStorage.getItem(KEY)) || []; } catch {}
      const items = list.map((d) => ({ code: d.code, rounds: 1 }));
      const old = all.find((p) => p.name === title);
      if (old) old.items = items;
      else all.push({ id: Math.random().toString(36).slice(2, 10), name: title, items, opts: { auto: true }, made: Date.now() });
      localStorage.setItem(KEY, JSON.stringify(all));
      label.textContent = T("In your playlists");
    } catch { label.textContent = T("Could not add. Try again"); }
    b.removeAttribute("aria-busy");
    paintDownloads();
  }

  // ---- the one grid ----
  /** The list with every filter on; over: filters to leave out ({ type: "" }), for the counts on their chips. */
  function matches(over) {
    const F = { ...S, ...over }, q = F.q.trim().toLowerCase();
    const code = q.replace(/^no\.?\s*/, "").replace(/[^0-9a-f]/g, "").toUpperCase();
    return ALL.filter((d) => inSource(d) && (!F.saved || isFav(d)) &&
      (!F.map || (F.map === "range" ? !MAPS[d.mapId] : d.mapId === F.map)) && (!F.type || d.kind === F.type) && (!F.state || !!rec(d) === (F.state === "played")) &&
      (!q || `${d.title} ${d.desc} ${d.by} ${mapLabel(d.mapId)} ${d.kind} ${T(SRC[d.src])}`.toLowerCase().includes(q) || (code.length >= 4 && String(d.code).toUpperCase().startsWith(code))));
  }
  // Coach's playlists, next to its drills: open one to see or change it, or play it as it is.
  function coachLists() {
    let all = [];
    try { all = JSON.parse(localStorage.getItem("es-playlists-v1")) || []; } catch {}
    all = all.filter((p) => p && CAT.isAi(p.name) && p.items?.length);
    if (!all.length || !window.__aimPlaylist) return null;
    const box = el("div", "vcw-sets");
    for (const p of all) {
      const row = el("div", "vcw-set"), n = p.items.length, rounds = p.items.reduce((a, i) => a + (i.rounds || 1), 0);
      const open = btn("vcw-set-open", null, () => window.__aimPlaylist.open(p.id), `${T("Open")} ${CAT.bare(p.name)}`);
      open.append(svg("playlist", 20), el("b", "", CAT.bare(p.name)), el("span", "", `${n} ${n === 1 ? T("drill") : T("drills")}, ${rounds} ${rounds === 1 ? T("round") : T("rounds")}`));
      const go = btn("vcw-set-play", T("Play"), () => window.__aimPlaylist.start(p.id), `${T("Play")} ${CAT.bare(p.name)}`); go.prepend(svg("play", 12));
      row.append(open, go); box.append(row);
    }
    return box;
  }
  const results = () => matches({}).sort(SORTS[S.sort] || SORTS.rec);
  let moreSeen = null;
  function paintGrid(animate, late) {
    const g = parts.grid;
    if (!g) return;
    const list = results();
    const known = late ? new Set([...g.querySelectorAll(".vcw-c")].map((c) => c.dataset.key)) : null;
    g.replaceChildren();
    g.hidden = !S.stockLoaded && !S.loaded;
    if (g.hidden) return;
    const head = el("header", "vcw-sh");
    head.dataset.vc = animate ? "0" : "1000";
    const label = S.saved ? T("Saved") : S.q.trim() ? T("Results") : S.src ? T(SRC[S.src] || "On this PC") : S.state === "new" ? T("Not played yet") : S.state === "played" ? T("Played") : S.type || T("All drills");
    head.append(el("h3", "vc-display vcw-stitle", S.map ? `${label} · ${S.map === "range" ? T("Range") : T(MAPS[S.map])}` : label),
      el("span", "vcw-skick", S.src === "ai" && S.sort === "rec" ? T("Made from your matches") : (S.src || S.q.trim()) && S.sort === "rec" ? "" : T(SORT_LABELS.find((s) => s[0] === S.sort)?.[2] || "")));
    if (!S.loaded && !S.src) { const w = el("span", "vcw-late"); w.append(el("i", "vcw-wait"), document.createTextNode(T("Community drills loading"))); head.append(w); }
    const sets = S.src === "ai" ? coachLists() : null;
    const cards = el("div", "vcw-grid");
    const base = animate ? 60 : 1060;
    let section = null;
    const add = (d, n) => {
      if (S.sort === "map" && !S.map && mapLabel(d.mapId) !== section) { // By map: a band with the map's picture opens each section
        section = mapLabel(d.mapId);
        const all = list.filter((x) => mapLabel(x.mapId) === section), band = el("div", "vcw-mapband"), src = d.mapId && HERO_MAPS.has(d.mapId) ? `/local/loading/maps/${d.mapId}.cover.webp` : cover(d);
        if (src) band.style.setProperty("--pic", `url("${src}")`);
        band.append(el("strong", "", section), el("span", "", `${all.length} ${all.length === 1 ? T("drill") : T("drills")} · ${all.filter(rec).length} ${T("played")}`));
        cards.append(band);
      }
      const c = card(d, n);
      if (known && !known.has(d.key)) c.classList.add("is-late");
      else if (!late && n < PAGE) c.dataset.vc = String(base + Math.min(n, 11) * 26);
      cards.append(c);
    };
    list.slice(0, S.shown).forEach(add);
    g.append(head, ...(sets ? [sets] : []), cards);
    if (!list.length && S.src === "ai" && !S.q.trim() && !S.map && !S.type && !S.state && !S.saved) {
      const none = el("div", "vcw-none");
      none.append(el("b", "vc-display", T("No Coach drills yet")), el("p", "", T("Coach looks at your matches and makes drills for what went wrong. They land here, not in Yours.")));
      g.append(none);
    } else if (!list.length) {
      const none = el("div", "vcw-none");
      none.append(el("b", "vc-display", S.saved ? T("Nothing saved yet") : T("No drills found")),
        el("p", "", S.saved ? T("Press the bookmark on any drill to keep it here.") : S.src === "community" && S.failed ? T("The community catalog could not be loaded. Premade drills still play.") : T("Try another name, map or code.")));
      none.append(btn("vc-btn", T("Clear filters"), clearFilters));
      g.append(none);
      const loved = ALL.filter((d) => d.plays).sort(SORTS.plays).slice(0, 5);
      if (loved.length) {
        const h = el("header", "vcw-sh"), row = el("div", "vcw-grid");
        h.append(el("h3", "vc-display vcw-stitle", T("Most played")), el("span", "vcw-skick", T("By everyone's plays")));
        row.append(...loved.map((d, n) => card(d, n)));
        g.append(h, row);
      }
    }
    moreSeen?.disconnect();
    if (list.length > S.shown) { // the next page is added below; what is on screen stays as it is
      const label = () => T(`Show more · ${list.length - S.shown} left`);
      const next = () => {
        if (!cards.isConnected || playing()) return;
        const from = S.shown; S.shown += PAGE;
        list.slice(from, S.shown).forEach((d, i) => add(d, from + i));
        paintDownloads();
        if (list.length > S.shown) more.firstChild.textContent = label(); else { moreSeen?.disconnect(); more.remove(); }
      };
      const more = btn("vc-btn vc-btn-wide vcw-more", label(), next);
      g.append(more);
      if ("IntersectionObserver" in window) { moreSeen = new IntersectionObserver((e) => { if (e.some((x) => x.isIntersecting)) next(); }, { rootMargin: "600px 0px" }); moreSeen.observe(more); }
    }
    paintDownloads();
    if (animate) intro(g, 1, true);
  }

  // ---- "Made a drill?" band ----
  function buildMake() {
    const m = parts.make;
    const shard = el("i", "vcw-mk-shard vc-shard vc-shard-crest");
    const text = el("div", "vcw-mk-text");
    text.append(el("h3", "vc-display vcw-mk-title", T("Made a drill?")),
      el("p", "", T("Build it in the Creator and publish it. After a quick review it shows up here, next to the premade drills.")));
    const go = btn("vc-cta vcw-mk-go", T("Open Creator"), () => location.assign("/studio/"));
    go.append(chev());
    m.append(shard, text, go);
  }

  // ---- render ----
  let lastSig = "";
  function render(what, filtersChanged) {
    if (!view) return;
    view.classList.toggle("is-narrow", narrowed());
    view.classList.toggle("is-query", !!S.q.trim());
    if (what) {
      const first = !S.introDone;
      // A late answer (community catalog, a refresh) waits for the intro to finish, then merges in quietly.
      if (!first && view.classList.contains("vcw-intro")) { clearTimeout(render.wait); render.wait = setTimeout(() => render(what), 400); return; }
      const sig = ALL.map((d) => d.key).join() + "|" + S.loaded + S.failed;
      if (!first && sig === lastSig) { paintHead(); paintBar(); return; }
      lastSig = sig;
      paintHead(); paintHero(!first); paintBar(); paintSaved(); paintCoach();
      paintGrid(false, !first);
      if (first && S.stockLoaded) { intro(view, 1); S.introDone = true; }
    } else if (filtersChanged) {
      paintBar(); paintSaved(); paintCoach(); paintGrid(true);
    }
  }
  // Layered intro, one shot: backdrop → map stage wipes in → crest locks → agent → headline → numbers → Play → filter bar
  // drops → Saved row slides in → the grid cascades. Scale < 1 replays a part faster (hero pager).
  function intro(root, scale = 1, onlyCards) {
    if (!root || playing()) return;
    const sel = onlyCards ? ".vcw-sh[data-vc], .vcw-c[data-vc]" : "[data-vc]";
    root.classList.remove("vcw-intro");
    if (reduced()) { for (const n of root.querySelectorAll(sel)) n.classList.remove("vc-in"); return; }
    if (scale !== 1) for (const n of root.querySelectorAll(sel)) n.dataset.vc = String(Math.round(Number(n.dataset.vc || 0) * scale));
    if (!onlyCards && root === view && parts.head) { parts.head.classList.remove("vc-sh-in"); void parts.head.offsetWidth; parts.head.classList.add("vc-sh-in"); }
    const run = window.__vcChoreo?.choreograph(root, { selector: sel });
    root.classList.add("vcw-intro");
    clearTimeout(root._vcwDone);
    root._vcwDone = setTimeout(() => root.classList.remove("vcw-intro"), (run?.last || 0) + 1400);
  }

  // ---- mount on the Community Workshop tab ----
  function active() {
    return [...document.querySelectorAll(".hall-tab")].some((t) => t.classList.contains("is-active") && /community workshop/i.test(sourceText(t)));
  }
  let mountedIn = null;
  function sync() {
    if (playing()) return;
    syncVueFavs();
    const pw = document.querySelector("section.pw");
    if (!enabled()) { unmount(); return; }
    if (!pw || !active()) { mountedIn = null; return; }
    if (!view) build();
    if (view.parentElement !== pw) {
      pw.prepend(view);
      pw.classList.add("vcw-on");
      if (mountedIn !== pw) {
        mountedIn = pw;
        readFavs(); loadIdentity(); loadDownloads();
        S.introDone = false;
        if (S.stockLoaded) render("stock");
        else { paintHead(); paintBar(); }
        loadStock(true); load(true); CAT.list();
      }
    }
    pw.classList.toggle("vcw-ranked", pw.classList.contains("es-lb-on"));
    if (parts.review) parts.review.hidden = !document.querySelector(".pw .es-workshop-review");
    dressDrawer();
  }
  function unmount() {
    if (!view?.isConnected && !document.querySelector(".pw.vcw-on, .vcw-drawer")) return;
    const pw = view?.parentElement;
    view?.remove();
    pw?.classList.remove("vcw-on", "vcw-ranked");
    document.querySelectorAll(".vcw-ddecor").forEach((n) => n.remove());
    document.querySelectorAll(".vcw-drawer").forEach((n) => n.classList.remove("vcw-drawer", "vcw-din"));
    mountedIn = null; drawerCode = "";
  }
  window.__vcDrillsMode = (one) => { try { localStorage.setItem(MODE_KEY, one ? "1" : "0"); } catch {} schedule(); paintModeRows(); };
  // The drill panel (Vue's drawer) gets key-art furniture and its own multi-part intro each time a drill opens.
  let drawerCode = "";
  function dressDrawer() {
    const drawer = document.querySelector(".pw .pw-drawer");
    if (!drawer) { if (drawerCode) { drawerCode = ""; readFavs(); paintFavs(); paintSaved(); paintBar(); } return; } // its bookmark may have changed
    drawer.classList.add("vcw-drawer");
    const code = drawer.dataset.esCode || drawer.querySelector(".pw-dr-no")?.textContent || "x";
    const host = drawer.querySelector(".pw-dr-cv") || drawer;
    if (host.querySelector(":scope > .vcw-ddecor") && drawerCode === code) return;
    drawerCode = code;
    drawer.querySelectorAll(".vcw-ddecor").forEach((n) => n.remove());
    const d = el("div", "vcw-ddecor vc-root");
    d.setAttribute("aria-hidden", "true");
    const it = byKey.size && ALL.find((x) => lc(x.code) === lc(drawer.dataset.esCode || String(drawer.querySelector(".pw-dr-no")?.textContent || "").match(/[a-f0-9]{16}/i)?.[0]));
    if (it) { // the drill's layout from above, and where you stand with it
      const model = el("canvas", "vcw-dplan"); d.append(model);
      V.mount(model, it.code, { version: it.item?.version, fh: 0.62, cy: 0.4, fw: 0.72, rest: 0.05, unit: 6 }, (p) => host.classList.toggle("vcw-hasplan", !!p));
      const r = rec(it), mine = el("div", "vcw-drec");
      if (r) { const b = el("span", ""); b.append(el("b", "", r.bestText), el("small", "", `${T("your best")} · ${r.n} ${r.n === 1 ? T("run") : T("runs")}`)); mine.append(bars(r, 12), b); d.append(mine); }
    }
    host.append(d);
    if (!reduced()) {
      drawer.classList.remove("vcw-din");
      void drawer.offsetWidth;
      drawer.classList.add("vcw-din");
      window.__vcChoreo?.choreograph(d);
    }
  }

  /** drills-open-v1: open the Drills browser with filters on, from any screen: { src, type, map, state, q, saved }.
   *  src "stock" | "community" | "mine" | "ai" | "dl"; type as on the chips ("Pre-aim", "Angle holding", ...); map = codename.
   *  false = the one-list browser is switched off in Settings. */
  window.__vcDrillsOpen = (f = {}) => {
    if (!enabled()) return false;
    Object.assign(S, { src: f.src || "", type: f.type ? T(f.type) : "", map: f.map || "", state: f.state || "", q: f.q || "", saved: !!f.saved, shown: PAGE });
    if (search) search.value = S.q;
    const tab = tabNamed(/community workshop/i);
    if (tab && !tab.classList.contains("is-active")) tab.click();
    let n = 0;
    const land = () => { if (!view?.isConnected || !S.stockLoaded) { if (++n < 60) setTimeout(land, 100); return; } if (search) search.value = S.q; render(false, true); parts.bar.scrollIntoView({ block: "start" }); };
    setTimeout(land, 60);
    return true;
  };
  window.addEventListener("vc-coach-change", () => { if (view?.isConnected) { paintBar(); paintGrid(false); } });
  let kindsSeen = "";
  window.addEventListener("aim-drill-catalog", () => { // the Target Workshop tasks' skills come with the catalog
    const now = CAT.peek().filter((d) => d.source === "target").map((d) => d.type).join();
    if (now === kindsSeen || !S.stockLoaded) return;
    kindsSeen = now; rebuild(); if (view?.isConnected && !playing()) { paintBar(); if (view.classList.contains("vcw-intro")) return; paintGrid(false, true); }
  });

  // The top bar's Favorites (lobby-bar.js presses the game's rail item) opens this view with Saved on: no page of its own.
  document.addEventListener("click", (e) => {
    const item = e.target.closest?.('.hall-rail-item[data-action="favorites"]');
    if (!item || !enabled()) return;
    e.preventDefault(); e.stopImmediatePropagation();
    S.saved = true; S.src = ""; S.map = ""; S.type = ""; S.state = ""; S.q = ""; S.shown = PAGE; if (search) search.value = "";
    const tab = [...document.querySelectorAll(".hall-topnav .hall-tab")].find((t) => /community workshop/i.test(sourceText(t)));
    if (tab && !tab.classList.contains("is-active")) tab.click();
    else render(false, true);
    setTimeout(() => { if (view?.isConnected) { render(false, true); parts.bar.scrollIntoView({ block: "start", behavior: reduced() ? "auto" : "smooth" }); } }, 400);
  }, true);

  // drills-mode-v1: Settings > General row "Drills browser: One list / Separate tabs" (same row look as skip-death-setting.js).
  function paintModeRows() {
    const on = enabled();
    for (const anchor of document.querySelectorAll('[data-setting="textReadability"]')) {
      let row = anchor.parentElement?.querySelector(':scope > [data-setting="vcDrillsMode"]');
      if (!row) {
        const scope = [...anchor.attributes].filter((a) => a.name.startsWith("data-v-")).map((a) => a.name);
        row = el("div", "hall-field hall-choice vcw-mode-row"); row.dataset.setting = "vcDrillsMode";
        const text = el("span", "hall-field-text"); text.append(el("b", "", T("Drills browser")), el("small", "", T("One list: premade and community drills together in Community Workshop. Separate tabs: the classic Community Workshop page")));
        const opts = el("div", "hall-choice-options"); opts.setAttribute("role", "radiogroup"); opts.setAttribute("aria-label", T("Drills browser"));
        for (const [v, label] of [[true, "One list"], [false, "Separate tabs"]]) {
          const b = el("button", "", T(label)); b.type = "button"; b.setAttribute("role", "radio"); b.dataset.vcDrills = String(v);
          b.addEventListener("click", () => window.__vcDrillsMode(v));
          opts.append(b);
        }
        row.append(text, opts);
        for (const n of [row, ...row.querySelectorAll("*")]) for (const a of scope) n.setAttribute(a, "");
        anchor.after(row);
      }
      for (const b of row.querySelectorAll("button")) { const a = b.dataset.vcDrills === String(on); b.classList.toggle("is-active", a); b.setAttribute("aria-checked", String(a)); }
    }
  }

  let queued = false;
  const schedule = () => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; paintModeRows(); sync(); }); };
  // Esc steps back one level: the game's drill panel closes itself; Ranked → back to the drills; then filters, one at a time.
  document.addEventListener("keydown", (e) => {
    if (e.key !== "Escape" || !view?.isConnected || playing()) return;
    if (document.querySelector(".pw .pw-drawer, .es-workshop-scrim, .es-sort-menu:not([hidden]), #vc-ws .vcw-sortlist:not([hidden])")) return;
    if (e.target === search) return;
    const pw = view.parentElement;
    if (pw?.classList.contains("es-lb-on")) {
      const back = pw.querySelector(".es-lb .es-lb-back") || pw.querySelector(".es-lb-switch [data-mode='browse']");
      if (back) { e.preventDefault(); e.stopImmediatePropagation(); back.click(); }
      return;
    }
    if (stepBack()) { e.preventDefault(); e.stopImmediatePropagation(); }
  }, true);
  window.addEventListener("aim-downloads-changed", () => { loadDownloads(); });
  window.addEventListener("storage", (e) => { if (e.key === FAV_KEY && view?.isConnected) { readFavs(); paintFavs(); paintSaved(); paintBar(); } });
  api?.onAuth?.(() => setTimeout(loadIdentity, 300));
  const start = () => {
    if (window.__aimWatchPage) window.__aimWatchPage(() => { if (!playing()) schedule(); }, { childList: true, subtree: true });
    else new MutationObserver(() => { if (!playing()) schedule(); }).observe(document.documentElement, { childList: true, subtree: true });
    document.addEventListener("click", (e) => {
      if (e.target.closest?.(".hall-tab")) setTimeout(schedule, 50);
      // Back from Ranked: the drills come in again, faster.
      if (e.target.closest?.(".es-lb-switch [data-mode='browse']") && view?.isConnected && view.parentElement.classList.contains("es-lb-on")) setTimeout(() => { schedule(); intro(view, 0.6); }, 60);
    }, true);
    schedule();
  };
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", start); else start();
})();

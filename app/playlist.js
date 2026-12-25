// playlist-v1 (3 Dec 2026); v2 look; v3 (3 Dec, user: "should match this ui"): Playlists is a map in the lobby.
// - Change map > Playlists: same wipe as the other maps. Left list = your playlists (search),
//   right = the picked playlist's drills, bottom row = name, facts, tools (Edit, Share code, Delete), Auto next /
//   Shuffle and START PLAYLIST. match-lobby.js calls window.__aimPlaylist.lobby for all of it.
// - Edit = the same stage with rounds −/+, remove, drag to reorder, add drill. No ready-made lists (v4): everyone starts empty.
// - Between rounds: the game's own result screen stays; one card at the bottom shows your score, the next drill and a
//   5 s ring. Same drill again = the game's "Play again"; next drill = the game's back button, then Start on its card.
// - At the end: the Playlists map opens on that playlist with the run's results in the stage ("es-playlist-runs-v1").
// playlist-mix-v1: one playlist can mix drills from VALORANT Training, the Community Workshop, Target Workshop, the
//   player's own and Coach's. drill-catalog.js knows every drill, playlist-core.js the rules (queue, what is next, share codes).
//   Community drills that are not on this PC are fetched when the playlist starts (prepareRun).
// Data: "es-playlists-v1" (your playlists), sessionStorage "es-playlist-live-v1" (the run in progress).
(() => {
  if (window.__aimPlaylist) return;
  try { if (localStorage.getItem("es-match-lobby") === "0") return; } catch {}

  const LISTS = "es-playlists-v1", RUNS = "es-playlist-runs-v1", LIVE = "es-playlist-live-v1", SEL = "es-playlist-sel-v1";
  const get = (k, d, s = localStorage) => { try { return JSON.parse(s.getItem(k)) ?? d; } catch { return d; } };
  const put = (k, v, s = localStorage) => { try { v == null ? s.removeItem(k) : s.setItem(k, JSON.stringify(v)); } catch {} };
  const L = () => window.__aimLobby;
  const el = (tag, cls, txt) => { const e = document.createElement(tag); if (cls) e.className = cls; if (txt !== undefined) e.textContent = txt; if (tag === "button") e.type = "button"; return e; };
  const bt = (cls, txt, fn) => { const b = el("button", cls, txt); b.addEventListener("click", (e) => { e.stopPropagation(); fn(e); }); return b; };
  // icons v1: the one vc-ui icon set (sprite from vc-ui/icons.js; <use> resolves once it is in)
  const VCI = (n, c = "") => `<svg class="vci vci-${n}${c ? " " + c : ""}" viewBox="0 0 24 24" aria-hidden="true" focusable="false"><use href="#vci-${n}"/></svg>`;
  const ic = (cls, n, txt) => { const e = el("span", cls); e.innerHTML = VCI(n); if (txt) e.append(document.createTextNode(txt)); return e; };
  const ibt = (cls, n, fn, txt) => { const b = bt(cls, undefined, fn); b.innerHTML = VCI(n); if (txt) b.append(document.createTextNode(txt)); return b; };
  const lb = (cls, txt, val) => { const b = el("button", cls, txt); b.dataset.act = "pl"; b.dataset.val = val; return b; }; // handled by the lobby's click -> act("pl")
  const fmt = (n, timed) => (n == null || !Number.isFinite(n) ? "—" : timed ? `${n.toFixed(2)}s` : Math.round(n).toLocaleString("en-US"));
  const uid = () => Math.random().toString(36).slice(2, 10);
  const CORE = window.__aimPlaylistCore, CAT = () => window.__aimDrillCatalog;
  const plural = (n, w) => `${n} ${w}${n === 1 ? "" : "s"}`;
  const pic2 = (cls, x) => { const d = pic(cls, x?.src); if (x && !x.src && x.mapId) CAT()?.paint(d, x.mapId); return d; };
  const pic = (cls, src) => { const d = el("div", cls); if (src) d.style.backgroundImage = `url("${src}")`; return d; };

  // ---- Drills: the lobby's own list first (names, best score, versions), then the catalog (every source) ----
  const drills = () => L()?.drills() || [];
  const drillOf = (code) => drills().find((d) => d.code === code || d.codes.includes(code));
  const SRC = { training: "VALORANT Training", target: "Target Workshop", community: "Community", yours: "Yours", ai: "AI Coach" };
  const bare = (n) => CAT()?.bare(n) ?? n;
  function infoOf(code) {
    const d = drillOf(code), c = CAT()?.find(code) || (d && CAT()?.find(d.code));
    if (!d && !c) return null;
    const source = c?.source || (/^AI\s*·/.test(d.name) ? "ai" : d.map === "My scenarios" ? "yours" : "training");
    return { code: d?.code || c.code, codes: d?.codes || [c.code], name: bare(d?.name || c.name), map: d && d.map !== "My scenarios" ? d.map : c?.map || "", mapId: c?.mapId || d.mapId,
      type: (source === "target" ? c?.type : d?.type || c?.type) || "", src: d?.src || "", source, author: c?.author || "", where: c?.where || "lobby", installed: !!d || c.installed,
      timed: d ? /^s/i.test(d.unit || "") : !!c.timed };
  }
  // The name of a drill that has since been deleted: remembered while it was still there.
  const NAMES = "es-playlist-names-v1";
  let names = get(NAMES, {});
  const nameOf = (code) => names[code] || "";
  function remember() {
    const used = {};
    for (const p of mine()) for (const it of p.items) { const n = infoOf(it.code)?.name || names[it.code]; if (n) used[it.code] = n; }
    if (JSON.stringify(used) !== JSON.stringify(names)) put(NAMES, (names = used));
  }
  const goneText = () => (!CAT()?.ready ? "Looking it up…" : CAT().state.community === "failed" ? "Not on this PC, and the Community Workshop can't be reached" : "No longer in the workshop");
  function allRuns() { const r = get("al-workshop-runs-v1", []); return Array.isArray(r) ? r.filter((x) => x && x.shareCode && !x.deletedAt) : []; }
  const valueOf = (r, timed) => (timed ? (r.end === "cleared" && Number.isFinite(r.seconds) ? r.seconds : null) : Number.isFinite(r.score) ? r.score : null);
  function bestOf(codes, timed) {
    let best = null;
    for (const r of allRuns()) if (codes.includes(r.shareCode)) { const v = valueOf(r, timed); if (v != null && (best == null || (timed ? v < best : v > best))) best = v; }
    return best;
  }
  const minutes = (p) => Math.max(1, Math.round(p.items.reduce((a, it) => a + it.rounds * 75, 0) / 60)); // rough: 75 s a round

  const mine = () => get(LISTS, []);
  const saveMine = (v) => { put(LISTS, v); setTimeout(remember, 0); };
  const find = (id) => mine().find((p) => p.id === id);
  function edit(id, fn) { const all = mine(), p = all.find((x) => x.id === id); if (!p) return; fn(p); saveMine(all); }
  const runsOf = (pid) => get(RUNS, []).filter((x) => x.pid === pid);
  const optsOf = (p) => Object.assign({ auto: true, shuffle: false }, p.opts);

  // rank-v2 (5 Dec 2026, user: "add the ranks here so player gets to choose drill and rank"): an Enemy rank stepper on
  // each drill row. It is the drill's own rank (the same save as the lobby's stepper), so Start playlist and ▶ Play use it.
  // Drills whose bots don't shoot get an empty cell (keeps the columns lined up).
  const RK = () => window.__aimEnemyRank;
  function rankCell(code) {
    const ranks = RK()?.ranks, st = code && RK()?.cards?.get(code);
    if (!ranks || !st || !st.eligible) return el("span", "es-pl-rk none");
    const at = Math.max(0, ranks.findIndex((x) => x.id === st.rank)), r = ranks[at];
    const box = el("div", "es-pl-rk");
    const go = (i) => { const n = ranks[Math.max(0, Math.min(ranks.length - 1, i))]; if (n && n.id !== st.rank) { const p = RK().set(code, n.id); repaint(); Promise.resolve(p).finally(repaint); } };
    const less = ibt("", "chevron-l", () => go(at - 1)), more = ibt("", "chevron", () => go(at + 1));
    less.disabled = at <= 0; more.disabled = at >= ranks.length - 1;
    less.setAttribute("aria-label", "Lower enemy rank"); more.setAttribute("aria-label", "Higher enemy rank");
    const mid = el("div", "es-pl-rkv");
    if (r.id !== "off") { const i = el("img"); i.src = `/studio/icons/ranks/${r.id}.png`; i.alt = ""; i.draggable = false; mid.append(i); }
    const tx = el("span"); tx.append(el("b", "", r.id === "off" ? "Off" : r.name), el("small", "", "Enemy rank")); mid.append(tx);
    box.title = r.reaction ? `Reacts ${((r.reaction[0] + r.reaction[1]) / 2).toFixed(2)} s · ${r.heads ? "goes for your head" : "aims at your body"}` : "Bots don't shoot back";
    box.append(less, mid, more);
    return box;
  }
  // playlist-length-v1 (5 Dec 2026, user: "only add round length"): a Round length stepper on each drill row. Unlike the
  // rank, it belongs to the playlist row (item.secs) and is used only while the playlist plays: the lobby's own pick is put
  // back after (SWAP). No item.secs = the lobby's pick. Drills without a round length get an empty cell.
  const lenInfo = new Map(); // code -> info | null | "loading"
  const sayLen = (n) => (n >= 120 && n % 60 === 0 ? `${n / 60} min` : `${n} sec`);
  function lenCell(p, i, code) {
    const info = code ? lenInfo.get(code) : null;
    if (code && info === undefined) {
      lenInfo.set(code, "loading");
      Promise.resolve(L()?.length?.(code)).then((v) => { lenInfo.set(code, v || null); repaint(); }, () => lenInfo.set(code, null));
    }
    if (!info || info === "loading") return el("span", "es-pl-len none");
    const it = p.items[i], base = info.lobby || info.def, now = it.secs && info.lengths.includes(it.secs) ? it.secs : base;
    const at = info.lengths.indexOf(now);
    const box = el("div", `es-pl-len${now !== base ? " is-changed" : ""}`);
    const go = (j) => {
      const n = info.lengths[Math.max(0, Math.min(info.lengths.length - 1, j))];
      edit(p.id, (pp) => { if (n === base) delete pp.items[i].secs; else pp.items[i].secs = n; });
      repaint();
    };
    const less = ibt("", "chevron-l", () => go(at - 1)), more = ibt("", "chevron", () => go(at + 1));
    less.disabled = at <= 0; more.disabled = at >= info.lengths.length - 1;
    less.setAttribute("aria-label", "Shorter round"); more.setAttribute("aria-label", "Longer round");
    const tx = el("span"); tx.append(el("b", "", sayLen(now)), el("small", "", "Round"));
    box.title = now !== base ? `Only in this playlist · lobby: ${sayLen(base)}` : "Same as the lobby";
    box.append(less, tx, more);
    return box;
  }
  // The lobby's own length while a playlist length is in use: { code, seconds } (0 = drill default). Kept in localStorage so a
  // closed game still puts it back next time.
  const SWAP = "es-playlist-len-swap-v1";
  let swapBusy = false;
  async function useLength(code, secs) { // secs = 0: no playlist length for this round
    const sw = get(SWAP, null);
    if (sw && (sw.code !== code || !secs)) { await L()?.setLength?.(sw.code, sw.seconds); put(SWAP, null); }
    if (!secs) return;
    const info = await L()?.length?.(code);
    if (!info) return;
    if (!get(SWAP, null)) put(SWAP, { code, seconds: info.lobby });
    await L()?.setLength?.(code, secs);
  }
  function restoreLength() { // back in the lobby with nothing playing: the lobby's own length again
    if (swapBusy || !get(SWAP, null)) return;
    swapBusy = true;
    useLength("", 0).finally(() => { swapBusy = false; lenInfo.clear(); repaint(); });
  }
  const setOpt = (p, k, v) => edit(p.id, (pp) => { pp.opts = { ...optsOf(pp), [k]: v }; });

  // ---- Share codes ----
  const { enc, dec } = CORE;

  // =========================================================== The Playlists map (match-lobby.js asks, we paint)
  let sel = get(SEL, ""), editing = false, picking = false, q = "", showRun = "";
  const all = () => mine(); // playlist-v4 (3 Dec, user): no ready-made lists, everyone starts empty
  const current = () => find(sel) || all()[0] || null;
  function choose(id) { if (id !== sel) { editing = picking = false; showRun = ""; } sel = id; put(SEL, id); }
  const isAiList = (p) => !!CAT()?.isAi(p.name);
  function rows(type, query) {
    const s = String(query || "").trim().toLowerCase();
    const list = mine().filter((p) => !s || p.name.toLowerCase().includes(s));
    return list.map((p) => {
      const runs = runsOf(p.id), best = runs.length ? Math.max(...runs.map((r) => r.total || 0)) : 0;
      return { id: p.id, name: bare(p.name), sub: [...(isAiList(p) ? ["AI Coach"] : []), plural(p.items.length, "drill"), `${minutes(p)} min`], src: p.items.map((it) => infoOf(it.code)?.src).find(Boolean) || "", right: best ? fmt(best) : "" };
    });
  }
  function step(dir, type, query) {
    const list = rows(type, query); if (!list.length) return;
    const i = list.findIndex((r) => r.id === current()?.id);
    choose(list[Math.min(list.length - 1, Math.max(0, i + dir))].id);
  }
  function create(items = [], name) {
    const list = mine(), p = { id: uid(), name: name || `Playlist ${list.length + 1}`, items, opts: { auto: true }, made: Date.now() };
    list.push(p); saveMine(list); choose(p.id); editing = true; picking = !items.length; q = "";
    return p;
  }
  const repaint = () => {
    const box = document.querySelector(".es-plx"), top = box ? box.scrollTop : 0, focus = document.activeElement?.closest?.(".es-plx .pick") ? document.activeElement.selectionStart : null;
    L()?.repaint();
    const nb = document.querySelector(".es-plx"); if (nb) nb.scrollTop = top; requestAnimationFrame(fitMark);
    if (focus != null) { const i = document.querySelector(".es-plx .pick input"); if (i) { i.focus({ preventScroll: true }); i.setSelectionRange(focus, focus); } }
  };

  const TOOL = { edit: "edit", share: "share", del: "delete" };
  function tool(val, label) {
    const b = lb("es-ml-tool", undefined, val);
    b.setAttribute("aria-label", label);
    b.innerHTML = VCI(TOOL[val]);
    b.append(el("span", "tip", label));
    return b;
  }
  function flag(val, label, on, title) {
    const b = lb("es-ml-flag", undefined, val);
    b.setAttribute("role", "switch"); b.setAttribute("aria-checked", String(on)); b.setAttribute("aria-label", label);
    if (title) b.title = title;
    b.append(el("b", "", on ? "On" : "Off"), el("small", "", label));
    return b;
  }

  // stage-bg-v1: dark diagonal stripes + the playlist's name huge in red outline
  // the panel's lower half: how the time splits over the drills, then the last runs of this playlist
  function shape(p, runs) {
    const box = el("div", "es-pl-shape"), all = p.items.reduce((a, it) => a + it.rounds, 0) || 1, bar = el("div", "bar"), key = el("ol", "key");
    p.items.forEach((it, i) => {
      const name = infoOf(it.code)?.name || nameOf(it.code) || "Missing drill", seg = el("i"), li = el("li");
      seg.style.flexGrow = it.rounds; seg.title = `${name}, ${plural(it.rounds, "round")}`; seg.style.setProperty("--i", i);
      li.style.setProperty("--i", i);
      li.append(el("i"), el("span", "", bare(name)), el("b", "", `${Math.round((it.rounds / all) * 100)}%`));
      bar.append(seg); key.append(li);
    });
    box.append(el("h4", "", "How the time splits"), bar, key);
    { const maps = new Map(); // the maps this playlist takes you to
      for (const it of p.items) { const x = infoOf(it.code), k = x?.map || (x ? SRC[x.source] : ""); if (k) { const o = maps.get(k) || { n: 0, src: x.src }; o.n += it.rounds; maps.set(k, o); } }
      if (maps.size) { const g = el("div", "maps"); for (const [k, o] of [...maps].slice(0, 4)) { const c = el("div"); if (o.src) c.style.backgroundImage = `url("${o.src}")`; c.append(el("b", "", k), el("small", "", plural(o.n, "round"))); g.append(c); } box.append(el("h4", "", maps.size === 1 ? "Map" : "Maps"), g); } }
    const last = runs.filter((r) => r.total > 0).slice(-12);
    if (last.length > 1) {
      const top = Math.max(...last.map((r) => r.total)), bars = el("div", "es-ml-bars");
      for (const r of last) { const b = el("i", r.total === top ? "is-best" : ""); b.style.setProperty("--h", (0.14 + 0.86 * (r.total / top)).toFixed(3)); b.title = fmt(r.total); bars.append(b); }
      box.append(el("h4", "", `Last ${last.length} runs`), bars);
    }
    return box;
  }

  function backdrop(name) { const bg = el("div", "es-pl-bg"), b = el("b", "", name); b.style.setProperty("--n", Math.max(4, name.length)); bg.append(b); return bg; } // layout-v1: --n = letters, so the name always fits on one line

  // layout-v1: the watermark only shows in free space; if the drill list (or the picker) reaches it, it is hidden
  function fitMark() {
    const b = document.querySelector(".es-pl-bg b"), list = document.querySelector(".es-plx .list"); if (!b) return;
    const lb = list ? list.getBoundingClientRect().bottom : 0, sc = document.querySelector(".es-plx");
    const over = lb > b.getBoundingClientRect().top + b.offsetHeight * .18 || (sc && sc.scrollHeight > sc.clientHeight + 2);
    b.style.visibility = over ? "hidden" : "";
  }
  addEventListener("resize", () => requestAnimationFrame(fitMark));
  // no-edit-v1: renaming ends with Enter, Esc, or any click outside the name box
  function endRename(save) {
    if (!editing) return;
    const n = document.querySelector(".es-pl-name"), p = current();
    const v = n ? n.value.replace(/\s+/g, " ").trim() : "";
    editing = false;
    if (save && p && v && v !== p.name) edit(p.id, (pp) => { pp.name = v; });
    repaint();
  }
  document.addEventListener("click", (e) => { if (editing && !e.target.closest?.(".es-pl-name")) setTimeout(() => endRename(true), 0); }, true);

  function stage(plan, foot) {
    const p = current();
    const box = el("div", "es-plx");
    if (!p) {
      const empty = el("div", "empty"), go = el("button", "es-ml-go es-pl-first", "New playlist");
      go.type = "button"; go.dataset.act = "plnew";
      // r6 (vc-ui): a designed empty state: edge label, headline, three numbered step cards, then the action.
      const edge = el("div", "edge"), steps = el("div", "steps");
      edge.append(el("b", "", "02"), el("span", "", "Playlists"), el("i"));
      for (const [n, h, t] of [["01", "Pick drills", "Any map, any mode. Add from the drill card."], ["02", "Set rounds", "How many runs of each, in your order."], ["03", "Play through", "Back to back, no menus in between."]]) {
        const c = el("div", "step"); c.append(el("em", "", n), el("b", "", h), el("span", "", t)); steps.append(c);
      }
      empty.append(edge, el("h2", "", "No playlists yet"), el("p", "", "Pick the drills you want, set how many rounds each, and play them back to back."), steps, go);
      box.append(empty);
      plan.replaceChildren(backdrop(""), box); foot.replaceChildren(); return;
    }
    const run = showRun && runsOf(p.id).find((r) => r.id === showRun);
    if (run) { results(p, run, box, foot); plan.replaceChildren(backdrop(p.name), box); return; }

    if (!CAT()?.ready) CAT()?.list().catch(() => {});
    if (picking || !p.items.length) { // add-any-v1: the picker takes the page, your order stays next to it
      box.classList.add("is-pick");
      box.append(order(p), picker(p));
    } else {
      const list = el("div", "list");
      p.items.forEach((it, i) => list.append(row(p, it, i)));
      list.append(ibt("addrow", "plus", () => { picking = true; repaint(); document.querySelector(".es-pk-find input")?.focus({ preventScroll: true }); }, "Add drills"));
      box.append(list);
    }
    const back = backdrop(p.name);
    plan.replaceChildren(back, box);
    requestAnimationFrame(fitMark);

    // bottom row, the same parts as a drill's
    const who = el("div", "es-ml-who"), facts = el("div", "es-ml-facts");
    const rounds = p.items.reduce((a, i) => a + i.rounds, 0), runs = runsOf(p.id), best = runs.length ? Math.max(...runs.map((r) => r.total || 0)) : 0;
    if (editing) {
      const name = el("input", "es-ml-name es-pl-name");
      name.value = p.name; name.maxLength = 40; name.spellcheck = false;
      // no-edit-v1: Enter or a click elsewhere saves, Esc cancels; the page is redrawn only after the click has landed
      name.addEventListener("keydown", (e) => { e.stopPropagation(); if (e.key === "Enter") { e.preventDefault(); endRename(true); } if (e.key === "Escape") endRename(false); });
      name.addEventListener("input", () => { const v = name.value.trim(); back.firstChild.textContent = v; back.firstChild.style.setProperty("--n", Math.max(4, v.length)); }); // stage-bg-v1
      who.append(name);
    } else { // no-edit-v1: the name itself is the rename button
      const t = el("button", "es-pl-title"); t.type = "button"; t.dataset.act = "pl"; t.dataset.val = "edit"; t.title = "Rename";
      t.append(el("h1", "", bare(p.name))); t.insertAdjacentHTML("beforeend", VCI("edit"));
      who.append(t);
    }
    { const top = p.items.map((it) => infoOf(it.code)?.src).find(Boolean), art = el("i", "es-ml-art"); // the picture of its first drill
      if (top) art.style.backgroundImage = `url("${top}")`;
      who.prepend(art, Object.assign(el("p", "es-ml-kind"), { textContent: "Playlist" })); }
    { const nums = el("dl", "es-ml-big is-3"); // the playlist in numbers
      for (const [k, v] of [["Drills", p.items.length], ["Rounds", rounds], ["Minutes, about", minutes(p)]]) { const r = el("div"); r.append(el("dt", "", k), el("dd", "", String(v))); nums.append(r); }
      who.append(nums); }
    { const by = {}; for (const it of p.items) { const x = infoOf(it.code)?.source; if (x) by[x] = (by[x] || 0) + 1; } // what the mix is made of
      const k = Object.keys(SRC).filter((x) => by[x]); if (k.length > 1) for (const x of k) { const t = el("span", "es-pl-mix", `${by[x]} ${SRC[x]}`); t.dataset.src = x; facts.append(t); } }
    if (best) { const b = el("span", "best"); b.append(el("span", "", "Best"), el("b", "", fmt(best))); facts.append(b); }
    const tools = el("span", "es-ml-tools");
    tools.append(tool("share", "Copy share code"));
    tools.append(tool("del", "Delete playlist"));
    facts.append(tools);
    who.append(facts);
    if (p.items.length) who.append(shape(p, runs));
    const act = el("div", "es-ml-act");
    const o = optsOf(p);
    if (live && live.phase === "paused" && live.pid === p.id && !editing) { // layout-v1: paused controls live in the bottom row, nothing floats
      act.classList.add("es-pl-paused");
      const q = cur(), txt = el("div", "es-pl-at");
      txt.append(el("small", "", `Paused · drill ${live.i + 1} of ${live.queue.length}`), el("b", "", q?.name || ""));
      act.append(txt, lb("es-pl-ghost", "Stop", "pstop"), lb("es-pl-ghost", "Skip drill", "pskip"), lb("es-pl-ghost", "Finish", "pfinish"), lb("es-ml-go", "Resume", "presume"));
      foot.replaceChildren(who, act); return;
    }
    act.append(flag("auto", "Auto next", o.auto, "The next drill starts 8 s after the results"), flag("shuffle", "Shuffle", o.shuffle, "Play the drills in a random order"));
    { const go = el("button", "es-ml-go"); go.append(el("span", "", "Start playlist"), el("i", "vc-chev")); go.dataset.act = "start"; go.disabled = !p.items.length || (!!live && live.phase === "prepare"); act.append(go); }
    foot.replaceChildren(who, act);
  }

  // Buttons in the bottom row land here (match-lobby act "pl").
  function act(val, b) {
    if (val === "presume") { paused(false); live.phase = "launch"; saveLive(); repaint(); return; }
    if (val === "pskip") { paused(false); live.results[live.i].skipped = true; next(true); repaint(); return; }
    if (val === "pfinish") { paused(false); finish(); return; }
    if (val === "pick-done") { picking = false; repaint(); return; }
    if (val === "pstop") { stop(); repaint(); return; }
    const p = current(); if (!p) return;
    if (val === "edit") { editing = true; repaint(); const n = document.querySelector(".es-pl-name"); n?.focus(); n?.select(); return; } // no-edit-v1: "edit" = rename the playlist
    if (val === "done") { document.querySelector(".es-pl-name")?.dispatchEvent(new Event("change")); editing = picking = false; repaint(); return; }
    if (val === "auto" || val === "shuffle") { setOpt(p, val, !optsOf(p)[val]); repaint(); return; }
    if (val === "share") { shareCode(p, b.querySelector(".tip")); return; } // playlist-share-v1
    if (val === "del") {
      const tip = b.querySelector(".tip");
      if (!b.dataset.sure) { b.dataset.sure = "1"; b.classList.add("is-sure"); say(tip, "Click again to delete", 2500, () => { delete b.dataset.sure; b.classList.remove("is-sure"); }); return; }
      saveMine(mine().filter((x) => x.id !== p.id)); choose(all()[0]?.id || ""); repaint(); return;
    }
  }
  function say(tip, txt, ms = 1400, after) { if (!tip) return; const old = tip.dataset.txt || tip.textContent; tip.dataset.txt = old; tip.textContent = txt; tip.style.visibility = "visible"; setTimeout(() => { tip.textContent = old; tip.style.visibility = ""; after?.(); }, ms); }

  // map-rows-v1: the row thumbnail is the drill's flat map (the lobby's own drawing), cached per drill
  const mapCache = new Map(); // code -> { svg: string, bots: number } | null
  function mapThumb(d) {
    const box = el("div", "th mm");
    const put = (m) => { if (m) { box.innerHTML = m.svg; box.dataset.bots = m.bots; } else if (d?.src) { box.classList.remove("mm"); box.style.backgroundImage = `url("${d.src}")`; } };
    if (!d) return box;
    if (mapCache.has(d.code)) { put(mapCache.get(d.code)); return box; }
    L()?.plan?.(d.code, 360, 200, false).then((svg) => {
      const m = svg ? (svg.setAttribute("preserveAspectRatio", "xMidYMid slice"), { svg: svg.outerHTML, bots: svg.querySelectorAll("circle").length }) : null;
      mapCache.set(d.code, m);
      document.querySelectorAll(`.es-plx .th.mm[data-code="${CSS.escape(d.code)}"]`).forEach((b) => { b.innerHTML = m ? m.svg : ""; if (!m && d.src) { b.classList.remove("mm"); b.style.backgroundImage = `url("${d.src}")`; } });
      document.querySelectorAll(`.es-plx .bots[data-code="${CSS.escape(d.code)}"] b`).forEach((b) => { b.textContent = m ? String(m.bots) : "–"; });
    }).catch(() => mapCache.set(d.code, null));
    box.dataset.code = d.code;
    return box;
  }
  const col = (cls, val, label, code) => { const c = el("div", `col ${cls}`); if (code) c.dataset.code = code; c.append(el("b", "", val), el("span", "", label)); return c; };

  // ---- moving a drill: drag its row, or the grip with the arrow keys ----
  let dragFrom = -1;
  function move(p, from, to) {
    if (from === to || from < 0 || to < 0 || to >= p.items.length) return;
    edit(p.id, (pp) => { const [m] = pp.items.splice(from, 1); pp.items.splice(to, 0, m); });
    repaint();
  }
  function movable(r, p, i) {
    const grip = ibt("grip", "grip", () => {});
    grip.title = "Drag to move (or arrow keys)"; grip.setAttribute("aria-label", `Move, place ${i + 1} of ${p.items.length}`);
    grip.addEventListener("keydown", (e) => {
      const d = e.key === "ArrowUp" ? -1 : e.key === "ArrowDown" ? 1 : 0; if (!d) return;
      e.preventDefault(); e.stopPropagation(); move(p, i, i + d);
      document.querySelectorAll(".es-plx .grip")[Math.max(0, Math.min(p.items.length - 1, i + d))]?.focus({ preventScroll: true });
    });
    r.draggable = true;
    r.addEventListener("dragstart", (e) => { dragFrom = i; r.classList.add("dragging"); e.dataTransfer.effectAllowed = "move"; });
    r.addEventListener("dragend", () => { r.classList.remove("dragging"); dragFrom = -1; });
    r.addEventListener("dragover", (e) => { if (dragFrom < 0) return; e.preventDefault(); r.classList.toggle("over", dragFrom !== i); r.classList.toggle("is-below", dragFrom < i); });
    r.addEventListener("dragleave", () => r.classList.remove("over"));
    r.addEventListener("drop", (e) => { e.preventDefault(); move(p, dragFrom, i); });
    return grip;
  }
  function rounds(p, it, i) {
    const stepper = el("div", "step");
    const setR = (n) => { edit(p.id, (pp) => { pp.items[i].rounds = CORE.clamp(pp.items[i].rounds + n); }); repaint(); };
    const less = ibt("", "minus", () => setR(-1)), more = ibt("", "plus", () => setR(1));
    less.disabled = it.rounds <= 1; more.disabled = it.rounds >= 9;
    less.setAttribute("aria-label", "Fewer rounds"); more.setAttribute("aria-label", "More rounds");
    const pips = el("i", "pips"); pips.setAttribute("aria-hidden", "true"); for (let k = 0; k < it.rounds; k++) pips.append(el("i"));
    const txt = el("span", "", plural(it.rounds, "round")); txt.append(pips); stepper.append(less, txt, more);
    return stepper;
  }
  function remover(p, i, name) {
    const rm = ibt("rm", "close", () => { edit(p.id, (pp) => pp.items.splice(i, 1)); repaint(); });
    rm.setAttribute("aria-label", `Remove ${name}`); rm.title = "Remove from this playlist";
    return rm;
  }
  function srcTag(source) { const t = el("span", "es-src", SRC[source] || ""); t.dataset.src = source; return t; }
  // A drill's own layout where it is known (the Drills browser's drawing), over its map's picture.
  function shot(d) {
    const box = el("div", "th");
    if (!d) return box;
    CAT()?.paint(box, d.mapId);
    if (window.__vcDrill) { const cv = el("canvas"); cv.setAttribute("aria-hidden", "true"); box.append(cv); window.__vcDrill.mount(cv, d.code, {}, (p) => { if (p) box.classList.add("has-plan"); }); }
    return box;
  }

  // your last runs of this drill as bars, and your best, on the playlist row
  function recordCell(d) {
    const box = el("div", "es-pl-rec");
    if (!d) return box;
    const vals = allRuns().filter((r) => d.codes.includes(r.shareCode)).sort((a, b) => (Date.parse(a.createdAt) || 0) - (Date.parse(b.createdAt) || 0)).map((r) => valueOf(r, d.timed)).filter((v) => v != null);
    if (!vals.length) { box.classList.add("is-none"); box.append(el("small", "", "Not played yet")); return box; }
    const last = vals.slice(-8), lo = Math.min(...last), hi = Math.max(...last), best = d.timed ? Math.min(...vals) : Math.max(...vals), bars = el("div", "bars");
    for (const v of last) { const k = hi === lo ? 1 : d.timed ? (hi - v) / (hi - lo) : (v - lo) / (hi - lo), b = el("i", v === best ? "is-best" : ""); b.style.height = `${Math.round(22 + 78 * k)}%`; b.title = fmt(v, d.timed); bars.append(b); }
    const t = el("div"); t.append(el("b", "", fmt(best, d.timed)), el("small", "", `Best of ${plural(vals.length, "run")}`));
    box.append(t, bars);
    return box;
  }

  function row(p, it, i) {
    const d = infoOf(it.code), lob = drillOf(it.code), r = el("div", `row${d ? "" : " gone"}`), name = d?.name || nameOf(it.code) || "Unknown drill";
    const nm = el("div");
    const sub = el("small", "", d ? [d.map, d.type, d.source === "community" && d.author ? `by ${d.author}` : ""].filter(Boolean).join(" · ") : goneText());
    nm.append(el("b", "", name), sub);
    if (d) { const line = el("div", "es-pl-where"); line.append(srcTag(d.source), sub); if (!d.installed) line.append(ic("es-pl-dl", "download", "Downloads when you start")); nm.insertBefore(line, nm.children[1] || null); }
    r.append(movable(r, p, i), el("span", "n", String(i + 1)), lob ? mapThumb(lob) : shot(d), nm);
    const code = lob ? (lob.codes.includes(it.code) ? it.code : lob.code) : "";
    const go = d ? ibt("play1", "play", () => playOne(d.code, it.secs), "Play") : el("span"); // play-one-v1
    if (d) { go.title = "Play only this drill"; go.setAttribute("aria-label", `Play only ${name}`); }
    if (d) { const ctl = el("div", "es-pl-ctl"); ctl.append(rounds(p, it, i), lenCell(p, i, d.installed ? d.code : ""), rankCell(code)); nm.append(ctl); } // rank-v2, playlist-length-v1
    if (d?.src) r.style.setProperty("--art", `url("${d.src}")`);
    r.append(recordCell(d), go, remover(p, i, name));
    return r;
  }

  // add-any-v1: adding drills = one list over every source, with search, source, type and map. A card is in or out
  // (toggle-v1); your order is on the left, so a warm-up can go Target > Training > Community in one go.
  function order(p) {
    const box = el("aside", "es-pk-order"), head = el("header"), n = p.items.reduce((a, i) => a + i.rounds, 0);
    head.append(el("b", "", bare(p.name)), el("span", "", p.items.length ? `${plural(n, "round")}, about ${minutes(p)} min` : "Pick drills from any source. They play in the order you add them."));
    box.append(head);
    const ol = el("div", "es-pk-ol");
    p.items.forEach((it, i) => {
      const d = infoOf(it.code), r = el("div", `es-pk-it${d ? "" : " gone"}`), t = el("div"), name = d?.name || nameOf(it.code) || "Unknown drill";
      if (d) r.dataset.src = d.source;
      t.append(el("b", "", name), el("small", "", d ? [d.source === "target" ? "" : d.map, d.type].filter(Boolean).join(" · ") || SRC[d.source] : goneText()));
      const st = rounds(p, it, i); st.children[1].textContent = `×${it.rounds}`; st.children[1].title = plural(it.rounds, "round");
      r.append(movable(r, p, i), el("span", "n", String(i + 1)), t, st, remover(p, i, name));
      ol.append(r);
    });
    box.append(ol);
    if (p.items.length) box.append(lb("es-pk-done", "Done", "pick-done")); else box.append(importBox());
    return box;
  }
  const PK = { pid: "", el: null, q: "", src: "", type: "", map: "", shown: 48 };
  /** One entry per drill: the Easy / Hard versions of a training drill are one card, like in the lobby. */
  function pickable() {
    const seen = new Map();
    for (const c of CAT()?.peek() || []) { const old = seen.get(c.group); if (!old) seen.set(c.group, { ...c, codes: [c.code] }); else { old.codes.push(c.code); if (c.level === "Easy") old.code = c.code; } }
    const by = {}, out = []; // sources take turns, so "All drills" shows every kind at once
    for (const d of seen.values()) (by[d.source] = by[d.source] || []).push(d);
    const ks = Object.keys(SRC).filter((k) => by[k]);
    for (let i = 0; out.length < seen.size; i++) for (const k of ks) if (by[k][i]) out.push(by[k][i]);
    return out;
  }
  function picker(p) {
    if (PK.pid !== p.id) Object.assign(PK, { pid: p.id, el: null, q: "", src: "", type: "", map: "", shown: 48 });
    if (!PK.el) buildPicker();
    PK.paint();
    return PK.el;
  }
  function buildPicker() {
    const box = (PK.el = el("section", "es-pk")), bar = el("div", "es-pk-bar"), find = el("label", "es-pk-find"), inp = el("input"), srcs = el("div", "es-pk-srcs"), line = el("div", "es-pk-line"), grid = el("div", "es-pk-grid"), foot = el("div", "es-pk-foot");
    inp.type = "search"; inp.placeholder = "Search every drill: name, map, type or creator"; inp.spellcheck = false; inp.setAttribute("aria-label", "Search drills");
    find.innerHTML = VCI("search"); find.append(inp); bar.append(find);
    srcs.setAttribute("role", "group"); srcs.setAttribute("aria-label", "Source");
    box.append(bar, srcs, line, grid, foot);
    let t = 0;
    inp.addEventListener("input", () => { clearTimeout(t); t = setTimeout(() => { PK.q = inp.value; PK.shown = 48; PK.paint(); }, 90); });
    inp.addEventListener("keydown", (e) => { e.stopPropagation(); if (e.key === "Escape") { e.preventDefault(); if (inp.value) { inp.value = PK.q = ""; PK.paint(); } else inp.blur(); } });
    const has = (d, o = {}) => { const F = { ...PK, ...o }, q = F.q.trim().toLowerCase();
      return (!F.src || d.source === F.src) && (!F.type || d.type === F.type) && (!F.map || d.map === F.map) && (!q || q.split(/\s+/).every((w) => `${d.name} ${d.map} ${d.type} ${d.author || ""} ${SRC[d.source]} ${d.code}`.toLowerCase().includes(w))); };
    const tally = (list, key) => { const m = new Map(); for (const d of list) if (d[key]) m.set(d[key], (m.get(d[key]) || 0) + 1); return m; };
    const chip = (label, n, on, fn, src) => { const b = bt(`es-pk-chip${on ? " on" : ""}`, undefined, fn); b.append(el("span", "", label), el("em", "", String(n))); b.setAttribute("aria-pressed", String(on)); if (src) b.dataset.src = src; return b; };
    const set = (k, v) => { PK[k] = PK[k] === v ? "" : v; PK.shown = 48; PK.paint(); };
    PK.paint = () => {
      const p = find_(PK.pid); if (!p) return;
      const all = pickable(), st = CAT()?.state || {}, coach = document.documentElement.dataset.vcCoach === "on";
      const bySrc = tally(all.filter((d) => has(d, { src: "" })), "source"), total = tally(all, "source");
      srcs.replaceChildren(chip("All drills", all.filter((d) => has(d, { src: "" })).length, !PK.src, () => { PK.src = ""; PK.paint(); }));
      for (const s of Object.keys(SRC)) if (total.get(s) || PK.src === s || (s === "ai" && coach) || s === "community") {
        const b = chip(SRC[s], bySrc.get(s) || 0, PK.src === s, () => set("src", s), s);
        if (s === "community" && st.community !== "ok") b.lastChild.textContent = st.community === "failed" ? "offline" : "…";
        srcs.append(b);
      }
      const types = tally(all.filter((d) => has(d, { type: "" })), "type"), maps = tally(all.filter((d) => has(d, { map: "" })), "map");
      if (PK.type && !types.has(PK.type)) types.set(PK.type, 0);
      if (PK.map && !maps.has(PK.map)) maps.set(PK.map, 0);
      const sel_ = el("select", "es-pk-map"); sel_.setAttribute("aria-label", "Map");
      sel_.append(new Option("Every map", "")); for (const [m, n] of [...maps].sort((a, b) => a[0].localeCompare(b[0]))) sel_.append(new Option(`${m} (${n})`, m));
      sel_.value = PK.map; sel_.addEventListener("change", () => { PK.map = sel_.value; PK.shown = 48; PK.paint(); });
      line.replaceChildren(sel_, ...[...types].sort((a, b) => b[1] - a[1]).map(([k, n]) => chip(k, n, PK.type === k, () => set("type", k))));
      const hits = all.filter((d) => has(d));
      const cards = hits.slice(0, PK.shown).map((d) => {
        const at = p.items.findIndex((i) => d.codes.includes(i.code)), key = d.code + "|" + d.name + d.source;
        let c = [...grid.children].find((x) => x.dataset?.key === key);
        if (!c) {
          c = bt("es-pk-card", undefined, () => {
            const inside = mine().find((x) => x.id === PK.pid)?.items.some((i) => d.codes.includes(i.code));
            edit(PK.pid, (pp) => { if (inside) pp.items = pp.items.filter((i) => !d.codes.includes(i.code)); else pp.items.push({ code: d.code, rounds: 1 }); });
            repaint();
          });
          c.dataset.key = key; c.dataset.src = d.source;
          const t = el("div", "t"); t.append(srcTag(d.source), el("b", "", bare(d.name)), el("small", "", [d.source === "target" ? "" : d.map, d.type, d.source === "community" && d.author ? `by ${d.author}` : ""].filter(Boolean).join(" · ")));
          c.append(shot(d), t, el("span", "tag"));
        }
        const tag = c.lastChild, on = at >= 0; // the tag is the place in your order
        if (tag.dataset.at !== String(at)) { tag.dataset.at = at; tag.innerHTML = on ? `<i>${at + 1}</i>` : VCI("plus"); }
        c.classList.toggle("in", on); c.setAttribute("aria-pressed", String(on));
        c.title = on ? `Take ${bare(d.name)} out` : `Add ${bare(d.name)}${d.installed ? "" : " (downloads when you start)"}`;
        return c;
      });
      const same = cards.length === grid.children.length && cards.every((c, i) => grid.children[i] === c);
      if (!same) grid.replaceChildren(...cards);
      foot.replaceChildren();
      if (!hits.length) {
        const none = el("div", "es-pk-none"), busy = !CAT()?.ready;
        none.append(el("b", "", busy ? "Loading drills" : PK.src === "ai" && !total.get("ai") ? "No Coach drills yet" : PK.src === "community" && st.community === "failed" ? "The Community Workshop can't be reached" : "Nothing matches"),
          el("p", "", busy ? "" : PK.src === "ai" && !total.get("ai") ? "Drills Coach makes from your matches show up here." : PK.src === "community" && st.community === "failed" ? "Check your connection. Drills on this PC still work." : "Try another word, source or type."));
        if (!busy && (PK.q || PK.type || PK.map || PK.src)) none.append(bt("es-pk-clear", "Clear filters", () => { Object.assign(PK, { q: "", src: "", type: "", map: "" }); inp.value = ""; PK.paint(); }));
        foot.append(none);
      } else if (hits.length > PK.shown) foot.append(bt("es-pk-more", `Show more (${hits.length - PK.shown} left)`, () => { PK.shown += 96; PK.paint(); }));
    };
  }
  const find_ = (id) => mine().find((p) => p.id === id);
  let catTimer = 0;
  window.addEventListener("aim-drill-catalog", () => { clearTimeout(catTimer); catTimer = setTimeout(() => { remember(); lenInfo.clear(); if (L()?.isOpen() && !training()) repaint(); }, 60); });
  window.addEventListener("vc-coach-change", () => { if (picking && L()?.isOpen()) PK.paint?.(); });

  // playlist-share-v1 (5 Dec 2026): Share = a short code (PL-XXXXXXXX) from the workshop service, with your own drills inside,
  // so anyone can play the whole playlist. Same playlist = same code (remembered here, no request). Signed out: the old
  // long PL1 code (official + Community drills only). Import: either code; drills you don't have are downloaded when you start.
  const WS = () => window.__aimDesktop?.workshop;
  const errText = (e) => String(e?.message || e || "").replace(/^Error invoking remote method '[^']+': (Error: )?/, "");
  const codeOf = (it) => { const d = infoOf(it.code); return d ? (d.codes.includes(it.code) ? it.code : d.code) : it.code; };
  const copy = (txt) => (navigator.clipboard ? navigator.clipboard.writeText(txt).then(() => true, () => false) : Promise.resolve(false));
  async function shareCode(p, tip) {
    const items = p.items.map((it) => { const code = codeOf(it), st = RK()?.cards?.get(code); return { code, rounds: it.rounds, ...(st && st.eligible && st.rank ? { rank: st.rank } : {}) }; });
    const sig = JSON.stringify([p.name, items]);
    if (p.shared && p.shared.sig === sig) { say(tip, (await copy(p.shared.code)) ? `Copied ${p.shared.code}` : "Copy failed", 2500); return; }
    if (!WS()?.sharePlaylist) { say(tip, (await copy(enc(p))) ? "Copied" : "Copy failed"); return; }
    say(tip, "Sharing…", 15000);
    try {
      const r = await WS().sharePlaylist({ name: p.name, items });
      edit(p.id, (pp) => { pp.shared = { sig, code: r.code }; });
      say(tip, (await copy(r.code)) ? `Copied ${r.code}` : "Copy failed", 3000);
    } catch (e) {
      const m = errText(e);
      if (/sign in/i.test(m)) say(tip, (await copy(enc(p))) ? "Copied long code · sign in to Discord for a short code with your own drills" : "Copy failed", 4500);
      else say(tip, m || "Could not share", 4500);
    }
  }
  async function applyRanks(items) {
    for (const it of items) if (it.rank) await fetch(`/api/local/enemy-rank?code=${encodeURIComponent(it.code)}&set=${encodeURIComponent(it.rank)}`, { headers: { "X-Aim-Local": "1" }, cache: "no-store" }).catch(() => {});
  }
  function importBox() {
    const box = el("div", "imp"), inp = el("input"), msg = el("small");
    inp.placeholder = "…or paste a playlist code (PL-…) and press Enter"; inp.spellcheck = false;
    let busy = false;
    inp.addEventListener("keydown", async (e) => {
      e.stopPropagation();
      if (e.key !== "Enter" || busy) return;
      const v = inp.value.trim(), p = current(); if (!p) return;
      let got = null;
      if (/^PL-?[2-9A-HJKMNP-Z]{8}$/i.test(v)) {
        if (!WS()?.getPlaylist) { msg.textContent = "This version can't read short codes."; return; }
        busy = true; inp.disabled = true; msg.textContent = "Getting the playlist and its drills…";
        try {
          const r = await WS().getPlaylist(v);
          got = { name: String(r.name || "Shared playlist").slice(0, 40), items: r.items.map((i) => ({ code: i.code, rounds: CORE.clamp(i.rounds) })) };
          await applyRanks(r.items);
        } catch (err) { msg.textContent = errText(err) || "This playlist could not be read."; }
        busy = false; inp.disabled = false;
        if (!got) return;
      } else {
        got = dec(v);
        if (!got || !got.items.length) { msg.textContent = "That is not a playlist code."; return; }
      }
      // Community drills that are not here yet are fetched when the playlist starts; a deleted one stays as a greyed row.
      edit(p.id, (pp) => { pp.items = got.items; if (/^Playlist \d+$/.test(pp.name)) pp.name = got.name; });
      editing = picking = false;
      window.dispatchEvent(new CustomEvent("aim-downloads-changed"));
      repaint();
    });
    box.append(inp, msg);
    return box;
  }

  // "Add to playlist" from anywhere a drill is shown (lobby, Drills browser, drill panel, Target Workshop): a small menu by
  // the button. A playlist that has the drill shows a check; clicking it again takes the drill out.
  function add(code, anchor) {
    const open_ = document.querySelector(".es-pl-menu"), again = open_?.dataset.code === code;
    open_?.close?.(); if (again) return;
    CAT()?.list().catch(() => {});
    const m = el("div", "es-pl-menu"), d = infoOf(code), codes = d?.codes || [code];
    m.dataset.code = code; m.setAttribute("role", "dialog"); m.setAttribute("aria-label", "Add to playlist");
    const off = (e) => { if (e.type === "keydown" ? e.key === "Escape" : !m.contains(e.target) && !anchor?.contains?.(e.target)) { if (e.type === "keydown") { e.preventDefault(); e.stopImmediatePropagation(); } m.close(); } };
    m.close = () => { m.remove(); document.removeEventListener("pointerdown", off, true); window.removeEventListener("keydown", off, true); };
    const paint = (fresh) => {
      const head = el("h3", "", "Add to playlist"), list = el("div", "l");
      for (const p of mine()) {
        const on = p.items.some((i) => codes.includes(i.code)), b = bt(on ? "has" : "", undefined, () => { edit(p.id, (pp) => { if (on) pp.items = pp.items.filter((i) => !codes.includes(i.code)); else pp.items.push({ code, rounds: 1 }); }); paint(on ? "" : p.id); if (L()?.isOpen()) repaint(); });
        const t = el("span"); t.append(el("b", "", bare(p.name)), el("small", "", p.id === fresh ? `Added, now ${plural(p.items.length, "drill")}` : plural(p.items.length, "drill")));
        b.append(t); b.insertAdjacentHTML("beforeend", VCI(on ? "check" : "plus")); b.setAttribute("aria-pressed", String(on));
        list.append(b);
      }
      m.replaceChildren(head, list, ibt("new", "plus", () => { const all_ = mine(), p = { id: uid(), name: `Playlist ${all_.length + 1}`, items: [{ code, rounds: 1 }], opts: { auto: true }, made: Date.now() }; all_.push(p); saveMine(all_); paint(p.id); if (L()?.isOpen()) repaint(); }, "New playlist with this drill"));
      const last = find(fresh); if (last) m.append(ibt("open", "playlist", () => { m.close(); open(last.id); }, `Open ${bare(last.name)}`));
      place();
    };
    const place = () => {
      const r = anchor?.getBoundingClientRect?.() || { left: innerWidth / 2 - 130, right: innerWidth / 2 + 130, top: innerHeight / 2, bottom: innerHeight / 2 }, w = m.offsetWidth, h = m.offsetHeight;
      m.style.left = `${Math.max(12, Math.min(innerWidth - w - 12, (r.left + r.right) / 2 - w / 2))}px`;
      m.style.top = `${r.top - h - 8 > 12 ? r.top - h - 8 : Math.min(innerHeight - h - 12, r.bottom + 8)}px`;
    };
    document.body.append(m);
    paint("");
    m.querySelector("button")?.focus({ preventScroll: true });
    setTimeout(() => { document.addEventListener("pointerdown", off, true); window.addEventListener("keydown", off, true); }, 0);
  }

  // The run's results, in the stage.
  function results(p, run, box, foot) {
    const before = runsOf(p.id).filter((r) => r.at < run.at), prev = before[0];
    const list = el("div", "list");
    run.items.forEach((it, i) => {
      const vals = it.scores.filter((v) => v != null);
      const top1 = vals.length ? (it.timed ? Math.min(...vals) : Math.max(...vals)) : null;
      const dv = top1 != null && it.prior != null ? (it.timed ? it.prior - top1 : top1 - it.prior) : null;
      const r = el("div", "row is-res");
      const nm = el("div"); nm.append(el("b", "", it.name), el("small", "", it.skipped ? it.why || "Skipped" : [it.sub, vals.length > 1 ? `best of ${vals.length}` : "", it.acc != null ? `${Math.round(it.acc)}% accuracy` : ""].filter(Boolean).join(" · ")));
      r.append(el("span", "n", String(i + 1)), pic2("th", it), nm, el("span", "s", fmt(top1, it.timed)),
        el("span", `d ${dv == null ? "" : dv > 0 ? "up" : dv < 0 ? "dn" : ""}`, dv == null ? (it.prior == null && top1 != null ? "first score" : "") : dv > 0 ? "new best" : dv === 0 ? "= best" : "−" + (it.timed ? Math.abs(dv).toFixed(2) + "s" : fmt(Math.abs(dv))) + " off best"));
      list.append(r);
    });
    box.append(list);
    const who = el("div", "es-ml-who"), facts = el("div", "es-ml-facts");
    const diff = prev ? run.total - prev.total : null;
    who.append(el("h1", "", `${run.name} done`));
    const tot = el("span", "best"); tot.append(el("span", "", "Total"), el("b", "", fmt(run.total)));
    facts.append(tot);
    if (diff != null) facts.append(el("span", diff >= 0 ? "up" : "dn", `${diff >= 0 ? "+" : "−"}${fmt(Math.abs(diff))} vs last time`));
    facts.append(el("span", "", `${Math.floor(run.secs / 60)}:${String(run.secs % 60).padStart(2, "0")} played`));
    who.append(facts);
    const act = el("div", "es-ml-act");
    const back = bt("es-ml-flag es-pl-back", undefined, () => { showRun = ""; repaint(); });
    back.append(el("b", "", "Back"), el("small", "", "Playlist"));
    const go = el("button", "es-ml-go", "Play again"); go.type = "button"; go.dataset.act = "start";
    act.append(back, go);
    foot.replaceChildren(who, act);
  }

  // play-one-v1: play a single drill from a playlist, like from its map. A paused playlist run waits ("solo") and is still there afterwards.
  let one = null; // { q, tries }: the single drill on its way into a round
  async function playOne(code, secs) {
    if (live && live.phase !== "paused") return; // a run is going: its own buttons drive it
    const q = CORE.queue([{ code, rounds: 1, secs }], infoOf, { nameOf });
    if (STEPS.some((s) => s.needs(q[0]))) {
      const job = (prep = { queue: q, one: true, retry: () => { if (prep === job) prep = null; hidePrep(); playOne(code, secs); } });
      const bad = await CORE.prepare(q, STEPS, () => paintPrep(job), () => prep !== job);
      if (!bad) return;
      if (bad.length) { job.ask = true; paintPrep(job); return; }
      prep = null; hidePrep();
    }
    if (live) { live.phase = "solo"; live.soloAt = Date.now(); live.soloBegan = false; shownPause = false; saveLive(); }
    else soloAt = Date.now();
    swapBusy = true; // playlist-length-v1: this row's length for this one round; put back once the lobby shows again
    useLength(q[0].lcode, secs || 0).finally(() => { swapBusy = false; one = { q: q[0], tries: 0 }; });
  }
  let soloAt = 0; // a ▶ Play without a playlist run: keep its length until that round is over
  function play() { const p = current(); if (p) { showRun = ""; start(p.id); } }
  function open(id) { if (id) choose(id); let n = 0; const go = () => { if (!showPage() && ++n < 60) setTimeout(go, 150); }; go(); }

  // =========================================================== Playing a playlist
  let live = get(LIVE, null, sessionStorage);
  const saveLive = () => put(LIVE, live, sessionStorage);
  const cur = () => live && live.queue[live.i];

  // ---- where the player is: the game's tabs. Each drill starts from its own tab, natively. ----
  const TRAINING = /valorant training/i, TARGET = /target workshop/i;
  const tabText = (n) => window.__aimLang?.sourceText?.(n) ?? n?.textContent ?? "";
  const tabOf = (re) => [...document.querySelectorAll(".hall-topnav .hall-tab")].find((t) => re.test(tabText(t)));
  const tabOn = (re) => !!tabOf(re)?.classList.contains("is-active");
  const goTab = (re) => { const t = tabOf(re); t?.click(); return !!t; };
  const loading = () => !!document.querySelector(".al-wkload");
  const atHome = () => !training() && !overlay() && !loading() && !document.pointerLockElement && !document.querySelector(".al-trainer-shell.al-session-active") && !!document.querySelector(".hall-topnav .hall-tab");
  /** The Playlists page, from whatever tab is open. false = not there yet, ask again. */
  function showPage() {
    if (!atHome()) return false;
    if (!tabOn(TRAINING)) { goTab(TRAINING); return false; }
    if (!L()?.ready()) return false;
    L().showPlaylists();
    return true;
  }
  /** Start this drill the way its own tab does. "wait" = the tab is still coming, false = the drill isn't there. */
  function enter(q) {
    const tab = q.where === "target" ? TARGET : TRAINING;
    if (!tabOn(tab)) return goTab(tab) ? "wait" : false;
    if (q.where === "target") return !!window.__aimTargetWorkshop?.show(q.code, true);
    if (!L()?.ready()) return "wait";
    return L().start(q.code);
  }

  // ---- Before the first round: what the drills of this run need. THE one place for it: a step here runs for every drill
  // that needs it, on the same card (progress, error, try again, skip). E.g. map files on demand: { needs: (x) => the map
  // x.mapId is not here, run: (x) => fetch it, does: "Downloading map" }.
  const STEPS = [
    { does: "Downloading", needs: (x) => x.source === "community" && !x.installed, async run(x) {
      if (!WS()?.download) throw new Error("Can't be downloaded in this version");
      try { await WS().download(x.code, true); } catch (e) { throw new Error(errText(e) || "The download failed"); }
      window.dispatchEvent(new CustomEvent("aim-downloads-changed"));
    } },
    // on-demand-content-v1: the drill's map, when it is not on this PC yet (content-api.js)
    { does: (x) => "Map: " + window.__aimContent.label(window.__aimContent.map(x.mapId)), needs: (x) => !!x.mapId && !!window.__aimContent && window.__aimContent.map(x.mapId).state !== "installed", run: (x) => window.__aimContent.mapReady(x.mapId, () => { if (prep) paintPrep(prep); }) },
  ];
  const doing = (x) => { const does = STEPS.find((s) => s.needs(x))?.does; return (typeof does === "function" ? does(x) : does) || "Downloading"; };
  function start(pid) {
    const p = find(pid); if (!p || !p.items.length) return false;
    prep = null; hidePrep();
    live = { pid, name: bare(p.name), opts: optsOf(p), phase: "prepare", startedAt: Date.now() };
    saveLive();
    tick();
    return true;
  }
  let prep = null, prepCard = null;
  async function prepareRun(again) { // also after a reload in the middle of it: tick() calls it while the phase is "prepare"
    if (prep) return;
    const p = find(live.pid); if (!p) { stop(); return; }
    const job = (prep = { queue: null, retry: () => { if (prep === job) prep = null; prepareRun(true); } });
    const off = () => prep !== job || live?.phase !== "prepare";
    if (p.items.some((it) => !drillOf(it.code))) {
      const wait = setTimeout(() => { if (!off()) paintPrep(job); }, 350);
      await (again && CAT()?.state.community === "failed" ? CAT().refresh() : CAT()?.list())?.catch?.(() => {});
      clearTimeout(wait);
    }
    if (off()) return;
    job.queue = CORE.queue(p.items, infoOf, { shuffle: live.opts.shuffle, nameOf });
    for (const x of job.queue) if (x.need === "gone") x.why = goneText();
    const bad = await CORE.prepare(job.queue, STEPS, () => { if (!off()) paintPrep(job); }, off);
    if (!bad || off()) return;
    if (bad.length) { job.ask = true; paintPrep(job); return; }
    launchRun(job);
  }
  function launchRun(job) {
    prep = null; hidePrep();
    live = CORE.begin({ pid: live.pid, name: live.name, opts: live.opts, queue: job.queue, prior: (x) => bestOf(x.codes, x.timed) });
    if (live.i >= live.queue.length) { stop(); repaint(); return; }
    saveLive();
    tick();
  }
  function hidePrep() { prepCard?.remove(); prepCard = null; document.removeEventListener("keydown", prepKeys, true); }
  function prepKeys(e) {
    if (!prepCard || e.key !== "Escape") return;
    e.preventDefault(); e.stopPropagation(); cancelPrep();
  }
  function cancelPrep() { const solo = prep?.one; prep = null; hidePrep(); if (!solo) stop(); repaint(); }
  function paintPrep(job) {
    if (prep !== job) return;
    const q = job.queue, shown = q ? q.filter((x) => x.need || x.touched) : [];
    if (q) for (const x of q) if (x.need) x.touched = true;
    const seen = new Set(), list = (q ? q.filter((x) => x.touched && !seen.has(x.code) && seen.add(x.code)) : shown), left = list.filter((x) => x.need === "todo" || x.need === "busy").length, bad = list.filter((x) => x.need === "gone" || x.need === "failed");
    if (!prepCard) { prepCard = el("div"); prepCard.id = "es-pl-prep"; prepCard.setAttribute("role", "dialog"); prepCard.setAttribute("aria-label", "Getting the drills"); document.body.append(prepCard); document.addEventListener("keydown", prepKeys, true); }
    prepCard.replaceChildren();
    const play = q ? q.filter((x) => !x.need).length : 0, head = el("header");
    head.append(el("h2", "", !q ? "Looking up the drills" : job.ask ? `${plural(bad.length, "drill")} can't be played` : "Getting your drills"),
      el("p", "", !q ? "" : job.ask ? (play ? `The other ${play === 1 ? "one is" : play + " are"} ready.` : "Nothing in this playlist can be played right now.") : `${list.length - left} of ${list.length} ready. They stay on this PC after that.`));
    const bar = el("i", "bar"); bar.style.setProperty("--f", String(list.length ? (list.length - left) / list.length : 0)); if (!job.ask) bar.classList.add("is-on");
    prepCard.append(head, bar);
    const ul = el("ul");
    for (const x of list) {
      const li = el("li", `is-${x.need || "ok"}`);
      li.innerHTML = VCI(x.need === "gone" || x.need === "failed" ? "close" : x.need ? "download" : "check");
      li.append(el("b", "", x.name), el("span", "", x.need === "gone" || x.need === "failed" ? x.why : x.need === "busy" ? doing(x) : x.need ? "Waiting" : "Ready"));
      ul.append(li);
    }
    prepCard.append(ul);
    const ft = el("footer");
    ft.append(bt("quiet", "Cancel", cancelPrep));
    if (job.ask) { ft.append(bt("quiet", "Try again", job.retry)); if (play && !job.one) { const go = bt("go", play === 1 ? "Play the other one" : `Play the other ${play}`, () => launchRun(job)); ft.append(go); } }
    prepCard.append(ft);
    if (job.ask) ft.lastChild.focus({ preventScroll: true });
  }
  function stop() { live = null; saveLive(); hideCard(); paused(false); }

  const overlay = () => document.querySelector(".al-result-overlay");
  const training = () => document.body.classList.contains("al-training-active");
  const newest = () => allRuns().reduce((m, r) => Math.max(m, r.createdAt || 0), 0);

  function launch() {
    const q = cur();
    if (!atHome()) return;
    // playlist-length-v1: this row's round length (or the lobby's own) before Start
    if (swapBusy) return;
    const want = q.secs ? q.lcode + ":" + q.secs : "";
    if (live.lenSet !== want) { swapBusy = true; useLength(q.lcode, q.secs).then(() => { if (live) { live.lenSet = want; saveLive(); } }).finally(() => { swapBusy = false; }); return; }
    const now = newest(), ok = enter(q);
    if (ok === true) { live.seen = now; live.phase = "playing"; live.began = false; live.sawLoad = false; live.back = 0; live.launchedAt = Date.now(); live.tries = 0; live.waitRun = 0; saveLive(); return; }
    live.tries = (live.tries || 0) + 1;
    // The game reads its drill list when the tab opens: a drill that was just downloaded needs one look at the other tab.
    if (ok === false && !live.flipped && q.where !== "target") { live.flipped = true; live.tries = 0; saveLive(); goTab(TARGET); return; }
    if (live.tries > (ok === "wait" ? 50 : 15)) { const r = live.results[live.i]; r.skipped = true; r.why = "It could not be started"; next(true); }
  }

  function record() {
    const q = cur(), res = live.results[live.i];
    const run = allRuns().filter((r) => q.codes.includes(r.shareCode) && (r.createdAt || 0) > (live.seen || 0)).sort((a, b) => b.createdAt - a.createdAt)[0];
    if (!run && Date.now() - (live.waitRun || (live.waitRun = Date.now())) < 2500) return false; // the run is saved a moment after the screen shows
    res.scores.push(run ? valueOf(run, q.timed) : null);
    if (run && Number.isFinite(run.accuracy) && run.shots) res.acc.push(run.accuracy); // percent
    live.seen = run ? run.createdAt : live.seen;
    live.r++; live.waitRun = 0;
    return true;
  }

  // What comes after this result: "again" (same drill), "next" or "done".
  const plan = () => CORE.after(live);

  function next(fromLobby) {
    if (!CORE.advance(live)) { finish(); return; }
    live.phase = fromLobby ? "launch" : "to-lobby"; saveLive();
  }

  function cont(how) { // Space / ring / timer on the card
    hideCard();
    const ov = overlay(), what = how || plan();
    if (what === "again") { live.phase = "playing"; live.began = true; live.stale = Date.now(); live.seen = newest(); saveLive(); ov?.querySelector(".al-primary-btn")?.click(); return; }
    ov?.querySelector(".al-secondary-btn")?.click();
    if (what === "done") { finish(); return; }
    next(false);
  }

  function finish() {
    const run = CORE.summary(live, uid());
    const all = get(RUNS, []); all.unshift(run); put(RUNS, all.slice(0, 200));
    live = { phase: "summary", run: run.id, pid: run.pid }; saveLive();
  }

  // ---- The card over the game's result screen ----
  let card = null, timer = 0;
  function hideCard() { clearInterval(timer); card?.remove(); card = null; document.removeEventListener("keydown", cardKeys, true); }
  const retry = () => { const res = live.results[live.i]; live.r--; res.scores.pop(); if (res.acc.length > res.scores.length) res.acc.pop(); cont("again"); }; // the new try counts instead of this one
  // our end screen (vc-ui/round.js) carries the playlist itself: Next drill, Play again, Leave. The card below is only
  // for result screens without it. result() = what those buttons say, go() = press one ("next", "skip", "again", "leave").
  const onScreen = () => !!overlay()?.classList.contains("vc-eog");
  let want = "";
  function result() {
    if (!live?.queue || !cur() || live.stale || !["playing", "card"].includes(live.phase)) return null;
    const r = live.r + (live.phase === "playing" ? 1 : 0), at = { ...live, r }, what = CORE.after(at), ni = CORE.nextIndex(live), q = cur(), n = live.queue[ni];
    return { name: live.name, what, i: live.i, n: live.queue.length, round: r, rounds: q.rounds, auto: !!live.opts.auto, next: n ? { name: n.name, sub: n.sub, at: ni, pic: () => pic2("th", n) } : null, steps: live.queue.map((x, i) => (x.need ? "gone" : i < live.i ? "done" : i === live.i ? "now" : "")), part: Math.min(1, r / q.rounds) };
  }
  function go(how) {
    if (!result()) return false;
    if (live.phase === "playing") { want = how; return true; } // the run is still being saved: right after that
    want = "";
    if (how === "again") retry();
    else if (how === "leave") { const ov = overlay(), pid = live.pid; hideCard(); stop(); ov?.querySelector(".al-secondary-btn")?.click(); open(pid); }
    else cont(how === "skip" ? (CORE.nextIndex(live) < 0 ? "done" : "next") : undefined);
    return true;
  }
  const hideOnly = () => { hideCard(); live.phase = "card-off"; saveLive(); }; // the game's own buttons still work
  function cardKeys(e) {
    if (!card) return;
    const k = e.code;
    if (k === "Space" || k === "Enter") { e.preventDefault(); e.stopPropagation(); cont(); }
    else if (k === "KeyR") { e.preventDefault(); e.stopPropagation(); retry(); }
    else if (k === "Escape") { e.preventDefault(); e.stopPropagation(); hideCard(); stop(); }
  }
  function showCard() {
    hideCard();
    if (onScreen()) { if (want) go(want); return; }
    const q = cur(), res = live.results[live.i], what = plan(), v = res.scores[res.scores.length - 1];
    card = el("div"); card.id = "es-pl-card";
    const seg = el("div", "seg");
    live.queue.forEach((x, i) => { const s = el("i"); s.className = i < live.i ? "d" : i === live.i ? "c" : ""; if (i === live.i) s.style.setProperty("--f", `${Math.min(1, live.r / x.rounds)}`); seg.append(s); });
    const inn = el("div", "in");
    const left = el("div");
    left.append(el("small", "", q.rounds > 1 ? `Finished · round ${live.r} of ${q.rounds}` : "Finished"), el("h2", "", q.name), el("div", "sc", fmt(v, q.timed)));
    const better = v != null && res.prior != null && (q.timed ? v < res.prior : v > res.prior);
    if (better) left.append(ic("pb", "record", ` new best ${q.timed ? "−" + (res.prior - v).toFixed(2) + "s" : "+" + fmt(v - res.prior)}`));
    else if (v != null && res.prior == null) left.append(ic("pb", "trend-up", " first score"));
    const ring = bt("ring", undefined, () => cont());
    ring.setAttribute("aria-label", "Go now");
    ring.innerHTML = `<svg viewBox="0 0 64 64"><circle cx="32" cy="32" r="29" fill="none" stroke="#1c2027" stroke-width="4"/><circle class="arc" cx="32" cy="32" r="29" fill="none" stroke="#ff4655" stroke-width="4" stroke-dasharray="182.2" stroke-dashoffset="0"/></svg><span></span>`;
    const right = el("div", "nx");
    if (what === "done") right.append(el("small", "", "Next"), el("h2", "", "Results"));
    else {
      const ni = CORE.nextIndex(live), n = what === "again" ? q : live.queue[ni];
      right.append(el("small", "", what === "again" ? `Again · round ${live.r + 1} of ${q.rounds}` : `Next · ${ni + 1} of ${live.queue.length}`), el("h2", "", n.name), el("p", "", what === "again" ? n.sub : [SRC[n.source], n.sub].filter(Boolean).join(" · ")), pic2("th", n));
    }
    inn.append(left, ring, right);
    const ft = el("div", "ft");
    const key = (k, t, fn) => { const b = bt("", undefined, fn); b.append(el("kbd", "", k), document.createTextNode(t)); return b; };
    ft.append(key("Space", "go now", () => cont()), key("R", "retry", retry), key("Esc", "stop playlist", () => { hideCard(); stop(); }));
    const hide = ibt("hide", "close", hideOnly);
    hide.setAttribute("aria-label", "Hide");
    hide.title = "Hide (use the game's buttons)";
    card.append(seg, inn, ft, hide);
    document.body.append(card);
    document.addEventListener("keydown", cardKeys, true);
    const span = ring.querySelector("span"), arc = ring.querySelector(".arc");
    if (!live.opts.auto) { span.innerHTML = VCI("play"); return; }
    let t = 5; span.textContent = t;
    requestAnimationFrame(() => requestAnimationFrame(() => { arc.style.transition = "stroke-dashoffset 5s linear"; arc.style.strokeDashoffset = "182.2"; }));
    timer = setInterval(() => { t--; span.textContent = Math.max(0, t); if (t <= 0) { clearInterval(timer); cont(); } }, 1000);
  }

  // ---- In the lobby: paused bar; the results open on the Playlists map ----
  let shownPause = false; // layout-v1: the paused controls are drawn by stage() in the bottom row
  function paused(on) {
    if (!on) { shownPause = false; return; }
    if (shownPause) return;
    if (current()?.id !== live.pid || picking) { choose(live.pid); editing = picking = false; showRun = ""; }
    if (showPage()) shownPause = true;
  }
  function summary(id) {
    const run = get(RUNS, []).find((r) => r.id === id);
    if (!run) return true;
    if (!atHome() || !tabOn(TRAINING) || !L()?.ready()) { showPage(); return false; }
    choose(run.pid); editing = picking = false; showRun = run.id; L().showPlaylists();
    return true;
  }

  // ---- The loop (only while a playlist is running) ----
  function tick() {
    if (!live) return;
    const ov = overlay(), tr = training(), lobby = atHome();
    switch (live.phase) {
      case "prepare": prepareRun(); break;
      case "launch": if (lobby) launch(); break;
      case "to-lobby": if (lobby) { live.phase = "launch"; saveLive(); launch(); } break;
      case "playing":
        if (tr && !live.began) { live.began = true; saveLive(); }
        if (live.stale) { // Play again was pressed: the old result screen has to go first, it is not a new result
          if (!ov) { live.stale = 0; saveLive(); }
          else if (Date.now() - live.stale > 8000) { live.stale = 0; live.phase = "card"; live.r++; live.results[live.i].scores.push(null); saveLive(); }
          break;
        }
        if (ov) { if (record()) { live.phase = "card"; saveLive(); showCard(); } }
        else if (!tr && lobby && live.began) { live.phase = "paused"; saveLive(); } // quit mid-round (Esc > Quit)
        else if (!tr && !live.began && loading()) { if (!live.sawLoad) { live.sawLoad = true; saveLive(); } live.back = 0; } // the map is loading, however long it takes
        else if (!tr && !live.began && live.sawLoad) { if (lobby && Date.now() - (live.back || (live.back = Date.now())) > 4000) { live.phase = "paused"; saveLive(); } } // back out of the loading screen
        else if (!tr && !live.began && Date.now() - (live.launchedAt || 0) > 20000) { live.phase = "launch"; saveLive(); } // Start did nothing: try again
        break;
      case "card": case "card-off":
        if (!ov) { // the player used the game's own buttons
          hideCard();
          if (tr) { live.phase = "playing"; live.began = true; live.seen = newest(); if (live.r >= cur().rounds) live.r = cur().rounds - 1; saveLive(); }
          else if (lobby) { const w = plan(); if (w === "done") finish(); else if (w === "next") next(true); else { live.phase = "launch"; saveLive(); } }
        } else if (live.phase === "card" && !card && !onScreen()) showCard();
        break;
      case "paused": if (tr) { paused(false); live.phase = "playing"; live.began = true; saveLive(); } else if (lobby) { paused(true); if (live.lenSet) { live.lenSet = null; saveLive(); } restoreLength(); } break; // playlist-length-v1: lobby length while paused
      case "solo": // play-one-v1
        if (tr) { if (!live.soloBegan) { live.soloBegan = true; saveLive(); } }
        else if (lobby && !ov && (live.soloBegan || Date.now() - (live.soloAt || 0) > 20000)) { live.phase = "paused"; delete live.soloBegan; saveLive(); }
        break;
      case "summary": if (summary(live.run)) { live = null; saveLive(); } break;
    }
  }
  setInterval(() => {
    if (one && !swapBusy && atHome()) { // play-one-v1: the single drill, from its own tab
      const ok = enter(one.q);
      if (ok === true) { one = null; soloAt = Date.now(); }
      else if (ok === false && !one.flipped && one.q.where !== "target") { one.flipped = true; goTab(TARGET); }
      else if (++one.tries > 40) one = null;
      return;
    }
    if (live) tick();
    // playlist-length-v1: nothing playing and the lobby is up -> the lobby's own round length again
    else if (L()?.ready() && !overlay() && !training() && Date.now() - soloAt > 20000) restoreLength();
  }, 400);
  // Esc while editing: leave Edit (the lobby's own Esc does nothing on the stage).
  document.addEventListener("keydown", (e) => {
    if (e.key !== "Escape" || !editing || !L()?.isOpen() || e.target.closest?.("input") || document.body.classList.contains("al-training-active")) return;
    e.stopPropagation(); editing = picking = false; repaint();
  }, true);

  window.__aimPlaylist = {
    open, add, start, stop, result, go, info: infoOf, sources: SRC, get live() { return live; },
    lobby: { count: () => all().length, tabs: () => [], rows, selected: () => current()?.id || "", select: choose, step, create: () => create(), stage, act, play },
  };
})();

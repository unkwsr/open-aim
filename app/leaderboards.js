// leaderboards-page-v1 (15 Dec 2026): LEADERBOARDS tab in the lobby's top bar. Home: featured board, your ranks,
// every Community Workshop board (one /v1/boards read). Board: one rolling top 100, your row pinned,
// Train this. Built like Collection (collection.js): a fixed page under the top bar, closed by any other tab.
(() => {
  if (window.__aimLeaderboards) return;
  window.__aimLeaderboards = true;
  const api = window.__aimDesktop?.workshop;
  if (!api?.boards || !api?.scores) return;

  let page = null, tabButton = null, deactivated = null;
  const state = { view: "home", code: null, query: "", index: null, board: null, loading: false, error: "", me: null };
  // supporter-perks-v1 (15 Dec 2026, user): a supporter's name is a gradient, their picture gets a ring and their
  // row an edge bar, in the colour they picked. The service only ever sends the key, so these stay readable.
  const PERKS = {
    ember: ["#ff8a3d", "#ff5d6a"], gold: ["#ffd27a", "#ff8a3d"], rose: ["#ff8fb0", "#ff5d6a"],
    violet: ["#c08cff", "#7f77dd"], cyan: ["#8fd4ff", "#378add"], mint: ["#7ee0b8", "#1d9e75"],
    lime: ["#c0dd97", "#639922"], silver: ["#ffffff", "#cbd5e1"],
  };
  const perkPair = (key) => PERKS[key] || null;
  const perkStyle = (key) => { const p = perkPair(key); return p ? ` style="--pk1:${p[0]};--pk2:${p[1]}"` : ""; };
  const perkName = (r, html) => (perkPair(r?.perk) ? `<span class="es-pk"${perkStyle(r.perk)}>${html}</span>` : `<span>${html}</span>`);
  // supporter-title-v1 (15 Dec 2026, user picked badge C + title A from previews/lb-board-designs/supporter-perks-2.html):
  // a supporter's picture gets a small cup dot on its corner, and their title (if any) sits on a line under the name.
  const CUP = '<svg viewBox="0 0 24 24" aria-hidden="true"><path fill="currentColor" d="M4 5h13v7a5 5 0 0 1-5 5H9a5 5 0 0 1-5-5V5Zm13 2h1.5a3 3 0 0 1 0 6H17v-2h1.5a1 1 0 0 0 0-2H17V7ZM3 19h15v2H3z"/></svg>';
  const supBadge = (r, inner) => (perkPair(r?.perk) ? `<span class="es-avw"${perkStyle(r.perk)}>${inner}<i class="es-sup-dot">${CUP}</i></span>` : inner);
  const nameBlock = (r, html) => (perkPair(r?.perk) && r?.title
    ? `<span class="es-who">${perkName(r, html)}<small class="es-ttl"${perkStyle(r.perk)}>${esc(r.title)}</small></span>` : perkName(r, html));
  // Grouped for the picker; the service keeps the same list (worker.mjs TITLES) and refuses anything else.
  const TITLE_GROUPS = [
    ["Aim style", ["Tracking main", "Flick main", "Target switcher", "Click timing", "Smooth tracker", "Reactive tracker"]],
    ["Setup", ["Low sens", "High sens", "Arm aimer", "Wrist aimer", "Fingertip grip", "Claw grip", "Palm grip"]],
    ["Grind", ["Benchmarker", "Routine grinder", "Warm-up only", "1w6ts main", "Pasu main"]],
    ["VALORANT", ["One tap", "Crosshair placement", "Counter-strafer", "Spray transfer", "Op main", "Sheriff main"]],
  ];
  // perk-advert-v1 (15 Dec 2026, user picked 2A + 3 from previews/lb-board-designs/perk-advert.html): non-supporters see
  // a strip where a supporter's picker sits, with a live sample of their own name; hovering a supporter's cup dot says
  // what it is. Thank-you perks for support, cosmetic only; worded as "support", never "buy perks".
  const KOFI = "https://ko-fi.com/openvaim";
  const KOFI_CUP = '<svg viewBox="0 0 24 24" aria-hidden="true"><path fill="currentColor" d="M3 6.5A1.5 1.5 0 0 1 4.5 5h12A1.5 1.5 0 0 1 18 6.5V7h.5a4 4 0 0 1 0 8H18v.5A3.5 3.5 0 0 1 14.5 19h-7A4.5 4.5 0 0 1 3 14.5Zm15 2.5v4h.5a2 2 0 0 0 0-4Z"/><path fill="#ff4655" d="M10.5 15.2 7.9 12.7a1.8 1.8 0 0 1 2.6-2.5 1.8 1.8 0 0 1 2.6 2.5Z"/></svg>';
  const teaserHtml = () => `<div class="es-lbtz"><div><span class="es-lbtz-l">Supporter perks</span><h4>Stand out on the boards</h4><p>A thank-you for supporting openVaim: coloured name, cup badge and a title, on every board.</p></div>
      <div class="es-lbtz-demo" style="--pk1:${PERKS.violet[0]};--pk2:${PERKS.violet[1]}"><span class="es-avw"><span class="es-av is-text is-sup">${initials(state.me?.name || "you")}</span><i class="es-sup-dot">${CUP}</i></span><span class="es-who"><span class="es-pk">${esc(state.me?.name || "yourname")}</span><small class="es-ttl">Tracking main</small></span>
        <span class="es-lbtz-sw">${["ember", "gold", "violet", "cyan", "mint"].map((k) => `<i style="--pk1:${PERKS[k][0]};--pk2:${PERKS[k][1]}"></i>`).join("")}</span></div>
      <a class="es-lbtz-go" href="${KOFI}" target="_blank" rel="noopener noreferrer">${KOFI_CUP}<span>Support on Ko-fi</span></a></div>`;
  let supTip = null, supTipHide = 0;
  function showSupTip(dot) {
    if (!supTip) {
      supTip = document.createElement("div");
      supTip.className = "es-sup-tip";
      supTip.addEventListener("mouseenter", () => clearTimeout(supTipHide));
      supTip.addEventListener("mouseleave", () => { supTipHide = setTimeout(() => supTip.remove(), 150); });
    }
    clearTimeout(supTipHide);
    const holder = dot.closest(".es-lba-row, .es-lb-pod, .vrk-line, .vrk-race li, .vrk-pillars > div");
    const name = holder?.querySelector(".es-pk")?.textContent?.replace(/\s*\(you\)\s*$/, "") || "This player";
    const colour = getComputedStyle(dot).getPropertyValue("--pk1").trim() || "#ff8a3d";
    supTip.innerHTML = `<b><span style="color:${colour}">${CUP}</span>Supporter</b>${esc(name)} supports openVaim on Ko-fi. Supporters get a coloured name, this badge and a title.<a href="${KOFI}" target="_blank" rel="noopener noreferrer">Buy me a Ko-fi ↗</a>`;
    document.body.appendChild(supTip);
    const r = dot.getBoundingClientRect();
    supTip.style.left = Math.max(8, Math.min(window.innerWidth - supTip.offsetWidth - 8, r.left - 14)) + "px";
    supTip.style.top = (r.bottom + 10) + "px";
  }
  function hideSupTip() { supTipHide = setTimeout(() => supTip?.remove(), 150); }
  const esc = (v) => String(v ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
  const pts = (v) => Math.round(v || 0).toLocaleString("en-US");
  const secs = (v) => (v == null ? "" : v < 60 ? v.toFixed(1) + " s" : Math.floor(v / 60) + ":" + String(Math.floor(v % 60)).padStart(2, "0"));
  const pct = (rank, players) => Math.max(1, Math.ceil((rank / Math.max(1, players)) * 100)) + "%";
  const mapName = (id) => (id ? String(id).replace(/^.*\//, "").replace(/[-_]/g, " ").replace(/\b\w/g, (c) => c.toUpperCase()) : "Target scene");
  // i18n-count-v1 (17 Dec 2026): each piece looked up whole ("by Thom", "1 min", "10 bots") so the line reads in the chosen language
  const T = (s) => (window.__aimLang && typeof window.__aimLang.t === "function" ? window.__aimLang.t(s) : s);
  const meta = (d) => [d.author ? T("by " + d.author) : "", d.duration ? T(d.duration < 60 ? d.duration + " s" : Math.round(d.duration / 60) + " min") : "", d.bots ? T(d.bots === 1 ? "1 bot" : d.bots + " bots") : ""].filter(Boolean).join(" · ");

  async function loadIndex() {
    state.loading = true; state.error = ""; render();
    // supporter-perks-v1: who is signed in, and whether they are a supporter (the service re-checks the Discord role).
    api.status?.().then((data) => { state.me = data?.user || null; if (state.view === "home") render(); }).catch(() => {});
    try { state.index = await api.boards(); tops.clear(); loadTops(); }
    catch { state.error = "The leaderboards could not be loaded."; }
    state.loading = false; render();
  }
  async function loadBoard() {
    const code = state.code;
    state.board = null; render();
    try {
      const data = await api.scores(code, { limit: 100 });
      if (state.code === code) { state.board = data; render(); }
    } catch { if (state.code === code) { state.board = { top: [], me: null, players: 0, failed: true }; render(); } }
  }
  function drillsWithBoards() {
    const idx = state.index || { drills: [], boards: {}, mine: {} };
    // ranked-v1: only drills the moderator put on the Leaderboards; a board opened from a drill panel still works.
    return idx.drills.filter((d) => d.ranked).map((d) => ({ ...d, b: idx.boards[d.code] || null, me: idx.mine[d.code] || null }));
  }

  // lb-alive-v1 (15 Dec 2026): home = big featured board with its podium + a card per ranked board (picture,
  // top 3, players, your rank). Top 3 come from each board's normal top-5 read (cached in main.js).
  const tops = new Map();
  async function loadTops() {
    const list = drillsWithBoards();
    await Promise.all(list.map(async (d) => { if (tops.has(d.code)) return; try { tops.set(d.code, await api.scores(d.code)); } catch { tops.set(d.code, null); } }));
    if (state.view === "home") render();
  }
  const pic = (d) => { try { return window.__aimWorkshopPicture?.(d) || ""; } catch { return ""; } };
  // player-avatar-v1 (15 Dec 2026, user): a row's Discord picture. The board sends a handle (r.av), never an
  // account ID; main.js fetches it through the service and keeps it on disk. No handle = initials, as before.
  const initials = (name) => esc(String(name || "?").replace(/[^\p{L}\p{N}]/gu, "").slice(0, 2).toUpperCase() || "?");
  const avatar = (r, cls = "") => {
    const pair = perkPair(r?.perk);
    const klass = "es-av " + cls + (pair ? " is-sup" : "");
    const style = pair ? ` style="--pk1:${pair[0]};--pk2:${pair[1]}"` : "";
    return r?.av
      ? `<img class="${klass}"${style} src="/api/local/workshop/player/${esc(r.av)}" alt="" loading="lazy" draggable="false">`
      : `<span class="${klass} is-text"${style}>${initials(r?.name)}</span>`;
  };
  // board-recent-v1 (15 Dec 2026, user): no weekly reset and no period tabs - one board per drill holding every
  // score of the last BOARD_DAYS days (the service drops older ones as they age out).
  const days = () => state.index?.days || 14;
  const window_ = () => "Last " + days() + " days";
  // lb-billboard-v1 (15 Dec 2026, user): the big panel is a billboard - it moves to the next ranked board every
  // ROTATE_MS, with dots to jump and a progress line. It stops while the pointer is on it, while the window is
  // hidden, and while the board list is being searched. The grid below never changes, so nothing jumps around.
  const ROTATE_MS = 7000;
  let slide = 0, rotateTimer = null, rotateHold = false;
  const byPlayers = (a, b) => (b.b?.players || 0) - (a.b?.players || 0) || a.name.localeCompare(b.name);
  // Featured board first, then the busiest ones.
  const slides = () => { const all = drillsWithBoards(); return [...all].sort((a, b) => (b.featured ? 1 : 0) - (a.featured ? 1 : 0) || byPlayers(a, b)); };
  function featureHtml() {
    const list = slides();
    if (!list.length) return "";
    if (slide >= list.length) slide = 0;
    const feat = list[slide], ft = tops.get(feat.code), fp = pic(feat);
    const dots = list.length > 1 ? `<div class="es-lbh-dots">${list.map((d, i) => `<button type="button" class="${i === slide ? "is-on" : ""}" data-slide="${i}" title="${esc(d.name)}"><span></span></button>`).join("")}</div>` : "";
    return `
      <section class="es-lbh is-new" style="${fp ? `--lbh-pic:url('${esc(fp)}')` : ""}">
        ${list.length > 1 ? `<span class="es-lbh-bar"${rotateHold ? ' data-hold="1"' : ""}></span>` : ""}
        <div class="es-lbh-text">
          <small>${feat.featured ? "Featured board" : slide === 0 ? "Most played board" : "Ranked board"}${list.length > 1 ? ` · ${slide + 1}/${list.length}` : ""}</small>
          <h3>${esc(feat.name)}</h3>
          <span>${esc(meta(feat))}</span>
          <div class="es-lbh-stats"><span><b>${feat.b?.players || 0}</b>players</span><span><b>${feat.b?.leader ? pts(feat.b.leader.score) : "—"}</b>top score</span><span><b>${feat.me?.rank ? "#" + feat.me.rank : "—"}</b>your rank</span><span><b>${days()}d</b>score window</span></div>
          <div class="es-lbh-btns"><button type="button" class="es-lbh-play" data-train="${esc(feat.code)}">▶ Play</button><button type="button" data-open="${esc(feat.code)}">View full board</button></div>
        </div>
        <div class="es-lbh-pod">${ft ? podiumHtml(ft.top || []) : `<p class="es-lb-note">Loading…</p>`}</div>
        ${dots}
      </section>`;
  }
  function paintFeature() {
    const host = page?.querySelector(".es-lbh");
    if (!host) return;
    const holder = document.createElement("div"), look = skin();
    holder.innerHTML = look ? look.feature(view) : featureHtml();
    const next = holder.firstElementChild;
    if (!next) return;
    if (look) next.classList.add("is-new");
    host.replaceWith(next);
    look?.mounted(next);
  }
  function stopRotate() { if (rotateTimer) { clearInterval(rotateTimer); rotateTimer = null; } }
  function startRotate() {
    stopRotate();
    rotateTimer = setInterval(() => {
      if (rotateHold || state.view !== "home" || document.hidden || !page?.isConnected) return;
      if (state.query.trim()) return; // searching: leave the panel alone
      const list = slides();
      if (list.length < 2) return;
      slide = (slide + 1) % list.length;
      paintFeature();
    }, ROTATE_MS);
  }
  const perksHtml = () => (state.me?.supporter ? `<div class="es-lbp"><span class="es-lbp-label">Your supporter colour</span>
        ${Object.keys(PERKS).map((k) => `<button type="button" class="es-lbp-sw${(state.me.perk || "ember") === k ? " is-on" : ""}" data-perk="${k}" title="${k}" style="--pk1:${PERKS[k][0]};--pk2:${PERKS[k][1]}"></button>`).join("")}
        <span class="es-lbp-demo">Your name looks like <b class="es-pk" style="--pk1:${(PERKS[state.me.perk] || PERKS.ember)[0]};--pk2:${(PERKS[state.me.perk] || PERKS.ember)[1]}">${esc(state.me.name || "you")}</b>${state.me.title ? `<small class="es-ttl" style="--pk1:${(PERKS[state.me.perk] || PERKS.ember)[0]}">${esc(state.me.title)}</small>` : ""}</span></div>
      <div class="es-lbt"><span class="es-lbp-label">Your title</span>
        <button type="button" class="es-lbt-t${state.me.title ? "" : " is-on"}" data-title="">None</button>
        ${TITLE_GROUPS.map(([group, list]) => `<span class="es-lbt-g">${esc(group)}</span>${list.filter((t) => !Array.isArray(state.me.titles) || state.me.titles.includes(t)).map((t) => `<button type="button" class="es-lbt-t${state.me.title === t ? " is-on" : ""}" data-title="${esc(t)}">${esc(t)}</button>`).join("")}`).join("")}
      </div>` : teaserHtml());
  function homeHtml() {
    if (!state.index) return `<p class="es-lb-note">${state.error ? esc(state.error) : "Loading…"}</p>`;
    const all = drillsWithBoards();
    if (!all.length) return `<p class="es-lb-note">No ranked drills yet. Open a drill\u2019s ⋯ menu and choose Add to Ranked.</p>`;
    const q = state.query.trim().toLowerCase();
    const shown = all.filter((d) => !q || d.name.toLowerCase().includes(q) || d.author.toLowerCase().includes(q)).sort(byPlayers);
    const mine = all.filter((d) => d.me?.rank).sort((a, b) => (a.me.rank / (a.b?.players || 1)) - (b.me.rank / (b.b?.players || 1)));
    const top3 = (t) => [0, 1, 2].map((i) => { const r = t?.top?.[i]; return `<span class="es-lbc-r is-r${i + 1}"><em>${i + 1}</em><b>${r ? avatar(r, "is-sm") + perkName(r, esc(r.name)) : "<span class=\"es-av is-text is-sm\">?</span><span>Open spot</span>"}</b><strong>${r ? pts(r.score) : "—"}</strong></span>`; }).join("");
    return `
      ${featureHtml()}
      ${mine.length ? `<div class="es-lbm"><span class="es-lbm-label">Your ranks</span>${mine.slice(0, 6).map((d) => `<button type="button" data-open="${esc(d.code)}"><b>#${d.me.rank}</b><span>${esc(d.name)}</span><small>top ${pct(d.me.rank, d.b?.players)}</small></button>`).join("")}</div>`
        : `<div class="es-lbm is-empty"><span class="es-lbm-label">Your ranks</span><span>Play any ranked board below while signed in with Discord to get your rank.</span></div>`}
      ${perksHtml()}
      ${all.length > 1 ? `<div class="es-lbg-head"><h3>Ranked boards</h3><label class="es-lb-search"><span>Search</span><input type="search" placeholder="Search drills or creators" value="${esc(state.query)}"></label></div>
      <div class="es-lbg">${shown.map((d) => { const p = pic(d), lead = tops.get(d.code)?.top?.[0]?.score ?? d.b?.leader?.score ?? null, count = d.b?.players || 0; return `<button type="button" class="es-lbc" data-open="${esc(d.code)}">
          <span class="es-lbc-pic${p ? "" : " is-blank"}" style="${p ? `background-image:url('${esc(p)}')` : ""}"><i><span>Ranked board</span><span>${count} ${count === 1 ? "player" : "players"}</span></i></span>
          <span class="es-lbc-name"><b>${esc(d.name)}</b><small>${esc(meta(d) || mapName(d.mapId))}</small></span>
          <span class="es-lbc-top">${top3(tops.get(d.code))}</span>
          <span class="es-lbc-foot"><span>${lead != null ? "Top score " + pts(lead) : "No scores yet"}</span><b class="${d.me?.rank ? "" : "is-dim"}">${d.me?.rank ? "Your rank #" + d.me.rank : "Your rank \u2014"}</b></span>
        </button>`; }).join("") || `<p class="es-lb-note">No drill matches.</p>`}</div>` : ""}`;
  }

  // workshop-boards-v1: top 3 as a podium (2 · 1 · 3), names big so supporter colors/badges show here first.
  function podiumHtml(top) {
    const spot = (r, n) => r ? `<div class="es-lb-pod is-p${n}${perkPair(r.perk) ? " is-sup" : ""}"${perkStyle(r.perk)}>${supBadge(r, `<span class="es-lb-ava">${r.av ? `<img src="/api/local/workshop/player/${esc(r.av)}" alt="" loading="lazy" draggable="false">` : esc(r.name.slice(0, 2).toUpperCase())}</span>`)}<b>${perkName(r, esc(r.name))}${r.mine ? " <i>(you)</i>" : ""}</b>${perkPair(r.perk) && r.title ? `<small class="es-ttl"${perkStyle(r.perk)}>${esc(r.title)}</small>` : ""}<strong>${pts(r.score)}</strong><span class="es-lb-step">#${n}</span></div>`
      : `<div class="es-lb-pod is-p${n} is-open"><span class="es-lb-ava">?</span><b>Open spot</b><strong>—</strong><span class="es-lb-step">#${n}</span></div>`;
    return `<div class="es-lb-podium">${spot(top[1], 2)}${spot(top[0], 1)}${spot(top[2], 3)}</div>`;
  }
  // lb-board-v4 (15 Dec 2026, design A): arena banner. The drill's picture is a tall header band with the title
  // over it and stats right-aligned; one thin bar holds your standing and Train this; the list
  // always fills the page, and an empty board shows ghost rows #1-#3 instead of a paragraph.
  const toolsHtml = (r) => `${r?.run && r.rank <= 10 ? `<button type="button" class="es-lba-watch" data-watch="${r.rank}" data-who="${esc(r.name)}" title="Watch this run from the player's view">▶ Watch</button>` : ""}${r?.uid && !r.mine ? `<button type="button" class="es-lba-watch es-lba-remove" data-remove="${esc(r.uid)}" data-who="${esc(r.name)}" title="Moderator: remove this player from every leaderboard">Remove</button><button type="button" class="es-lba-watch es-lba-remove" data-shadow="${esc(r.uid)}" data-who="${esc(r.name)}" title="Moderator: delete their scores and quietly drop new ones for 4 days">4 days</button>` : ""}`;
  function boardHtml() {
    const d = (state.index?.drills || []).find((x) => x.code === state.code) || { name: "Leaderboard", code: state.code };
    const data = state.board;
    const p = pic(d);
    const line = (r, cls, name) => `<div class="es-lba-row${cls}${perkPair(r?.perk) ? " is-sup" : ""}"${perkStyle(r?.perk)}><em>#${r.rank}</em><b>${supBadge(r, avatar(r))}${nameBlock(r, name)}${toolsHtml(r)}</b><strong>${pts(r.score)}</strong><span>${secs(r.seconds)}</span><span>${r.accuracy != null ? r.accuracy.toFixed(1) + "%" : "—"}</span></div>`;
    const thead = `<div class="es-lba-head"><span>Rank</span><span>Player</span><span>Score</span><span>Time</span><span>Acc</span></div>`;
    let rows = "", pin = "", note = "";
    if (!data) rows = `<p class="es-lb-note">Loading…</p>`;
    else if (data.failed) rows = `<p class="es-lb-note">This board could not be loaded.</p>`;
    else if (!data.top.length) {
      note = `<div class="es-lba-empty"><h4>Board is open</h4>
        <p>Nobody has set a score in the last ${days()} days. Finish one round and you take #1.</p>
        <button type="button" class="es-lb-train es-lba-play">▶ Play now</button></div>`;
      rows = thead + [1, 2, 3].map((n) => `<div class="es-lba-row is-ghost is-top${n}"><em>#${n}</em><b><span class="es-av is-text">?</span><span>Open spot</span></b><strong>—</strong><span>—</span><span>—</span></div>`).join("");
    } else {
      rows = thead + data.top.map((r) => line(r, (r.mine ? " is-me" : "") + (r.rank <= 3 ? " is-top" + r.rank : ""), esc(r.name) + (r.mine ? " <i>(you)</i>" : ""))).join("");
      if (data.me && !data.top.some((r) => r.mine)) pin = line(data.me, " is-me es-lba-pin", `You <i>· top ${pct(data.me.rank, data.players)}</i>`);
    }
    let standing = "";
    if (data && !data.failed && !data.top.length) standing = `<div class="es-lba-you is-empty"><span>A score stays on the board for ${days()} days — there are no resets.</span></div>`;
    else if (data && !data.failed) {
      const me = data.me, ahead = me && me.rank > 1 ? data.top[me.rank - 2] : null;
      standing = me ? `<div class="es-lba-you"><span>Your best <b>${pts(me.score)}</b></span><span>Top <b>${pct(me.rank, data.players)}</b></span>
          <span class="es-lba-goal">${me.rank === 1 ? "You're #1 — beat your own best." : ahead ? `+${pts(ahead.score - me.score + 1)} to pass <b>${esc(ahead.name)}</b>` : `+${pts((data.top[data.top.length - 1]?.score || 0) - me.score + 1)} to reach the top 100`}</span></div>`
        : `<div class="es-lba-you is-empty"><span>You're not on this board yet — finish a round to get ranked.</span></div>`;
    }
    const players = data && !data.failed ? data.players : 0;
    return `<div class="es-lb-board es-lba">
      <div class="es-lba-banner${p ? "" : " is-blank"}" style="${p ? `--lba-pic:url('${esc(p)}')` : ""}">
        <div class="es-lba-left">
          <button type="button" class="es-lb-back">← All ranked boards</button>
          <span class="es-lba-kick"><i>RANKED</i><small>${window_()} · ${players} ${players === 1 ? "player" : "players"}</small></span>
          <h3>${esc(d.name)}</h3>
          <span class="es-lba-by">${esc(meta(d))}</span>
        </div>
        <div class="es-lba-stats">
          <span><b>${data?.me?.rank ? "#" + data.me.rank : "—"}</b><small>Your rank</small></span>
          <span><b>${players}</b><small>Players</small></span>
          <span><b>${data?.top?.[0] ? pts(data.top[0].score) : "—"}</b><small>Top score</small></span>
        </div>
      </div>
      <div class="es-lba-bar">${standing}<button type="button" class="es-lb-train">▶ Train this</button></div>
      ${note}
      <div class="es-lb-scroll es-lba-list">${rows}</div>${pin}
      <small class="es-lb-rule">Scores from the last ${days()} days. Only rounds started from the Community Workshop count — pre-aim aids, a pause or changed settings keep a round off.</small>
    </div>`;
  }

  // ranked-look-v1: vc-ui/ranked.js draws the page (same data, same buttons) when the vc-ui look is on.
  const skin = () => (document.documentElement.hasAttribute("data-vc-native") && window.__vcRanked) || null;
  const view = { state, tops, esc, pts, pct, secs, days, avatar, supBadge, nameBlock, perksHtml, toolsHtml, slides, drills: drillsWithBoards, slide: () => { const n = slides().length; if (slide >= n) slide = 0; return slide; } };

  let lastIn = "", inTimer = 0, inT0 = 0;
  function render() {
    supTip?.remove(); // perk-advert-v1: a redraw can drop the dot under the pointer without a mouseout
    if (!page) return;
    const keepFocus = document.activeElement?.matches?.(".es-lb-search input");
    const caret = keepFocus ? document.activeElement.selectionStart : null;
    const scroller = page.querySelector(".es-lb-scroll");
    const scrollTop = scroller ? scroller.scrollTop : 0;
    const look = skin();
    page.classList.toggle("vrk", !!look);
    page.parentElement?.classList.toggle("has-vrk", !!look); // ranked.css reads it (was :has(> .vrk))
    if (look) { page.innerHTML = state.view === "home" ? look.home(view) : look.board(view); look.mounted(page); }
    else page.innerHTML = `<div class="es-lb-head"><h2>${state.view === "home" ? "Ranked" : "Ranked board"}</h2>
      <span class="es-lb-weeknote">${window_()} · no resets, scores drop off as they age out</span></div>
      <div class="es-lb-body">${state.view === "home" ? homeHtml() : boardHtml()}</div>`;
    // vc-ranked-in: the page comes in once per view (home, or one board) when its data lands; redraws while typing
    // in search or after a perk pick do not replay it. vc-ui/workshop.css animates .es-lb.vc-lb-in.
    const inKey = state.view === "home" ? (state.index ? "home" : "") : state.board ? "board:" + state.code : "";
    // A redraw during the entrance (status, top-3 reads) rebuilds the DOM: --lb-t shifts the new nodes' delays by the
    // time already played, so the entrance carries on instead of starting over.
    if (inKey && inKey !== lastIn) {
      lastIn = inKey; inT0 = performance.now();
      page.style.setProperty("--lb-t", "0ms");
      page.classList.remove("vc-lb-in"); void page.offsetWidth; page.classList.add("vc-lb-in");
      clearTimeout(inTimer); inTimer = setTimeout(() => page?.classList.remove("vc-lb-in"), 1600);
    } else if (page.classList.contains("vc-lb-in")) page.style.setProperty("--lb-t", -Math.round(performance.now() - inT0) + "ms");
    if (keepFocus) { const input = page.querySelector(".es-lb-search input"); if (input) { input.focus(); input.setSelectionRange(caret, caret); } }
    const next = page.querySelector(".es-lb-scroll");
    if (next && state.view === "home") next.scrollTop = scrollTop;
  }

  function onClick(e) {
    const t = e.target.closest("button, [data-open]");
    if (!t || !page?.contains(t)) return;
    if (t.dataset.sort) { state.sort = t.dataset.sort; for (const b of page.querySelectorAll("[data-sort]")) { b.classList.toggle("is-on", b === t); b.setAttribute("aria-pressed", String(b === t)); } paintRows(); return; }
    if ("browse" in t.dataset) { bar?.querySelector("[data-mode='browse']")?.click(); return; }
    if ("retry" in t.dataset) { if (state.view === "board") loadBoard(); else loadIndex(); return; }
    // supporter-title-v1: same pattern as the colour: shows at once, goes back if the service refuses it.
    if (t.dataset.title != null && t.classList.contains("es-lbt-t")) {
      const title = t.dataset.title || null;
      if (!state.me || (state.me.title || null) === title) return;
      const before = state.me.title || null;
      state.me = { ...state.me, title }; render();
      api.setTitle?.(title || "").catch(() => { state.me = { ...state.me, title: before }; render(); });
      return;
    }
    if (t.dataset.perk) {
      const perk = t.dataset.perk;
      if (!state.me || state.me.perk === perk) return;
      const before = state.me.perk;
      state.me = { ...state.me, perk }; render();
      // The pick shows at once; if the service refuses it (support ended), it goes back to what it was.
      api.setPerk?.(perk).catch(() => { state.me = { ...state.me, perk: before }; render(); });
      return;
    }
    if (t.dataset.slide) { slide = Number(t.dataset.slide); paintFeature(); startRotate(); return; }
    if (t.dataset.open) { state.view = "board"; state.code = t.dataset.open; loadBoard(); if (skin()) window.scrollTo?.(0, 0); return; }
    if (t.classList.contains("es-lb-back")) { state.view = "home"; render(); loadIndex(); return; }
    // run-replay-v1 (16 Dec 2026, user): watch a top-10 run in the native engine; it plays the recorded inputs and
    // says at the end whether they give the board score.
    // board-remove-v1 (18 Dec 2026, user): moderator only (the service sends uid to the moderator alone). Deletes the
    // player's scores on every board and refuses new ones; they can still play.
    if (t.dataset.remove) {
      if (!api.boardRemove) return;
      const who = t.dataset.who || "this player";
      if (!window.confirm(`Remove ${who} from all leaderboards?\n\nTheir scores on every board are deleted and they cannot post new ones. They can still play.`)) return;
      t.disabled = true; t.textContent = "Removing…";
      api.boardRemove(t.dataset.remove).then(() => loadBoard())
        .catch((error) => { t.disabled = false; t.textContent = "Failed"; t.title = String(error?.message || error); });
      return;
    }
    // board-shadow-v1 (18 Dec 2026, user): 4-day shadow ban. Scores deleted now; for 4 days their rounds look sent to
    // them but are not kept; then they count again.
    if (t.dataset.shadow) {
      if (!api.boardShadow) return;
      const who = t.dataset.who || "this player";
      if (!window.confirm(`Shadow ban ${who} for 4 days?\n\nTheir scores on every board are deleted now. For 4 days their new scores look sent to them but are not kept. After that they count again.`)) return;
      t.disabled = true; t.textContent = "Working…";
      api.boardShadow(t.dataset.shadow).then(() => loadBoard())
        .catch((error) => { t.disabled = false; t.textContent = "Failed"; t.title = String(error?.message || error); });
      return;
    }
    if (t.dataset.watch) {
      let native = false;
      try { native = localStorage.getItem("aim-3d-engine-v1") === "native" && !!window.__aimDesktop?.native; } catch {}
      if (!native) { t.textContent = "Needs native engine"; t.title = "Settings > Video > 3D engine: Native"; return; }
      if (!api.watchRun || !window.__aimPlayWorkshopDrill) return;
      const code = state.code, place = Number(t.dataset.watch);
      t.disabled = true; t.textContent = "Loading…";
      watchRun(code, place, t.dataset.who || "").then((go) => { if (!go) { t.disabled = false; t.textContent = "▶ Watch"; return; } close(); window.__aimPlayWorkshopDrill(code); })
        .catch((error) => { t.disabled = false; t.textContent = "Unavailable"; t.title = String(error?.message || error); });
      return;
    }
    if (t.dataset.train) { const code = t.dataset.train; close(); window.__aimOpenWorkshopDrill?.(code); return; }
    // lb-train-v1: leave Leaderboards first, or the drill opens in the hidden Browse view and nothing seems to happen.
    if (t.classList.contains("es-lb-train")) { const code = state.code; close(); window.__aimOpenWorkshopDrill?.(code); }
  }
  // run-look-v1 (22 Dec 2026): Watch shows the player's guns in the skins they had, names them on the Watch bar,
  // and asks before it downloads one that is not on this PC. Runs from before skins were saved name the gun only.
  async function watchRun(code, place, who) {
    const look = (await api.watchRun(code, place, who))?.look, find = window.__aimSkinFind;
    if (!look?.guns?.length || !find) { await api.watchRun(code, place, who, { skins: null, label: "" }); return true; }
    const skins = {}, names = [];
    const found = await Promise.all(look.guns.map((g) => find(g.weapon, g.skin)));
    if (look.recorded) {
      const missing = found.filter((f) => f.state === "offer");
      if (missing.length && !(await askSkins(missing, who))) return false;
      for (const f of found) if (f.state === "here") skins[f.gun] = f.id;
    }
    for (const f of found) names.push(look.recorded && f.state !== "here" ? f.name + " (not on your PC)" : f.name);
    const short = who.length > 18 ? who.slice(0, 17) + "…" : who;
    let label = [short, names[0]].filter(Boolean).join(" · ");
    for (const n of names.slice(1)) { if (label.length + n.length > 42) break; label += ", " + n; }
    await api.watchRun(code, place, who, { skins: look.recorded ? skins : null, label });
    return true;
  }
  // Resolves true to watch (with or without the download), false when closed.
  function askSkins(missing, who) {
    const size = (n) => (n >= 1e9 ? (n / 1e9).toFixed(1) + " GB" : Math.max(1, Math.round((n || 0) / 1e6)) + " MB");
    const total = size(missing.reduce((sum, f) => sum + (f.bytes || 0), 0)), many = missing.length > 1;
    const box = document.createElement("dialog");
    box.className = "es-runlook";
    box.setAttribute("aria-label", "Download the skin of this run");
    box.innerHTML = `<h3>${esc(who || "This player")} used ${many ? "skins" : "a skin"} you don't have</h3>
      <ul>${missing.map((f) => `<li>${f.art ? `<img src="${esc(f.art)}" alt="" draggable="false">` : ""}<b>${esc(f.name)}</b><span>${size(f.bytes)}</span></li>`).join("")}</ul>
      <progress max="100" value="0" hidden></progress><p role="status"></p>
      <div><button type="button" class="vc-cta" data-do="get"><span>Download and watch</span></button><button type="button" class="vc-btn" data-do="skip">Watch without ${many ? "them" : "it"}</button><button type="button" class="vc-btn" data-do="close">Cancel</button></div>`;
    const bar = box.querySelector("progress"), note = box.querySelector("p"), btn = (k) => box.querySelector(`[data-do="${k}"]`);
    note.textContent = many ? `${missing.length} skins, ${total} in total.` : "It stays in your Collection.";
    return new Promise((resolve) => {
      let now = null, over = false;
      const end = (go) => { if (over) return; over = true; now?.cancel(); box.remove(); resolve(go); };
      async function download() {
        btn("get").disabled = true; bar.hidden = false;
        for (const f of missing) {
          if (f.state === "here") continue;
          now = f; bar.value = 0; note.textContent = `Downloading ${f.name}…`;
          const r = await f.get((p) => { bar.value = p; note.textContent = `Downloading ${f.name}, ${p}%`; });
          now = null;
          if (over) return;
          if (!r.ok) { btn("get").disabled = false; bar.hidden = true; note.textContent = r.error || "Download cancelled."; btn("get").querySelector("span").textContent = "Try again"; return; }
          f.state = "here"; f.id = r.id;
        }
        end(true);
      }
      box.addEventListener("click", (e) => { const k = e.target.closest("button")?.dataset.do; if (k === "get") download(); else if (k) end(k === "skip"); });
      box.addEventListener("cancel", (e) => { e.preventDefault(); end(false); });
      box.addEventListener("keydown", (e) => e.stopPropagation());
      document.body.append(box);
      box.showModal();
    });
  }
  function onInput(e) { if (e.target.matches(".es-lb-search input")) { state.query = e.target.value; if (!paintRows()) render(); } }
  function paintRows() {
    const host = page?.querySelector(".vrk-rows"), look = skin();
    if (!host || !look) return false;
    host.innerHTML = look.rows(view); look.mounted(host);
    return true;
  }
  function onKey(e) { if ((e.key === "Enter" || e.key === " ") && e.target.matches?.(".vrk-row")) { e.preventDefault(); e.target.click(); } }
  // The billboard holds while the pointer is on it, so a card can be read or clicked without it moving on.
  // perk-advert-v1: the cup-dot tooltip (mouseover/mouseout bubble here from the whole page).
  function onDot(e) {
    const dot = e.target.closest?.(".es-sup-dot");
    if (!dot || dot.closest(".es-lbtz")) return;
    if (e.type === "mouseover") showSupTip(dot); else if (!dot.contains(e.relatedTarget)) hideSupTip();
  }
  function onOver(e) { onDot(e); const on = !!e.target.closest?.(".es-lbh"); if (on !== rotateHold) { rotateHold = on; page?.querySelector(".es-lbh-bar")?.toggleAttribute("data-hold", on); } }

  // workshop-boards-v1 (user, 15 Dec): no separate top-bar tab. Community Workshop gets "Browse drills | Leaderboards"
  // at the top of its page; Leaderboards replaces the page's content in place (section.pw.es-lb-on).
  let bar = null;
  function setMode(on, code) {
    const pw = document.querySelector("section.pw");
    if (!pw) return;
    pw.classList.toggle("es-lb-on", on);
    for (const b of bar?.querySelectorAll("button") || []) b.classList.toggle("is-on", (b.dataset.mode === "lb") === on);
    if (!on) { stopRotate(); supTip?.remove(); page?.remove(); page = null; lastIn = ""; return; }
    if (code) { state.view = "board"; state.code = code; }
    if (!page) {
      page = document.createElement("section");
      page.className = "es-lb es-lb-inline";
      page.setAttribute("aria-label", "Ranked");
      page.addEventListener("click", onClick);
      page.addEventListener("input", onInput);
      page.addEventListener("keydown", onKey);
      page.addEventListener("mouseover", onOver);
      page.addEventListener("mouseout", onOver);
    }
    if (page.previousElementSibling !== bar) bar.after(page);
    render();
    startRotate();
    loadIndex();
    if (state.view === "board") loadBoard();
  }
  function open(code) {
    const pw = document.querySelector("section.pw");
    if (!pw) { window.__aimOpenWorkshopDrill?.(code); return; }
    setMode(true, code);
    pw.scrollIntoView?.({ block: "start" });
  }
  function close() { setMode(false); }
  window.__aimOpenLeaderboard = open;

  function mountBar() {
    const pw = document.querySelector("section.pw");
    if (!pw) return;
    if (bar && bar.parentElement === pw && pw.firstElementChild === bar) return;
    if (!bar) {
      bar = document.createElement("nav");
      bar.className = "es-lb-switch";
      bar.setAttribute("aria-label", "Community Workshop views");
      bar.innerHTML = '<button type="button" data-mode="lb" class="is-on">Ranked</button><button type="button" data-mode="browse">Browse drills</button>';
      bar.addEventListener("click", (e) => { const b = e.target.closest("button"); if (b) { if (b.dataset.mode === "lb") state.view = "home"; setMode(b.dataset.mode === "lb"); } });
    }
    pw.prepend(bar);
    if (page && page.previousElementSibling !== bar) bar.after(page);
    // ranked-first-v1 (user, 15 Dec): opening Community Workshop lands on Ranked; Browse drills is the second tab.
    // drills-browser-v1: with the vc-ui Drills browser (vc-ui/workshop.js) the tab lands on the drills; Ranked is
    // one click away in its header. The old page keeps ranked-first.
    if (pw !== lastPw) { lastPw = pw; state.view = "home"; setMode(!document.documentElement.hasAttribute("data-vc-native") || !window.__vcDrills); }
  }
  let lastPw = null;
  function check() {
    mountBar();
    if (page && document.querySelector(".al-trainer-shell.al-session-active")) close();
  }
  let queued = false;
  window.__aimWatchPage?.(() => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; check(); }); }, { subtree: true, childList: true });
  check();
})();

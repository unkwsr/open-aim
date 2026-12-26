// workshop-layout-v1 (3 Dec 2026, user picked option C of previews/workshop-ui): the Community Workshop page as
// "featured + shelves". The big intro banner and the three how-to cards give way to a "Drill of the week" banner, a
// row of map chips, and the game's own shelves. Each card gets a facts line (time · weapon · bots), and a one-line
// "Made a drill?" strip with Open Creator sits under the shelves. The Enter code box becomes one search box (name,
// creator or code). A map chip or a search shows only the All creations grid, filtered; All maps brings the shelves back.
// The game's own nodes stay where they are; this file adds its pieces next to them and hides a few with CSS
// (workshop-layout.css). localStorage "es-workshop-layout" = "0" brings the old page back.
(() => {
  if (window.__aimWorkshopLayout) return;
  window.__aimWorkshopLayout = true;
  try { if (localStorage.getItem("es-workshop-layout") === "0") return; } catch {}
  document.documentElement.classList.add("es-wl");

  const T = (s) => (window.__aimLang && typeof window.__aimLang.t === "function" ? window.__aimLang.t(s) : s);
  const russian = window.__aimLang?.code === "ru";
  // i18n-count-v1 (17 Dec 2026): look up the whole "25 bots" line; every pack has "{} bots" / "{} min", few have the bare word
  const countText = (n, label) => T(`${n} ${label}`);
  const sourceText = node => window.__aimLang?.sourceText?.(node) ?? node?.textContent ?? "";
  const api = window.__aimDesktop?.workshop;
  const ITEMS = "/prod-api/api/v1/public/val/aimlab/pw/items";
  const MAPS = { ascent: "Ascent", bonsai: "Split", triad: "Haven", plummet: "Summit", jam: "Lotus", infinity: "Abyss", rook: "Corrode",
    duality: "Bind", juliett: "Sunset", pitt: "Pearl", port: "Icebox", canyon: "Fracture", range: "Range" };
  const WEAPONS = { vandal: "Vandal", phantom: "Phantom", sheriff: "Sheriff", operator: "Operator", ghost: "Ghost", guardian: "Guardian", warden: "Warden", bandit: "Bandit", /* warden-bandit-v1 */ marshal: "Marshal", classic: "Classic", spectre: "Spectre", outlaw: "Outlaw" };
  const playing = () => !!document.pointerLockElement || !!document.querySelector(".al-trainer-shell.al-session-active");
  const el = (tag, cls, text) => { const n = document.createElement(tag); if (cls) n.className = cls; if (text != null) n.textContent = text; return n; };

  // ---- Catalog: every published drill, read from the game's own local list (no extra workshop requests) ----
  let items = [], byPrefix = new Map(), loading = null;
  function load(force) {
    if (loading && !force) return loading;
    loading = (async () => {
      const all = [];
      for (let page = 1; page <= 20; page++) {
        const r = await fetch(`${ITEMS}?pageNum=${page}&pageSize=100&sort=WEEK_HOT`).then((x) => x.json()).catch(() => null);
        const list = r?.data?.list || [];
        all.push(...list);
        if (list.length < 100 || all.length >= (r?.data?.total || 0)) break;
      }
      items = all;
      byPrefix = new Map(all.map((i) => [String(i.code).slice(0, 6).toUpperCase(), i]));
      hero.code = ""; // paint the banner again
      sync();
      return all;
    })();
    return loading;
  }
  const mapName = (i) => (i.mapId ? MAPS[i.mapId] || i.mapId : T("Target scene"));
  const facts = (i) => {
    const f = i.facts || {}, out = [];
    if (f.duration) {
      const minutes = f.duration >= 60 && f.duration % 60 === 0;
      out.push(countText(minutes ? f.duration / 60 : f.duration, minutes ? "min" : "s"));
    }
    if (f.weapon) out.push(WEAPONS[f.weapon] || f.weapon[0].toUpperCase() + f.weapon.slice(1));
    if (f.bots) out.push(f.bots === 1 ? T("1 bot") : countText(f.bots, "bots"));
    else if (f.balls) out.push(countText(f.balls, "targets"));
    return out;
  };
  const picture = (i) => (i.coverCode ? `/prod-api/api/v1/public/val/aimlab/pw/covers/${i.coverCode}.jpg` : i.mapId && MAPS[i.mapId] ? `/aim-maps/${i.mapId}.cover.webp` : "");
  window.__aimWorkshopPicture = picture; // lb-alive-v1: Leaderboards cards use the same pictures

  // Open a drill's panel the way the game does (its router watches ?pw=<code>), as community-workshop.js openDrill.
  function openDrill(code) {
    const router = document.querySelector("#app")?.__vue_app__?.config?.globalProperties?.$router;
    if (!router) { location.assign("/aim?pw=" + encodeURIComponent(code)); return Promise.resolve(); }
    document.documentElement.classList.add("es-quiet-nav");
    return router.push({ path: "/aim", query: { ...(router.currentRoute?.value?.query || {}), pw: code } })
      .finally(() => setTimeout(() => document.documentElement.classList.remove("es-quiet-nav"), 1200));
  }
  window.__aimPlayWorkshopDrill = (code) => playDrill(code); // run-replay-v1: Watch starts the drill like Play
  async function playDrill(code) {
    await openDrill(code);
    for (let t = 0; t < 40; t++) { // the panel's own Start training button
      const go = [...document.querySelectorAll(".pw-drawer .pw-dr-foot button, .pw-drawer button")].find((b) => /start training/i.test(sourceText(b)) && b.offsetParent);
      if (go) { go.click(); return; }
      await new Promise((r) => setTimeout(r, 100));
    }
  }

  // ---- Drill of the week: most players in the last 7 days, then most likes ----
  const hero = { node: null, code: "" };
  function pickWeek() {
    return [...items].filter((i) => !i.official).sort((a, b) => (b.playersWeek - a.playersWeek) || (b.favorites - a.favorites))[0] || null;
  }
  function paintHero(stage) {
    if (!hero.node) {
      hero.node = el("section", "es-wl-hero");
      hero.node.setAttribute("aria-label", T("Drill of the week"));
    }
    if (hero.node.parentElement !== stage) stage.append(hero.node);
    const i = pickWeek();
    if (!i) { hero.node.hidden = true; return; }
    hero.node.hidden = false;
    if (hero.code === i.code) return;
    hero.code = i.code;
    const pic = el("div", "es-wl-pic");
    const src = picture(i);
    if (src) pic.style.backgroundImage = `url("${src}")`; else pic.classList.add("is-blank");
    pic.append(el("span", "es-wl-tag", T("Drill of the week")));
    pic.onclick = () => openDrill(i.code);
    const txt = el("div", "es-wl-txt");
    const eyebrow = el("span", "es-wl-eyebrow", `${mapName(i)} · ${T("by")} ${i.authorName || T("Creator")}`);
    if (i.coach) eyebrow.append(goldCheck());
    txt.append(eyebrow);
    const h = el("h2", "", i.title);
    h.title = i.title;
    txt.append(h);
    if (i.description) { const p = el("p", "es-wl-desc", i.description); p.title = i.description; txt.append(p); }
    const fl = el("div", "es-wl-facts");
    for (const f of facts(i)) fl.append(el("span", "", f));
    if (i.playersWeek) fl.append(el("span", "", countText(i.playersWeek, i.playersWeek === 1 ? "player this week" : "players this week")));
    txt.append(fl);
    const acts = el("div", "es-wl-acts");
    const play = el("button", "es-wl-btn is-red", T("Play"));
    play.type = "button";
    play.onclick = () => playDrill(i.code);
    const more = el("button", "es-wl-btn", T("Details"));
    more.type = "button";
    more.onclick = () => openDrill(i.code);
    acts.append(play);
    if (api?.download) {
      const dl = el("button", "es-wl-btn", T("Download"));
      dl.type = "button";
      const paint = (list) => { const on = list.includes(i.code); dl.textContent = T(on ? "Downloaded" : "Download"); dl.classList.toggle("is-on", on); };
      api.downloads().then(paint).catch(() => {});
      dl.onclick = async () => {
        const on = !dl.classList.contains("is-on");
        dl.disabled = true;
        try { await api.download(i.code, on); window.dispatchEvent(new CustomEvent("aim-downloads-changed")); } catch {}
        dl.disabled = false;
        api.downloads().then(paint).catch(() => {});
      };
      acts.append(dl);
    }
    acts.append(more);
    if (i.favorites) acts.append(el("span", "es-wl-likes", String(i.favorites)));
    txt.append(acts);
    hero.node.replaceChildren(pic, txt, heroBoard(i.code));
  }

  // hero-board-v1: the banner's right side = top 3 of the drill's leaderboard and your own best (same data as the
  // drill panel's Leaderboard: api.scores -> { top, me, players }).
  const pts = (v) => Math.round(v).toLocaleString("en-US");
  function heroBoard(code) {
    const box = el("aside", "es-wl-board");
    const head = el("header");
    head.append(el("b", "", T("Leaderboard")), el("span", "es-wl-bcount", ""));
    const list = el("ol");
    const foot = el("p", "es-wl-bme", T("Loading…"));
    box.append(head, list, foot);
    if (!api?.scores) { box.hidden = true; return box; }
    Promise.all([api.scores(code), api.status ? api.status().catch(() => null) : null]).then(([data, status]) => {
      if (hero.code !== code) return;
      const signed = !!status?.user;
      box.querySelector(".es-wl-bcount").textContent = data.players ? (data.players === 1 ? T("1 player") : countText(data.players, "players")) : "";
      const top = (data.top || []).slice(0, 3);
      for (let n = 0; n < 3; n++) {
        const r = top[n];
        const li = el("li", "es-wl-brow is-top" + (n + 1) + (r ? (r.mine ? " is-me" : "") : " is-open"));
        li.append(el("em", "", "#" + (n + 1)), el("span", "", r ? r.name : T("Open spot")), el("strong", "", r ? pts(r.score) : "—"));
        if (r) li.title = r.name;
        list.append(li);
      }
      foot.replaceChildren();
      if (data.me) {
        foot.append(el("span", "", T("Your best")), el("b", "", `#${data.me.rank} · ${pts(data.me.score)}`));
        if (data.me.rank > 1 && top[0]) foot.append(el("small", "", `${T("To take #1")}: +${pts(Math.max(1, top[0].score - data.me.score + 1))}`));
      } else foot.textContent = !signed ? T("Sign in with Discord to get on the board.") : top.length ? T("Finish a round to get on the board.") : T("No scores yet. Be the first.");
    }).catch(() => { if (hero.code === code) foot.textContent = T("The leaderboard could not be loaded."); });
    return box;
  }

  // ---- Map chips: All maps shows the shelves; a map shows the All creations grid for that map ----
  const chips = { node: null, sig: "" };
  const mapSelect = () => document.querySelector(".pw-all .pw-filters select:not(.es-sort-native)");
  function paintChips(stage) {
    if (!chips.node) chips.node = el("div", "es-wl-maps");
    if (chips.node.parentElement !== stage) stage.append(chips.node);
    const sel = mapSelect();
    const counts = {};
    for (const i of items) if (i.mapId) counts[i.mapId] = (counts[i.mapId] || 0) + 1;
    const now = sel?.value || "";
    const ids = Object.keys(MAPS).filter((id) => counts[id]);
    const sig = now + "|" + ids.map((id) => id + counts[id]).join(",") + "|" + items.length;
    if (sig === chips.sig) return;
    chips.sig = sig;
    const chip = (id, label, n) => {
      const b = el("button", "es-wl-chip" + (now === id ? " is-on" : ""), label);
      b.type = "button";
      if (n) b.append(el("em", "", String(n)));
      b.onclick = () => pickMap(id);
      return b;
    };
    chips.node.replaceChildren(chip("", T("All maps"), items.length), ...ids.map((id) => chip(id, T(MAPS[id]), counts[id])));
  }
  function pickMap(id) {
    const sel = mapSelect();
    if (sel && sel.value !== id) { sel.value = id; sel.dispatchEvent(new Event("change", { bubbles: true })); }
    chips.sig = "";
    sync();
    if (id || searching()) document.querySelector(".pw-all")?.scrollIntoView({ block: "start" });
  }

  // ---- One search box (the Enter code box): name, creator or code. Text filters the All creations grid; a code
  // with Enter opens that drill, as before. ----
  const findInput = () => document.querySelector(".pw-all .pw-find input");
  const searching = () => !!findInput()?.value.trim();
  function wireSearch() {
    const form = document.querySelector(".pw-head .es-code-box");
    if (!form || form.dataset.wl) return;
    form.dataset.wl = "1";
    const input = form.querySelector("input");
    input.placeholder = T("Search name, creator or code");
    input.maxLength = 60;
    input.setAttribute("aria-label", T("Search drills"));
    input.addEventListener("input", () => {
      const f = findInput();
      if (f) { f.value = input.value; f.dispatchEvent(new Event("input", { bubbles: true })); }
      sync();
    });
    input.addEventListener("keydown", (e) => { if (e.key === "Escape" && input.value) { input.value = ""; input.dispatchEvent(new Event("input")); } });
    // Only a code (4+ letters 0-9 / A-F, maybe "NO.") goes to the code box's own Open; other text just filters.
    form.addEventListener("submit", (e) => {
      if (/^\s*(no\.?)?\s*[0-9a-f]{4,16}\s*$/i.test(input.value)) return;
      e.preventDefault();
      e.stopImmediatePropagation();
      if (searching()) document.querySelector(".pw-all")?.scrollIntoView({ block: "start" });
    }, true);
  }

  // ---- Facts line on every card (shelves and grid), from the catalog by the card's "NO.XXXXXX" ----
  function paintCards() {
    for (const card of document.querySelectorAll(".pw .pw-card")) {
      const no = /NO\.([0-9A-F]{6})/.exec(card.querySelector(".pw-card-no")?.textContent || "")?.[1];
      const i = no && byPrefix.get(no);
      const kd = card.querySelector(".pw-card-kd");
      // card-poster-v1: the map name as a small tag on the picture (the info line it came from is hidden)
      const mapText = kd?.firstChild?.textContent?.trim() || "";
      let tag = card.querySelector(":scope > .es-wl-map");
      if (mapText) {
        if (!tag) { tag = el("span", "es-wl-map"); card.querySelector(":scope > .pw-card-cv")?.after(tag); }
        if (tag && tag.textContent !== mapText) tag.textContent = mapText;
      } else tag?.remove();
      // ranked-strip-v1 (15 Dec 2026, user): gold band along the bottom of the picture for drills on the Leaderboards
      let rk = card.querySelector(":scope > .es-wl-ranked");
      if (i?.ranked && !rk) { rk = el("span", "es-wl-ranked", T("Ranked board")); card.querySelector(":scope > .pw-card-cv")?.after(rk); }
      else if (!i?.ranked) rk?.remove();
      if (!i || !kd) continue;
      // coach-v1: gold check after a verified coach's name
      const mk = card.querySelector(".pw-card-mk");
      if (mk && !!i.coach !== !!mk.querySelector(".es-wl-check")) { if (i.coach) mk.append(goldCheck()); else mk.querySelector(".es-wl-check").remove(); }
      const text = facts(i).join(" · ");
      let f = card.querySelector(".es-wl-cf");
      if (!text) { f?.remove(); continue; }
      if (!f) { f = el("div", "es-wl-cf"); kd.after(f); }
      if (f.textContent !== text) f.textContent = text;
    }
  }

  // ---- coach-v1 (3 Dec 2026): verified coaches. The moderator marks a creator as coach (Review uploads > Published >
  // Mark coach); their drills carry item.coach. They get a gold check by the name and a plain "Coach picks" shelf
  // above the other shelves (one per coach), with "Add all to playlists". ----
  const CHECK_SVG = '<svg viewBox="0 0 16 16" width="13" height="13" aria-hidden="true"><circle cx="8" cy="8" r="8" fill="#f5b941"/>' +
    '<path d="M4.6 8.2l2.2 2.2 4.6-4.8" fill="none" stroke="#14110a" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"/></svg>';
  function goldCheck() {
    const s = el("span", "es-wl-check");
    s.innerHTML = CHECK_SVG;
    s.title = T("Verified coach");
    s.setAttribute("aria-label", T("Verified coach"));
    return s;
  }
  const coachLists = () => {
    const groups = new Map();
    for (const i of items) if (i.coach) {
      const name = i.authorName || T("Coach");
      if (!groups.has(name)) groups.set(name, []);
      groups.get(name).push(i);
    }
    for (const list of groups.values()) list.sort((a, b) => (b.playersWeek - a.playersWeek) || (b.favorites - a.favorites));
    return groups;
  };
  // A coach card is a copy of one of the game's own cards (same look and size), filled with this drill.
  function coachCard(i) {
    const model = document.querySelector(".pw .pw-shelves .pw-card:has(.es-card-likes)") || document.querySelector(".pw .pw-shelves .pw-card");
    if (!model) return null;
    const card = model.cloneNode(true);
    card.removeAttribute("style");
    card.removeAttribute("data-w3d");
    card.classList.add("es-wl-ccard");
    card.querySelectorAll(".pw-card-badge, .pw-card-heart, .es-wl-check, .es-wl-cf").forEach((n) => n.remove());
    const no = String(i.code).slice(0, 6).toUpperCase();
    const same = [...document.querySelectorAll(".pw .pw-card:not(.es-wl-ccard)")].find((c) => c.querySelector(".pw-card-no")?.textContent.includes(no));
    const img = card.querySelector(".pw-cover-img");
    if (img) img.src = same?.querySelector(".pw-cover-img")?.src || picture(i);
    const set = (sel, text) => { const n = card.querySelector(sel); if (n) n.textContent = text; };
    set(".pw-card-no", "NO." + no);
    set("h4", i.title);
    set(".pw-card-mk", i.authorName || "");
    const kd = card.querySelector(".pw-card-kd");
    if (kd) kd.replaceChildren(document.createTextNode(mapName(i) + " "));
    card.querySelector(".es-wl-map")?.remove();
    const likes = card.querySelector(".es-card-likes");
    if (likes) { likes.dataset.code = i.code; likes.title = `${i.favorites || 0} ${T("likes")}`; const b = likes.querySelector("b"); if (b) b.textContent = String(i.favorites || 0); }
    card.setAttribute("aria-label", `${i.title}, ${T("by")} ${i.authorName || ""}`);
    card.onclick = (e) => { if (!e.target.closest(".es-card-likes")) openDrill(i.code); };
    card.onkeydown = (e) => { if (e.key === "Enter") openDrill(i.code); };
    const play = card.querySelector(".pw-card-play");
    if (play) play.onclick = (e) => { e.stopPropagation(); playDrill(i.code); };
    return card;
  }
  async function addAll(name, list, btn) {
    btn.disabled = true;
    btn.textContent = T("Adding…");
    try {
      if (api?.download) for (const i of list) await api.download(i.code, true); // playlists play drills that are in My scenarios
      window.dispatchEvent(new CustomEvent("aim-downloads-changed"));
      const KEY = "es-playlists-v1", title = `${name} ${T("picks")}`.slice(0, 40);
      let all = [];
      try { all = JSON.parse(localStorage.getItem(KEY)) || []; } catch {}
      const items = list.map((i) => ({ code: i.code, rounds: 1 }));
      const old = all.find((p) => p.name === title);
      if (old) old.items = items;
      else all.push({ id: Math.random().toString(36).slice(2, 10), name: title, items, opts: { auto: true }, made: Date.now() });
      localStorage.setItem(KEY, JSON.stringify(all));
      btn.textContent = T("In your playlists ✓");
    } catch {
      btn.textContent = T("Could not add. Try again");
    }
    btn.disabled = false;
  }
  const coach = { node: null, sig: "" };
  function paintCoach(stage) {
    const groups = coachLists();
    if (!groups.size) { coach.node?.remove(); coach.sig = ""; return; }
    if (!coach.node) coach.node = el("div", "es-wl-coaches");
    if (coach.node.parentElement !== stage) stage.append(coach.node);
    const sig = [...groups].map(([n, l]) => n + ":" + l.map((i) => i.code + i.favorites + i.title).join(",")).join("|");
    if (sig === coach.sig || !document.querySelector(".pw .pw-shelves .pw-card")) return;
    coach.sig = sig;
    const shelves = [];
    for (const [name, list] of groups) {
      const box = el("section", "es-wl-coach");
      const head = el("header", "es-wl-coach-head");
      const by = el("span", "es-wl-coach-by", `${T("by")} `);
      by.append(el("b", "", name), goldCheck());
      head.append(el("h3", "", T("Coach picks")), by);
      if (list.length > 7) {
        const all = el("button", "es-wl-coach-more", russian ? T(`See all (${list.length})`) : `${T("See all")} (${list.length})`);
        all.type = "button";
        all.onclick = () => { const input = document.querySelector(".pw-head .es-code-box input"); if (input) { input.value = name; input.dispatchEvent(new Event("input", { bubbles: true })); } };
        head.append(all);
      }
      const add = el("button", "es-wl-coach-add", T("+ Add all to playlists"));
      add.type = "button";
      add.onclick = () => addAll(name, list, add);
      head.append(add);
      const track = el("div", "es-wl-coach-track");
      for (const i of list) { const c = coachCard(i); if (c) track.append(c); }
      box.append(head, track);
      shelves.push(box);
    }
    coach.node.replaceChildren(...shelves);
    paintCards();
  }

  // ---- "Made a drill?" strip under the shelves ----
  let strip = null;
  function paintStrip(pw) {
    if (!strip) {
      strip = el("div", "es-wl-make");
      strip.append(el("b", "", T("Made a drill?")),
        el("span", "", T("Build it in the Creator and publish it with a name, description and picture. It goes live after a quick review.")));
      const go = el("button", "es-wl-btn is-red", T("+ Open Creator"));
      go.type = "button";
      go.onclick = () => location.assign("/studio/");
      strip.append(go);
    }
    const all = pw.querySelector(":scope > .pw-all");
    if (all && strip.nextElementSibling !== all) pw.insertBefore(strip, all);
  }

  function sync() {
    if (playing()) return;
    // vc-ui: vc-ui/workshop.js draws the whole browse page; only the helpers above stay in use.
    if (window.__vcWorkshop && document.querySelector("section.pw.vcw-on")) return;
    const pw = document.querySelector("section.pw");
    if (!pw) return;
    const stage = pw.querySelector(":scope > .pw-stage");
    if (!stage) return;
    wireSearch();
    if (items.length) { paintHero(stage); paintChips(stage); paintCoach(stage); paintCards(); }
    paintStrip(pw);
    // Browsing one map or searching: the shelves and the banner step aside for the filtered grid.
    const narrowed = !!mapSelect()?.value || searching();
    pw.classList.toggle("es-wl-narrow", narrowed);
  }

  let queued = false;
  const schedule = () => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; sync(); }); };
  const start = () => {
    window.__aimWatchPage?.(() => { if (!playing()) schedule(); }, { childList: true, subtree: true });
    if (!document.documentElement.hasAttribute("data-vc-native")) load(); // vc-ui: vc-ui/workshop.js loads the catalog
    document.addEventListener("click", (e) => { if (e.target.closest?.(".es-refresh")) setTimeout(() => load(true), 900); }, true);
  };
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", start); else start();
})();

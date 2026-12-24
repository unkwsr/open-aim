// Buddy Collection (unkwsr/open-aim PR 50, rank buddies only): the "Buddies" tab inside Collection
// (collection.js calls window.__aimBuddyPanel). Pick a gun, then a buddy, with a live 3D preview of
// that gun (current skin) + buddy. Equip writes localStorage "es-gun-buddy-<weapon>", read by the
// web 3D (site/aim-viewmodel/gun-buddy.mjs) and passed to the native engine with the round settings.
// buddies-in-collection-v1 (16 Dec 2026): was a separate top-bar tab in the PR.
(() => {
  if (window.__aimBuddyCollection) return;
  window.__aimBuddyCollection = true;

  // Only the guns that have a Collection tab (skins or the main skinless guns); melee has no buddy.
  const WEAPONS = [
    { id: "ghost", label: "Ghost" },
    { id: "sheriff", label: "Sheriff" },
    { id: "vandal", label: "Vandal" },
    { id: "phantom", label: "Phantom" },
    { id: "guardian", label: "Guardian" },
    { id: "operator", label: "Operator" },
  ];

  // Weapon -> current skin (global + localStorage key), mirroring local-customization.js.
  const SKIN = {
    vandal: ["__aimVandalSkin", "es-vandal-skin"],
    phantom: ["__aimPhantomSkin", "es-phantom-skin"],
    ghost: ["__aimGhostSkin", "es-ghost-skin"],
    sheriff: ["__aimSheriffSkin", "es-sheriff-skin"],
    guardian: ["__aimGuardianSkin", "es-guardian-skin"],
    operator: ["__aimOperatorSkin", "es-operator-skin"],
    classic: ["__aimClassicSkin", "es-classic-skin"],
  };
  const skinIdOf = weapon => {
    const g = SKIN[weapon];
    if (!g) return null;
    try { return (g[0] && window[g[0]]) || localStorage.getItem(g[1]) || "default"; }
    catch { return "default"; }
  };
  const skinStem = (weapon, skinId) => (skinId && skinId !== "default") ? skinId : (weapon === "vandal" ? "default-vandal" : weapon);

  const NONE = { id: "none", name: "None" };
  let buddies = [NONE];
  let catalogReady = null;
  function loadCatalog() {
    if (!catalogReady) catalogReady = fetch("/aim-viewmodel/gun-buddies.json")
      .then(r => (r.ok ? r.json() : [])).catch(() => [])
      .then(list => { buddies = [NONE, ...(Array.isArray(list) ? list : []).filter(b => b && b.id && b.id !== "none")]; });
    return catalogReady;
  }

  // buddy-seasons-v1 (16 Dec 2026, user): buddies are earned on the ranked Leaderboards. At the end of each season
  // (7 days) the top 10 of every ranked board with 30+ players earn Immortal and #1 also Radiant; the service
  // decides and /v1/me lists them. The list is kept in "es-buddy-unlocks" for offline play, gun-buddy.mjs and the
  // native engine (host_settings.cpp), which all use the same rule as effectiveBuddy below.
  const UNLOCKS_KEY = "es-buddy-unlocks";
  const GOAL = { immortal: "Finish a season in the top 10 of a ranked board", radiant: "Finish a season #1 on a ranked board" };
  // buddy-test-unlock-all (16 Dec 2026, user test): every buddy unlocked so the buddy holder can be tried.
  // Set to false (or remove) before a release.
  const TEST_UNLOCK_ALL = false;
  const ALL_BUDDIES = ["radiant", "immortal"];
  if (TEST_UNLOCK_ALL) { try { localStorage.setItem(UNLOCKS_KEY, JSON.stringify(ALL_BUDDIES)); } catch {} }
  const unlocked = () => { try { const v = JSON.parse(localStorage.getItem(UNLOCKS_KEY) || "[]"); return Array.isArray(v) ? v : []; } catch { return []; } };
  // midnight-variants: swatches like the gun skins. The saved buddy id carries the variation.
  const VARIANTS = [
    { id: "midnight", label: "Misumiiin's", swatch: "#c3cbd9" },
    { id: "midnight-original", label: "Original", swatch: "#2f6bd8" },
    { id: "midnight-red", label: "Red", swatch: "#d93445" },
    { id: "midnight-purple", label: "Purple", swatch: "#9a55ea" },
    { id: "midnight-purple-aura", label: "Purple Aura", swatch: "#4c2882" },
  ];
  const familyOf = id => VARIANTS.some(v => v.id === id) ? "midnight" : id;
  const lastVariant = () => { try { const v = localStorage.getItem("es-midnight-variant"); return familyOf(v) === "midnight" ? v : "midnight"; } catch { return "midnight"; } };
  // Sinistre Regular by Collletttivo (SIL OFL 1.1; see /fonts/Sinistre-OFL-LICENSE.txt).
  try { document.fonts.add(new FontFace("MidnightSinistre", 'url("/fonts/Sinistre-Regular.woff2")', { weight: "400" })); } catch {}
  const ensureMidnightStyle = () => {
    if (document.getElementById("midnight-jade-credit-style")) return;
    const style = document.createElement("style");
    style.id = "midnight-jade-credit-style";
    style.textContent = `
      .mj-silver {
        font-family: MidnightSinistre, Georgia, serif;
        font-weight: 400;
        display: inline-block;
        background: linear-gradient(180deg, #ffffff 0%, #eef3fb 26%, #b6c2d4 52%, #f4f8ff 72%, #cfd9e8 100%);
        -webkit-background-clip: text;
        background-clip: text;
        color: transparent;
        filter: drop-shadow(0 0 2px rgba(255,255,255,.8)) drop-shadow(0 0 6px rgba(215,228,255,.55)) drop-shadow(0 0 12px rgba(180,205,255,.35));
      }
      .mj-title { text-transform: none; font-size: 1.15em; line-height: 1.15; letter-spacing: 0.04em; padding: .06em .12em; }
      .mj-author { font-size: 1.65em; line-height: 1.05; letter-spacing: 0.04em; padding: .04em .1em; }
      .mj-author-link { position: relative; display: inline-block; text-decoration: none; cursor: pointer; vertical-align: -0.06em; margin-left: .08em; outline: none; transition: filter .16s ease; }
      .mj-author-link::after {
        content: "?"; position: absolute; top: -5px; right: -12px; width: 15px; height: 15px;
        display: inline-flex; align-items: center; justify-content: center; box-sizing: border-box;
        font-family: system-ui, -apple-system, sans-serif; font-size: 10px; font-weight: 700; line-height: 1;
        color: #eef3fb; background: rgba(20,26,38,.92); border: 1px solid rgba(220,232,255,.65);
        border-radius: 50%; box-shadow: 0 0 8px rgba(200,220,255,.55); opacity: 0;
        transform: translate(-2px, 3px) scale(.78); transition: opacity .16s ease, transform .16s ease; pointer-events: none;
      }
      .mj-author-link:hover::after, .mj-author-link:focus-visible::after { opacity: 1; transform: translate(0, 0) scale(1); }
      .mj-author-link:hover { filter: brightness(1.14) drop-shadow(0 0 5px rgba(215,230,255,.5)); }
    `;
    (document.head || document.documentElement).appendChild(style);
  };
  const escHtml = s => String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
  const FREE_BUDDIES = new Set(VARIANTS.map(v => v.id));
  const isUnlocked = id => id === "none" || FREE_BUDDIES.has(id) || unlocked().includes(id);
  let status = null, statusAt = 0;
  function refreshStatus(rerender) {
    const api = window.__aimDesktop?.workshop;
    if (!api?.status || Date.now() - statusAt < 30000) return;
    statusAt = Date.now();
    api.status().then(data => {
      const user = data?.user || null;
      status = { signedIn: !!user, offline: !!data?.offline, season: user?.season || null, earned: Array.isArray(user?.buddies) ? user.buddies : null };
      // Offline answers carry no list; keep the last one the service sent.
      if (status.earned && !TEST_UNLOCK_ALL) { try { localStorage.setItem(UNLOCKS_KEY, JSON.stringify([...new Set(status.earned.map(b => b.id))])); } catch {} }
      rerender?.();
    }).catch(() => {});
  }
  // buddy-auto-unlock-v1 (19 Dec 2026, user): earned buddies arrive by themselves. Before, the list was only read when
  // the player opened Collection > Buddies. Now also at start and, with the game left open, once an hour.
  setTimeout(refreshStatus, 8000);
  setInterval(refreshStatus, 3600000);
  // Saved pick if it is still earned; "none" stays none; nothing picked yet = the best earned buddy.
  const buddyOf = weapon => {
    let saved = null;
    try { saved = localStorage.getItem("es-gun-buddy-" + weapon); } catch {}
    if (saved === "none") return "none";
    if (saved && isUnlocked(saved)) return saved;
    const have = unlocked();
    return have.includes("radiant") ? "radiant" : have.includes("immortal") ? "immortal" : "none";
  };
  function equip(weapon, id) {
    if (!isUnlocked(id)) return;
    try { localStorage.setItem("es-gun-buddy-" + weapon, id); } catch {}
    dispatchEvent(new CustomEvent("aim-buddy-change", { detail: { weapon, buddy: id } }));
    updatePreview();
  }

  let page = null;
  let preview = null;
  const state = { weapon: "vandal" };

  function updatePreview() {
    if (!preview) return;
    const w = state.weapon;
    preview.set(skinStem(w, skinIdOf(w)), buddyOf(w));
  }
  function ensurePreview() {
    if (preview || !page) return;
    const host = page;
    import("/aim-viewmodel/buddy-preview.mjs").then(m => {
      const canvas = host.isConnected && host === page ? host.querySelector(".es-buddy-canvas") : null;
      if (!canvas || preview) return;
      preview = m.mountPreview(canvas);
      updatePreview();
    }).catch(e => console.warn("buddy preview module unavailable", e));
  }
  function dispose() {
    preview?.dispose(); preview = null;
    if (page) delete page.dataset.view;
    page = null;
  }

  // Draws the Buddies view into Collection's <section>. `tabs` is Collection's own tab row; the
  // stage (3D canvas) is built once and kept, so switching gun or buddy does not reload it.
  function render(host, { tabs = "", kicker = "Collection", back = "" } = {}) {
    if (page && page !== host) dispose();
    page = host;
    if (host.dataset.view !== "buddies") {
      preview?.dispose(); preview = null;
      host.dataset.view = "buddies";
      host.innerHTML = `${back}<div class="es-col-head"></div>
        <div class="es-col-stage"><canvas class="es-buddy-canvas" aria-label="Preview" style="display:block;width:100%;height:100%;"></canvas></div>
        <div class="es-col-info"></div>
        <div class="es-col-strip"></div>`;
    }
    const w = WEAPONS.find(x => x.id === state.weapon) || WEAPONS[0];
    const on = buddyOf(w.id);
    const cur = buddies.find(b => b.id === familyOf(on)) || NONE;
    const tile = b => {
      const sel = b.id === familyOf(on), locked = !isUnlocked(b.id);
      const img = b.id === "none" ? "" : `<img alt="" draggable="false" loading="lazy" decoding="async" src="/aim-viewmodel/gun-buddy-${b.id}-icon.png" onerror="this.remove()">`;
      return `<button type="button" role="radio" aria-checked="${sel}" class="es-col-tile es-buddy-tile${sel ? " is-on is-eq" : ""}${locked ? " is-locked" : ""}" data-buddy="${b.id}"${locked ? ` title="${GOAL[b.id] || "Locked"}"` : ""}>${img}<span>${b.name}</span>${locked ? '<i class="es-buddy-lock">Locked</i>' : ""}</button>`;
    };
    const days = iso => Math.max(0, Math.ceil((Date.parse(iso) - Date.now()) / 86400000));
    const standing = () => {
      if (!status) return "Checking your Leaderboards status…";
      if (!status.signedIn) return "Sign in with Discord on the Leaderboards to earn buddies.";
      const s = status.season;
      if (!s) return status.offline ? "Offline: showing the buddies you earned last time." : "Seasons are not live on the Leaderboards service yet.";
      if (s.index < 0) return `The first season starts ${new Date(s.startsAt).toLocaleDateString()}.`;
      const left = `Season ends in ${days(s.endsAt)} day${days(s.endsAt) === 1 ? "" : "s"}.`;
      const b = s.best;
      if (!b) return `${left} Play a ranked board to get a place.`;
      const enough = b.players >= s.minPlayers ? "" : ` (board needs ${s.minPlayers}+ players, now ${b.players})`;
      return `${left} Your best this season: #${b.place} of ${b.players}${enough}.`;
    };
    host.querySelector(".es-col-head").innerHTML = `<span class="es-col-kicker">${kicker}</span><h1>${w.label} Buddy</h1><p>${cur.name} · applied the next time you start a round</p>`;
    const earnedNote = id => { const e = status?.earned?.find(x => x.id === id); return e ? `Earned: #${e.place}, season ${e.season + 1}` : ""; };
    const curNote = cur.id === "none" ? "Pick a gun below, then a buddy." : cur.description || earnedNote(cur.id) || "Pick a gun below, then a buddy.";
    if (cur.id === "midnight") ensureMidnightStyle();
    const titleHtml = cur.id === "midnight" ? `<span class="mj-silver mj-title">${escHtml(cur.name)}</span>` : escHtml(cur.name);
    const noteHtml = cur.id !== "midnight"
      ? escHtml(curNote)
      : escHtml(curNote).replace("\n", "<br>").replace("xyllenn", '<a class="mj-author-link" href="https://github.com/xyllenn" target="_blank" rel="noopener noreferrer" title="github.com/xyllenn"><span class="mj-silver mj-author">xyllenn</span></a>');
    const variant = VARIANTS.find(v => v.id === on);
    const swatches = cur.id !== "midnight" || !variant ? "" : `<small>Variant · ${variant.label}</small><div class="es-col-swatches" role="radiogroup" aria-label="Variant">${VARIANTS.map(v => `<button type="button" role="radio" aria-checked="${v.id === on}" class="${v.id === on ? "is-on" : ""}" data-buddy-variant="${v.id}" aria-label="${v.label}" title="${v.label}" style="--sw:${v.swatch}"></button>`).join("")}</div>`;
    const goalBox = cur.id === "midnight" ? "" : `<div class="es-buddy-goal"><b>How to earn</b><span>Top 10 at season end: Immortal</span><span>#1 at season end: Radiant</span><span>Ranked boards with ${status?.season?.minPlayers || 30}+ players only</span><em>${standing()}</em></div>`;
    host.querySelector(".es-col-info").innerHTML = `<b>${titleHtml}</b><small>${noteHtml}</small>` + swatches
      + (cur.id !== "none" ? `<button type="button" class="es-col-equip es-buddy-all" data-buddy-all="${on}">Use ${cur.name} on all guns</button>` : "")
      + goalBox;
    host.querySelector(".es-col-strip").innerHTML = `${tabs}
      <div class="es-col-tabs es-buddy-guns" role="tablist" aria-label="Gun">${WEAPONS.map(x => `<button type="button" role="tab" aria-selected="${x.id === w.id}" class="${x.id === w.id ? "is-on" : ""}" data-buddy-weapon="${x.id}">${x.label}</button>`).join("")}</div>
      <div class="es-col-row" role="radiogroup" aria-label="Buddy">${buddies.map(tile).join("")}</div>`;
    refreshStatus(() => { if (page === host && host.dataset.view === "buddies") render(host, { tabs, kicker, back }); });
    loadCatalog().then(() => { if (page === host && host.dataset.view === "buddies" && buddies.length > 1 && !host.querySelector("[data-buddy=radiant]")) render(host, { tabs, kicker, back }); });
    ensurePreview();
    updatePreview();
  }

  // Returns true when the click was a Buddies control (handled here).
  function click(t, rerender) {
    if (t.dataset.buddyWeapon) { state.weapon = t.dataset.buddyWeapon; rerender(); return true; }
    if (t.dataset.buddyAll) {
      if (!isUnlocked(t.dataset.buddyAll)) return true;
      for (const w of WEAPONS) equip(w.id, t.dataset.buddyAll);
      rerender(); return true;
    }
    if (t.dataset.buddyVariant) {
      try { localStorage.setItem("es-midnight-variant", t.dataset.buddyVariant); } catch {}
      equip(state.weapon, t.dataset.buddyVariant); rerender(); return true;
    }
    if (t.dataset.buddy) { equip(state.weapon, t.dataset.buddy === "midnight" ? lastVariant() : t.dataset.buddy); rerender(); return true; }
    return false;
  }

  window.__aimBuddyPanel = { render, click, dispose };
  loadCatalog();
})();

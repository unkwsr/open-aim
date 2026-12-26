// Buddy Collection (unkwsr/open-aim PR 50, rank buddies only): the "Buddies" tab inside Collection
// (collection.js calls window.__aimBuddyPanel). Pick a gun, then a buddy, with a live 3D preview of
// that gun (current skin) + buddy. Equip writes localStorage "es-gun-buddy-<weapon>", read by the
// web 3D (site/aim-viewmodel/gun-buddy.mjs) and passed to the native engine with the round settings.
// buddies-in-collection-v1 (16 Dec 2026): was a separate top-bar tab in the PR.
(() => {
  if (window.__aimBuddyCollection) return;
  window.__aimBuddyCollection = true;

  // Only the guns that have a Collection tab (skins or the main skinless guns); melee has no buddy.
  const TABS = [
    { id: "ghost", label: "Ghost" },
    { id: "sheriff", label: "Sheriff" },
    { id: "vandal", label: "Vandal" },
    { id: "phantom", label: "Phantom" },
    { id: "guardian", label: "Guardian" },
    { id: "operator", label: "Operator" },
    { id: "warden", label: "Warden", extra: true }, // only once the Collection has a Warden skin
  ];
  let WEAPONS = TABS.filter(x => !x.extra);
  const readGuns = () => { WEAPONS = TABS.filter(x => !x.extra || window.__aimCollectionHas?.(x.id)); };
  // buddy-every-gun-v1: guns without a tab wear a buddy in a round too, so "Use on all guns" sets them as well
  // (same list as host_settings.cpp).
  const EVERY = ["classic", "shorty", "frenzy", "ghost", "bandit", "sheriff", "stinger", "spectre", "bucky", "judge", "bulldog", "guardian",
    "warden", "phantom", "vandal", "marshal", "outlaw", "operator", "ares", "odin"];

  // Weapon -> current skin (global + localStorage key), mirroring local-customization.js.
  const SKIN = {
    vandal: ["__aimVandalSkin", "es-vandal-skin"],
    phantom: ["__aimPhantomSkin", "es-phantom-skin"],
    ghost: ["__aimGhostSkin", "es-ghost-skin"],
    sheriff: ["__aimSheriffSkin", "es-sheriff-skin"],
    guardian: ["__aimGuardianSkin", "es-guardian-skin"],
    operator: ["__aimOperatorSkin", "es-operator-skin"],
    classic: ["__aimClassicSkin", "es-classic-skin"],
    warden: ["__aimWardenSkin", "es-warden-skin"],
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
  const again = () => { if (page?.dataset.view === "buddies") render(page); };
  let status = null, statusAt = 0, asking = 0;
  let redraw = false; // the Buddies view was opened while the service is still answering
  function refreshStatus(rerender = false) {
    const api = window.__aimDesktop?.workshop;
    if (!api?.status) return;
    if (asking && rerender) redraw = true;
    if (Date.now() - statusAt < 30000) return;
    statusAt = Date.now();
    const ask = ++asking;
    redraw ||= !!rerender;
    api.status().then(data => {
      if (ask !== asking) return; // a newer question (signed in meanwhile) answers instead
      const user = data?.user || null;
      status = { signedIn: !!user, offline: !!data?.offline, season: user?.season || null, earned: !data?.offline && Array.isArray(user?.buddies) ? user.buddies : null };
      // Offline = the user as saved at sign-in, maybe weeks old; keep the last list the service sent.
      if (status.earned && !TEST_UNLOCK_ALL) { try { localStorage.setItem(UNLOCKS_KEY, JSON.stringify([...new Set(status.earned.map(b => b.id))])); } catch {} }
    }).catch(() => {}).finally(() => {
      if (ask !== asking) return;
      asking = 0;
      if (redraw) { redraw = false; again(); }
    });
  }
  // buddy-auto-unlock-v1 (19 Dec 2026, user): earned buddies arrive by themselves. Before, the list was only read when
  // the player opened Collection > Buddies. Now also at start and, with the game left open, once an hour.
  setTimeout(refreshStatus, 8000);
  setInterval(refreshStatus, 3600000);
  window.__aimDesktop?.workshop?.onAuth?.(m => { if (m?.ok) { statusAt = 0; refreshStatus(true); } }); // just signed in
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
  const state = { weapon: "vandal", skin: null }; // skin: {weapon, skin} tried on from the weapon page, never saved

  // Skins without a web model (native-only packs) keep their still render on the stage, with the charm beside it.
  const models = new Map();
  const hasModel = stem => { if (!models.has(stem)) models.set(stem, fetch("/aim-viewmodel/" + stem + ".json", { method: "HEAD" }).then(r => r.ok).catch(() => false)); return models.get(stem); };
  const wornSkin = w => state.skin?.weapon === w ? state.skin.skin : skinIdOf(w);
  let shownStem = "";
  function updatePreview() {
    const w = state.weapon, stem = skinStem(w, wornSkin(w)), buddy = buddyOf(w), host = page, stage = host?.querySelector(".vcb-stage");
    if (!stage) return;
    const still = stage.querySelector(".vcb-still"), art = window.__aimCollectionArt?.(w, state.skin?.weapon === w ? state.skin.skin : null, true) || "";
    if (art && still.getAttribute("src") !== art) { still.classList.remove("is-broken"); still.dataset.stock = window.__aimCollectionArt(w, "stock"); window.__aimCollectionPic.set(still, art); }
    const charm = stage.querySelector(".vcb-charm");
    if (buddy === "none") charm.removeAttribute("src"); else charm.src = "/aim-viewmodel/gun-buddy-" + familyOf(buddy) + "-icon.png";
    hasModel(stem).then(ok => {
      if (page !== host || state.weapon !== w || skinStem(w, wornSkin(w)) !== stem) return;
      stage.classList.toggle("is-still", !ok);
      if (!ok || !preview) return;
      if (shownStem !== stem) stage.classList.remove("is-3d");
      shownStem = stem;
      preview.set(stem, buddy).then(drawn => {
        if (page !== host || shownStem !== stem) return;
        stage.classList.toggle("is-still", !drawn);
        // one frame for the renderer, then the live gun takes over from the still
        requestAnimationFrame(() => requestAnimationFrame(() => stage.classList.toggle("is-3d", drawn)));
      });
    });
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
    preview?.dispose(); preview = null; shownStem = "";
    if (page) { delete page.dataset.view; page.innerHTML = ""; }
    page = null;
  }

  // Draws the Buddies view into Collection's buddies host (vc-collection-v5: .vcc-bud). The stage (3D canvas) is built
  // once and kept, so switching gun or buddy does not reload it. `weapon` picks the gun when the view opens (the
  // Collection detail's BUDDIES tab opens on the gun you were looking at).
  const esc = v => String(v ?? "").replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
  function render(host, { weapon = null, skin = null } = {}) {
    readGuns();
    if (page && page !== host) dispose();
    page = host;
    if (host.dataset.view !== "buddies") {
      preview?.dispose(); preview = null; shownStem = "";
      host.dataset.view = "buddies";
      if (weapon && WEAPONS.some(x => x.id === weapon)) state.weapon = weapon;
      state.skin = skin;
      host.innerHTML = `<div class="vcb">
        <div class="vcb-stage"><canvas class="es-buddy-canvas" aria-label="Preview" style="display:block;width:100%;height:100%;"></canvas><img class="vcb-still" alt="" draggable="false"><img class="vcb-charm" alt="" draggable="false"></div>
        <div class="vcc-info vcb-left"><div class="vcb-head"></div><div class="vcb-info"></div><div class="vcb-act"></div></div>
        <div class="vcc-fin vcb-pick"><span class="vcc-lab">Buddies<b class="vcb-count"></b></span><div class="vcb-grid" role="radiogroup" aria-label="Buddy"></div></div>
        <div class="vcc-shelf"><span class="vcc-lab">On which gun<b>One buddy per gun</b></span><div class="vcb-guns" role="tablist" aria-label="Gun"></div></div></div>`;
    }
    const w = WEAPONS.find(x => x.id === state.weapon) || WEAPONS[0];
    const on = buddyOf(w.id);
    const cur = buddies.find(b => b.id === familyOf(on)) || NONE;
    const icon = s => { try { const v = typeof window.__vcIcon === "function" ? window.__vcIcon(s) : null; if (typeof v === "string" && v.includes("<svg")) return v; if (v?.outerHTML) return v.outerHTML; } catch {} return ""; };
    const lockSvg = icon("lock") || '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M6 9V6.5a4 4 0 0 1 8 0V9" fill="none" stroke="currentColor" stroke-width="1.8"/><rect x="4" y="9" width="12" height="9" fill="currentColor"/></svg>';
    const checkSvg = icon("equip") || '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="m3.5 10.5 4 4 9-9" fill="none" stroke="currentColor" stroke-width="2.4"/></svg>';
    const tile = (b, i) => {
      const sel = b.id === familyOf(on), locked = !isUnlocked(b.id);
      const img = b.id === "none" ? '<i class="vcb-none"></i>' : `<img alt="" draggable="false" loading="lazy" decoding="async" ${window.__aimCollectionPic.attrs(`/aim-viewmodel/gun-buddy-${b.id}-icon.png`)} onerror="this.remove()">`;
      return `<button type="button" role="radio" aria-checked="${sel}" class="vcb-tile${sel ? " is-on" : ""}${locked ? " is-locked" : ""}" data-buddy="${b.id}" style="--i:${i}"${locked ? ` title="${esc(GOAL[b.id] || "Locked")}"` : ""}><span class="vcb-in">${img}<span class="vcb-tn">${esc(b.name)}<em>${locked ? "Locked" : sel ? "Equipped" : b.id === "none" ? "Empty slot" : FREE_BUDDIES.has(b.id) ? "Free" : "Earned"}</em></span>${locked ? `<i class="vcb-lock">${lockSvg}</i>` : ""}${sel ? `<i class="vcb-eq">${checkSvg}</i>` : ""}</span></button>`;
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
    const earnedNote = id => { const e = status?.earned?.find(x => x.id === id); return e ? `Earned: #${e.place}, season ${e.season + 1}` : ""; };
    const art = id => { try { return window.__aimCollectionArt?.(id) || ""; } catch { return ""; } };
    host.querySelector(".vcb-guns").innerHTML = WEAPONS.map((x, i) => {
      const b = buddyOf(x.id), bn = b === "none" ? "No buddy" : (buddies.find(y => y.id === familyOf(b))?.name || b), src = art(x.id);
      return `<button type="button" role="tab" aria-selected="${x.id === w.id}" class="vcb-gun${x.id === w.id ? " is-on" : ""}${b !== "none" ? " has-buddy" : ""}" data-buddy-weapon="${x.id}" style="--i:${i}">${src ? `<img alt="" draggable="false" decoding="async" data-stock="${esc(window.__aimCollectionArt(x.id, "stock"))}" src="${esc(src)}">` : ""}<i class="vcc-s-rail"></i><span>${esc(x.label)}<em>${esc(bn)}</em></span>${b !== "none" ? `<img class="vcb-gun-b" alt="" draggable="false" src="/aim-viewmodel/gun-buddy-${esc(familyOf(b))}-icon.png" onerror="this.remove()">` : ""}</button>`;
    }).join("");
    const earnable = b => b.id !== "none" && !FREE_BUDDIES.has(b.id);
    const have = buddies.filter(b => earnable(b) && isUnlocked(b.id)).length;
    host.querySelector(".vcb-count").textContent = `${have} of ${buddies.filter(earnable).length} earned`;
    host.querySelector(".vcb-grid").innerHTML = buddies.map(tile).join("");
    const tried = state.skin?.weapon === w.id ? window.__aimSkinName?.(w.id, state.skin.skin) : "";
    host.querySelector(".vcb-head").innerHTML = `<h1 class="vcc-name">${cur.id === "midnight" ? `<span class="mj-silver mj-title">${esc(cur.name)}</span>` : esc(cur.id === "none" ? "No buddy" : cur.name + " buddy")}</h1>
      <p class="vcc-sub"><span>${tried ? "Trying on " + esc(tried) : "On your " + esc(w.label)}</span>${earnedNote(cur.id) ? `<span class="is-on">${esc(earnedNote(cur.id))}</span>` : ""}</p>`;
    // midnight-variants: a free buddy shows its credit and its variants where the others show how to earn them.
    const variant = VARIANTS.find(v => v.id === on);
    if (variant) ensureMidnightStyle();
    host.querySelector(".vcb-info").innerHTML = variant ? `<p class="vcc-note">${esc(cur.description).replace("\n", "<br>").replace("xyllenn", '<a class="mj-author-link" href="https://github.com/xyllenn" target="_blank" rel="noopener noreferrer" title="github.com/xyllenn"><span class="mj-silver mj-author">xyllenn</span></a>')}</p>
      <span class="vcc-lab">Variant<b>${esc(variant.label)}</b></span><div class="es-col-swatches" role="radiogroup" aria-label="Variant">${VARIANTS.map(v => `<button type="button" role="radio" aria-checked="${v.id === on}" class="${v.id === on ? "is-on" : ""}" data-buddy-variant="${v.id}" aria-label="${v.label}" title="${v.label}" style="--sw:${v.swatch}"></button>`).join("")}</div>` : `<span class="vcc-lab">How to earn them</span>
      <p class="vcb-row"><b style="--c:#ff4655">Immortal</b><span>Finish a season in the top 10 of a ranked board</span></p>
      <p class="vcb-row"><b style="--c:#f2d36b">Radiant</b><span>Finish a season #1 on a ranked board</span></p>
      <p class="vcc-note">Boards with ${status?.season?.minPlayers || 30}+ players count. ${esc(standing())}</p>`;
    host.querySelector(".vcb-act").innerHTML = new Set(EVERY.map(buddyOf)).size > 1
      ? `<button type="button" class="vcc-equip vcb-all" data-buddy-all="${on}"><span class="vcc-eq-l">${cur.id === "none" ? "Remove from all guns" : "Use on all guns"}</span></button>` : `<span class="vcc-note">${cur.id !== "none" ? "Hangs on all guns" : have ? "Pick a buddy on the right" : ""}</span>`;
    refreshStatus(true);
    loadCatalog().then(() => { if (page === host && host.dataset.view === "buddies" && buddies.length > 1 && !host.querySelector("[data-buddy=radiant]")) render(host); });
    ensurePreview();
    updatePreview();
  }

  // Returns true when the click was a Buddies control (handled here).
  function click(t, rerender) {
    if (t.dataset.buddyWeapon) { state.weapon = t.dataset.buddyWeapon; rerender(); return true; }
    if (t.dataset.buddyAll) {
      if (!isUnlocked(t.dataset.buddyAll)) return true;
      for (const id of EVERY) equip(id, t.dataset.buddyAll);
      rerender(); return true;
    }
    if (t.dataset.buddyVariant) {
      try { localStorage.setItem("es-midnight-variant", t.dataset.buddyVariant); } catch {}
      equip(state.weapon, t.dataset.buddyVariant); rerender(); return true;
    }
    if (t.dataset.buddy) { equip(state.weapon, t.dataset.buddy === "midnight" ? lastVariant() : t.dataset.buddy); rerender(); return true; }
    return false;
  }

  window.__aimBuddyPanel = { render, click, dispose, buddyOf, equip };
  loadCatalog();
})();

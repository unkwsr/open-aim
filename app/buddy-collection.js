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
  const isUnlocked = id => id === "none" || unlocked().includes(id);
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
    const cur = buddies.find(b => b.id === on) || NONE;
    const tile = b => {
      const sel = b.id === on, locked = !isUnlocked(b.id);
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
    host.querySelector(".es-col-info").innerHTML = `<b>${cur.name}</b><small>${cur.id === "none" ? "Pick a gun below, then a buddy." : earnedNote(cur.id) || "Pick a gun below, then a buddy."}</small>`
      + (cur.id !== "none" ? `<button type="button" class="es-col-equip es-buddy-all" data-buddy-all="${cur.id}">Use ${cur.name} on all guns</button>` : "")
      + `<div class="es-buddy-goal"><b>How to earn</b><span>Top 10 at season end: Immortal</span><span>#1 at season end: Radiant</span><span>Ranked boards with ${status?.season?.minPlayers || 30}+ players only</span><em>${standing()}</em></div>`;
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
    if (t.dataset.buddy) { equip(state.weapon, t.dataset.buddy); rerender(); return true; }
    return false;
  }

  window.__aimBuddyPanel = { render, click, dispose };
  loadCatalog();
})();

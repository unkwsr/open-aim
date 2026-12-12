// Buddy Collection: a lobby tab for picking a gun buddy per weapon, with a live 3D preview of
// the equipped weapon (current skin) + chosen buddy. Equip writes localStorage
// "es-gun-buddy-<weapon>" which app/site/aim-viewmodel/gun-buddy.mjs reads. Mirrors collection.js.
(() => {
  if (window.__aimBuddyCollection) return;
  window.__aimBuddyCollection = true;

  const WEAPONS = [
    { id: "classic", label: "Classic" },
    { id: "ghost", label: "Ghost" },
    { id: "sheriff", label: "Sheriff" },
    { id: "spectre", label: "Spectre" },
    { id: "stinger", label: "Stinger" },
    { id: "bulldog", label: "Bulldog" },
    { id: "marshal", label: "Marshal" },
    { id: "outlaw", label: "Outlaw" },
    { id: "bucky", label: "Bucky" },
    { id: "judge", label: "Judge" },
    { id: "ares", label: "Ares" },
    { id: "odin", label: "Odin" },
    { id: "guardian", label: "Guardian" },
    { id: "phantom", label: "Phantom" },
    { id: "vandal", label: "Vandal" },
    { id: "operator", label: "Operator" },
    { id: "bandit", label: "Bandit" },
    { id: "warden", label: "Warden" },
    { id: "shorty", label: "Shorty" },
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

  const buddyOf = weapon => {
    try { return localStorage.getItem("es-gun-buddy-" + weapon) || "radiant"; }
    catch { return "radiant"; }
  };
  function equip(weapon, id) {
    try { localStorage.setItem("es-gun-buddy-" + weapon, id); } catch {}
    dispatchEvent(new CustomEvent("aim-buddy-change", { detail: { weapon, buddy: id } }));
    updatePreview();
  }

  let page = null, tabButton = null, deactivated = null;
  let preview = null;
  const state = { weapon: "vandal" };

  function updatePreview() {
    if (!preview) return;
    const w = state.weapon;
    preview.set(skinStem(w, skinIdOf(w)), buddyOf(w));
  }
  function ensurePreview() {
    if (!preview) import("/aim-viewmodel/buddy-preview.mjs").then(m => {
      if (!page) return;
      const canvas = page.querySelector(".es-buddy-canvas");
      if (!canvas) return;
      preview = m.mountPreview(canvas);
      updatePreview();
    }).catch(e => console.warn("buddy preview module unavailable", e));
  }

  function render() {
    if (!page) return;
    const w = WEAPONS.find(x => x.id === state.weapon) || WEAPONS[0];
    const on = buddyOf(w.id);
    const cur = buddies.find(b => b.id === on) || NONE;
    const tile = b => {
      const sel = b.id === on;
      const img = b.id === "none" ? "" : `<img alt="" loading="lazy" decoding="async" src="/aim-viewmodel/gun-buddy-${b.id}-icon.png" onerror="this.remove()">`;
      return `<button type="button" role="radio" aria-checked="${sel}" class="es-col-tile es-buddy-tile${sel ? " is-on is-eq" : ""}" data-buddy="${b.id}">${img}<span>${b.name}</span></button>`;
    };
    page.querySelector(".es-col-head").innerHTML = `<span class="es-col-kicker">Collection</span><h1>${w.label} Buddy</h1><p>${cur.name} · applied the next time you start a round</p>`;
    page.querySelector(".es-col-info").innerHTML = `<b>${cur.name}</b><small>pick "None" to remove it</small>`;
    page.querySelector(".es-col-strip").innerHTML = `
      <div class="es-col-tabs" role="tablist">${WEAPONS.map(x => `<button type="button" role="tab" aria-selected="${x.id === w.id}" class="${x.id === w.id ? "is-on" : ""}" data-weapon="${x.id}">${x.label}</button>`).join("")}</div>
      <div class="es-col-row" role="radiogroup" aria-label="Buddy">${buddies.map(tile).join("")}</div>`;
  }

  function onPageClick(e) {
    const t = e.target.closest("button");
    if (!t || !page.contains(t)) return;
    const w = WEAPONS.find(x => x.id === state.weapon);
    if (t.dataset.weapon) { state.weapon = t.dataset.weapon; render(); updatePreview(); return; }
    if (t.dataset.buddy) { equip(w.id, t.dataset.buddy); render(); }
  }

  function open(weapon) {
    if (weapon && WEAPONS.some(x => x.id === weapon)) state.weapon = weapon;
    else if (!WEAPONS.some(x => x.id === state.weapon)) state.weapon = "vandal";
    loadCatalog().then(() => { if (page) render(); });
    if (page) { render(); updatePreview(); return; }
    page = document.createElement("section");
    page.className = "es-col";
    page.setAttribute("aria-label", "Gun buddies");
    page.innerHTML = `
      <div class="es-col-head"></div>
      <div class="es-col-stage"><canvas class="es-buddy-canvas" aria-label="Preview" style="display:block;width:100%;height:100%;"></canvas></div>
      <div class="es-col-info"></div>
      <div class="es-col-strip"></div>`;
    page.addEventListener("click", onPageClick);
    document.body.append(page);
    deactivated = [...document.querySelectorAll(".hall-tabs .hall-tab.is-active")].filter(b => b !== tabButton);
    for (const b of deactivated) b.classList.remove("is-active");
    tabButton?.classList.add("is-active");
    render();
    ensurePreview();
  }
  function close() {
    if (!page) return;
    preview?.dispose(); preview = null;
    page.remove(); page = null;
    tabButton?.classList.remove("is-active");
    for (const b of deactivated || []) if (b.isConnected) b.classList.add("is-active");
    deactivated = null;
  }
  window.__aimOpenBuddyCollection = open;

  function mountTab() {
    const nav = document.querySelector(".hall-topnav .hall-tabs");
    if (!nav) return;
    if (tabButton && tabButton.isConnected) return;
    const settings = [...nav.querySelectorAll(".hall-tab")].find(b => /settings/i.test(b.textContent));
    tabButton = document.createElement("button");
    tabButton.type = "button";
    tabButton.className = "hall-tab es-col-tab es-buddy-tab";
    tabButton.textContent = "Buddies";
    tabButton.addEventListener("click", e => { e.stopPropagation(); page ? close() : open(); });
    nav.insertBefore(tabButton, settings || null);
    nav.addEventListener("click", e => { if (e.target.closest(".hall-tab") && !e.target.closest(".es-buddy-tab")) close(); }, true);
  }

  function check() {
    mountTab();
    if (page && (!document.querySelector(".hall-root") || document.querySelector(".al-trainer-shell.al-session-active"))) close();
  }
  addEventListener("keydown", e => { if (e.key === "Escape" && page) close(); });
  let queued = false;
  window.__aimWatchPage?.(() => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; check(); }); }, { subtree: true, childList: true });
  check();
})();

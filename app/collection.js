// Collection: a lobby tab for weapon skins (option B, full-screen picker).
// Pictures are pre-rendered stills in /aim-ui/collection/ (made once from the game's own
// skin models by previews/skin-renders/), so the page draws no 3D and costs no frame time.
// The lobby and both pause menus share the same picker.
// Equip writes the same keys the old Settings > Visuals rows used (local-customization.js).
(() => {
  if (window.__aimCollection) return;
  window.__aimCollection = true;

  const IMG = (weapon, id) => `/aim-ui/collection/${weapon}--${id}.${(id === 'phaseguard-ghost' /* mystbloom-cards-v2: oni + mystbloom use fitted webp */ || id.startsWith('kuronami-sheriff-')) ? 'png' : 'webp'}`;
  // family: skins shown as one tile with a variant picker
  const WEAPONS = [
    { id: "ghost", label: "Ghost", key: "es-ghost-skin", global: "__aimGhostSkin", fallback: "default", skins: [
      { id: "default", name: "Ghost" },
      { id: "smite-ghost", name: "Smite Ghost" },
      /* phaseguard-ghost-v1 */ { id: "phaseguard-ghost", name: "Phaseguard Ghost", variant: "Blue" },
    ] },
    { id: "sheriff", label: "Sheriff", key: "es-sheriff-skin", global: "__aimSheriffSkin", fallback: "default", skins: [
      { id: "default", name: "Sheriff" },
      { id: "singularity-sheriff", name: "Singularity Sheriff" },
      { id: "arcane-sheriff", name: "Arcane Sheriff" },
      /* kuronami-sheriff-v1 */ { id: "kuronami-sheriff-white", name: "Kuronami Sheriff", family: "kuronami-sheriff", variant: "White", swatch: "#e8edf0" },
      { id: "kuronami-sheriff-black-red", name: "Kuronami Sheriff", family: "kuronami-sheriff", variant: "Black/Red", swatch: "#54272d" },
    ] },
    { id: "vandal", label: "Vandal", key: "es-vandal-skin", global: "__aimVandalSkin", fallback: "default-vandal", skins: [
      { id: "default-vandal", name: "Vandal" },
      { id: "black-market-vandal", name: "Black Market" },
      /* holo-meridian-lvl2-only-v1 */{ id: "holo-meridian-level-2", name: "Holo Meridian" },
      /* champions-vandal-2021-v1 */{ id: "champions-vandal", name: "Champions 2021 Vandal", family: "champions-vandal", variant: "Normal" },
      { id: "champions-vandal-mvp", name: "Champions 2021 Vandal", family: "champions-vandal", variant: "MVP" },
      { id: "vct-2025-vandal", name: "VCT 2025 Vandal" },
      { id: "rgx-vandal-yellow", name: "RGX 11z Pro Vandal", family: "rgx", swatch: "#f2c200", variant: "Yellow" },
      { id: "rgx-vandal-blue", name: "RGX 11z Pro Vandal", family: "rgx", swatch: "#2f7bff", variant: "Blue" },
      { id: "gaia-vandal-orange", name: "Gaia's Vengeance Vandal", family: "gaia", swatch: "#e2551d", variant: "Orange" },
      { id: "gaia-vandal-white", name: "Gaia's Vengeance Vandal", family: "gaia", swatch: "#e9ecf2", variant: "White" },
      { id: "gaia-vandal-blue", name: "Gaia's Vengeance Vandal", family: "gaia", swatch: "#36bde9", variant: "Blue" },
      { id: "primordium-vandal", name: "Primordium Vandal", family: "primordium", swatch: "#c9a45a", variant: "Base" },
      { id: "primordium-vandal-cobalt", name: "Primordium Vandal", family: "primordium", swatch: "#3e64d8", variant: "Cobalt" },
      { id: "kuronami-vandal-standard", name: "Kuronami Vandal", family: "kuronami-vandal", swatch: "#306a93", variant: "Standard" },
      { id: "kuronami-vandal-black-red", name: "Kuronami Vandal", family: "kuronami-vandal", swatch: "#8f343b", variant: "Black" },
      { id: "prime-vandal", name: "Prime Vandal", family: "prime-vandal", swatch: "#4f5dff", variant: "Standard" },
      { id: "prime-vandal-orange", name: "Prime Vandal", family: "prime-vandal", swatch: "#e86a33", variant: "Orange" },
      { id: "prime-vandal-blue", name: "Prime Vandal", family: "prime-vandal", swatch: "#3fff99", variant: "Blue" },
      { id: "prime-vandal-yellow", name: "Prime Vandal", family: "prime-vandal", swatch: "#f4d654", variant: "Yellow" },
      { id: "singularity-vandal", name: "Singularity Vandal" },
      /* rogue-vandal-v1 rogue-vandal-white-v1 */ { id: "rogue-vandal-white", name: "Rogue Vandal", family: "rogue-vandal", swatch: "#e9eef2", variant: "White" },
      { id: "rogue-vandal", name: "Rogue Vandal", family: "rogue-vandal", swatch: "#26282c", variant: "Standard" },
      /* evori-vandal-v1 */ { id: "evori-vandal-pink", name: "Evori Dreamwings Vandal", family: "evori-vandal", swatch: "#f0a6d8", variant: "Pink" },
      /* solarstride-vandal-v1 */ { id: "solarstride-vandal-blue", name: "Solarstride Vandal", family: "solarstride-vandal", swatch: "#4b55c8", variant: "Blue" },
      { id: "solarstride-vandal-purple", name: "Solarstride Vandal", family: "solarstride-vandal", swatch: "#d8338f", variant: "Purple" },
      {"id":"legion-vandal","name":"Aemondir Vandal","family":"legion-vandal","swatch":"#dfad58","variant":"Standard"},
      {"id":"legion-vandal-v1","name":"Aemondir Vandal","family":"legion-vandal","swatch":"#fff7e7","variant":"Silver"},
      {"id":"legion-vandal-v2","name":"Aemondir Vandal","family":"legion-vandal","swatch":"#c69554","variant":"Bronze"},
      {"id":"legion-vandal-v3","name":"Aemondir Vandal","family":"legion-vandal","swatch":"#ad98d7","variant":"Obsidian"},
      /* prelude-vandal-v1 prelude-chromas-v1: the web 3D shows one Prelude model; the native round
         plays each chroma (es-prelude-chroma). */
      { id: "prelude-vandal", name: "Prelude to Chaos Vandal", family: "prelude-vandal", swatch: "#fb2d1f", variant: "Standard" },
      { id: "prelude-vandal-green", name: "Prelude to Chaos Vandal", family: "prelude-vandal", swatch: "#36e07a", variant: "Green" },
      { id: "prelude-vandal-white", name: "Prelude to Chaos Vandal", family: "prelude-vandal", swatch: "#e6f2c8", variant: "White" },
      { id: "prelude-vandal-blue", name: "Prelude to Chaos Vandal", family: "prelude-vandal", swatch: "#4a5cf0", variant: "Blue" },
    ] },
    { id: "phantom", label: "Phantom", key: "es-phantom-skin", global: "__aimPhantomSkin", fallback: "blastx-phantom", skins: [
      { id: "default", name: "Phantom" },
      { id: "blastx-phantom", name: "BlastX Phantom" },
      /* oni-phantom-v1 */ { id: "oni-phantom", name: "Oni Phantom" },
      /* mystbloom-phantom-v1 */
      { id: "mystbloom-phantom", name: "Mystbloom Phantom", family: "mystbloom-phantom", swatch: "#e86fb4", variant: "Pink" },
      { id: "mystbloom-phantom-blue", name: "Mystbloom Phantom", family: "mystbloom-phantom", swatch: "#4f8ff7", variant: "Blue" },
      { id: "mystbloom-phantom-orange", name: "Mystbloom Phantom", family: "mystbloom-phantom", swatch: "#f08a3c", variant: "Orange" },
      { id: "mystbloom-phantom-purple", name: "Mystbloom Phantom", family: "mystbloom-phantom", swatch: "#9d62e8", variant: "Purple" },
      /* ayakashi-phantom-v1 */
      { id: "ayakashi-phantom", name: "Ayakashi Phantom", family: "ayakashi-phantom", swatch: "#e8e2d6", variant: "Standard" },
      { id: "ayakashi-phantom-red", name: "Ayakashi Phantom", family: "ayakashi-phantom", swatch: "#c0313a", variant: "Red" },
      { id: "ayakashi-phantom-pink", name: "Ayakashi Phantom", family: "ayakashi-phantom", swatch: "#e07aa8", variant: "Pink" },
      { id: "ayakashi-phantom-blue", name: "Ayakashi Phantom", family: "ayakashi-phantom", swatch: "#3f7fd9", variant: "Blue" },
      { id: "recon-phantom", name: "Recon Phantom", family: "recon", swatch: "#d9cfb4", variant: "Base" },
      { id: "recon-phantom-red", name: "Recon Phantom", family: "recon", swatch: "#b8303a", variant: "Red Camo" },
      { id: "helix-phantom-purple", name: "Helix Phantom" },
    ] },
    { id: "guardian", label: "Guardian", key: "es-guardian-skin", global: "__aimGuardianSkin", fallback: "default", skins: [
      { id: "default", name: "Guardian" },
      { id: "prime-guardian", name: "Prime Guardian" },
    ] },
    { id: "operator", label: "Operator", key: "es-operator-skin", global: "__aimOperatorSkin", fallback: "default", skins: [
      { id: "default", name: "Operator" },
      { id: "rogue-operator", name: "Rogue Operator" },
    ] },
    { id: "melee", label: "Melee", key: "es-melee-skin", global: "__aimMeleeSkin", fallback: "default", skins: [
      { id: "default", name: "Tactical Knife" },
      { id: "blackmarket-butterfly", name: "Black Market Butterfly Knife" },
      { id: "prime-axe", name: "Prime Axe" },
      { id: "soulstrife", name: "Soulstrife Scythe" },
      { id: "kuronami", name: "Kuronami no Yaiba" },
      /* xenohunter-knife */
      { id: "xenohunter-knife", name: "Xenohunter Knife" },
      { id: "holoflare", name: "Holoflare" },
      { id: "champions-2024-blade", name: "Champions 2024 Blade" },
      ...[
        ["standard", "Standard", "#ebd2a2"],
        ["purple-red", "CN", "#a72c64"],
        ["pacific", "Pacific", "#1ebca8"],
        ["americas", "Americas", "#dd542b"],
        ["green", "EMEA", "#87b623"]
      ].flatMap(([color, label, swatch]) => {
        const family = "vct-2026-sigil";
        const id = family + "-" + color;
        return [
          { id, name: "VCT 2026 Sigil", family, swatch, variant: label },
          { id: id + "-mvp", name: "VCT 2026 Sigil", family, variant: label + " MVP" }
        ];
      }),
      /* vct-2025-karambit-v1 */
      ...[["standard","Standard","#d7c295"],["cn","CN","#a72c64"],["pacific","Pacific","#1ea7b8"],["americas","Americas","#c2402a"],["emea","EMEA","#87a06a"]].flatMap(([color, label, swatch]) => {
        const family = "vct-2025-karambit";
        const id = family + "-" + color;
        return [
          { id, name: "VCT 2025 Karambit", family, swatch, variant: label },
          { id: id + "-mvp", name: "VCT 2025 Karambit", family, variant: label + " MVP" }
        ];
      }),
      /* naru-kami-v1 */
      { id: "naru-kami", name: "Kuronami Naru-Kami", family: "naru-kami", swatch: "#2d6cff", variant: "Standard" },
      { id: "naru-kami-purple", name: "Kuronami Naru-Kami", family: "naru-kami", swatch: "#5b4bd6", variant: "Purple" },
      { id: "naru-kami-white", name: "Kuronami Naru-Kami", family: "naru-kami", swatch: "#d9e2f2", variant: "White" },
      { id: "naru-kami-black", name: "Kuronami Naru-Kami", family: "naru-kami", swatch: "#20232b", variant: "Black" },
      /* prime-kunai-v1 */
      { id: "prime-kunai", name: "Prime Kunai", family: "prime-kunai", swatch: "#4f63ff", variant: "Blue" },
      { id: "prime-kunai-orange", name: "Prime Kunai", family: "prime-kunai", swatch: "#ff6a1f", variant: "Orange" },
      { id: "prime-kunai-cyan", name: "Prime Kunai", family: "prime-kunai", swatch: "#17e3b0", variant: "Cyan" },
      { id: "prime-kunai-yellow", name: "Prime Kunai", family: "prime-kunai", swatch: "#ffc21a", variant: "Yellow" },
      /* phaseguard-splitter-v1 */
      { id: "phaseguard-splitter", name: "Phaseguard Splitter", family: "phaseguard-splitter", swatch: "#ff6817", variant: "Orange" },
      { id: "phaseguard-splitter-blue", name: "Phaseguard Splitter", family: "phaseguard-splitter", swatch: "#2160ff", variant: "Blue" },
      { id: "phaseguard-splitter-black", name: "Phaseguard Splitter", family: "phaseguard-splitter", swatch: "#44bf2f", variant: "Black" },
      { id: "phaseguard-splitter-gold", name: "Phaseguard Splitter", family: "phaseguard-splitter", swatch: "#d99414", variant: "Gold" },
      /* reaver-karambit-v3 */
      { id: "reaver-karambit", name: "Reaver Karambit", family: "reaver-karambit", swatch: "#7b5cff", variant: "Purple" },
      { id: "reaver-karambit-red", name: "Reaver Karambit", family: "reaver-karambit", swatch: "#c0313a", variant: "Red" },
      { id: "reaver-karambit-black", name: "Reaver Karambit", family: "reaver-karambit", swatch: "#1c1a24", variant: "Black" },
      { id: "reaver-karambit-white", name: "Reaver Karambit", family: "reaver-karambit", swatch: "#e8edf0", variant: "White" },
      { id: "reaver-karambit-lv1", name: "Reaver Karambit", family: "reaver-karambit", swatch: "#5a5368", variant: "Level 1" },
      /* prime-karambit-v1 */
      { id: "prime-karambit", name: "Prime Karambit", family: "prime-karambit", swatch: "#e3b23c", variant: "Level 2" },
      { id: "prime-karambit-lv1", name: "Prime Karambit", family: "prime-karambit", swatch: "#d9d9de", variant: "Level 1" },
      /* kogitsune-v7 */
      { id: "kogitsune", name: "Kogitsune", family: "kogitsune", swatch: "#e8e2d6", variant: "Standard" },
      { id: "kogitsune-red", name: "Kogitsune", family: "kogitsune", swatch: "#c0313a", variant: "Red" },
      { id: "kogitsune-pink", name: "Kogitsune", family: "kogitsune", swatch: "#e07aa8", variant: "Pink" },
      { id: "kogitsune-blue", name: "Kogitsune", family: "kogitsune", swatch: "#3f7fd9", variant: "Blue" },
      { id: "kogitsune-red-lv1", name: "Kogitsune", family: "kogitsune", swatch: "#c0313a", variant: "Red Lv1 (No VFX)" },
      { id: "half-life-crowbar", name: "Half Life Crowbar" },
      { id: "damascus-karambit", name: "Champions 2021 Karambit", family: "champions-2021-karambit", variant: "Normal" },
      { id: "champions-2021-karambit-mvp", name: "Champions 2021 Karambit", family: "champions-2021-karambit", variant: "MVP" },
    ] },
  ];

  // prelude-chromas-v1: es-vandal-skin stays "prelude-vandal" for the web game; the chroma
  // lives in es-prelude-chroma, which host_settings.cpp reads for the native round.
  const PRELUDE_CHROMA = "es-prelude-chroma";
  const equipped = (w) => {
    let v = null;
    try { v = localStorage.getItem(w.key); } catch {}
    if (w.id === "vandal" && v === "prelude-vandal") {
      let c = null;
      try { c = localStorage.getItem(PRELUDE_CHROMA); } catch {}
      if (["green", "white", "blue"].includes(c)) v = "prelude-vandal-" + c;
    }
    return w.skins.some((s) => s.id === v) ? v : w.fallback;
  };
  function equip(w, id) {
    if (w.id === "vandal" && /^prelude-vandal(-|$)/.test(id)) {
      try { localStorage.setItem(PRELUDE_CHROMA, id.slice("prelude-vandal-".length) || "standard"); } catch {}
      id = "prelude-vandal";
    }
    try { localStorage.setItem(w.key, id); } catch {}
    window[w.global] = id;
    try { window.__aimPrepareSkinAudio?.(); } catch {}
    dispatchEvent(new CustomEvent("aim-skin-change", { detail: { weapon: w.id, skin: id } }));
  }

  let page = null, tabButton = null, deactivated = null;
  const state = { weapon: "vandal", preview: null };

  let pauseDialog = null, pauseButton = null, busy = false;
  const engine = () => window.__aimDrillPreparation?.engine;

  function mountPause() {
    for (const menu of document.querySelectorAll(".al-pause-acts, .al-pause-lite-acts")) {
      if (menu.querySelector(".es-change-skin")) continue;
      const resume = menu.querySelector(".al-pause-act.is-primary");
      if (!resume) continue;
      const button = document.createElement("button");
      button.type = "button";
      button.className = "al-pause-act es-change-skin";
      button.textContent = "Change skin";
      button.addEventListener("click", async () => {
        const game = engine();
        if (!game?.skinWeapon || busy || pauseDialog) return;
        const current = await game.skinWeapon().catch(() => null);
        if (!current || !button.isConnected || document.pointerLockElement || pauseDialog) return;
        close();
        pauseButton = button;
        pauseDialog = document.createElement("dialog");
        pauseDialog.className = "es-round-collection";
        pauseDialog.setAttribute("aria-label", "Change skin");
        pauseDialog.addEventListener("cancel", e => { e.preventDefault(); if (!busy) close(); });
        document.body.append(pauseDialog);
        open(WEAPONS.some(w => w.id === current) ? current : "vandal");
        pauseDialog.showModal();
        page.querySelector(".es-col-tile.is-on")?.scrollIntoView({block:"nearest", inline:"center"});
      });
      resume.after(button);
    }
  }

  async function applyInRound(w, id) {
    const game = engine(), previous = equipped(w), dialog = pauseDialog;
    if (!game || busy || previous === id) return;
    busy = true;
    page.inert = true;
    const status = page.querySelector(".es-col-head p");
    status.textContent = "Loading skin…";
    try {
      equip(w, id);
      const [ok] = await Promise.all([game.refreshSkin(w.id), window.__aimPrepareSkinAudio?.()]);
      if (!ok) throw new Error("Round changed during skin selection");
      if (dialog === pauseDialog) {
        render();
        page.querySelector(".es-col-head p").textContent =
          w.skins.find(s => s.id === id).name + " equipped · Resume to play";
      }
    } catch (error) {
      equip(w, previous);
      if (engine() === game) await game.refreshSkin(w.id).catch(() => {});
      status.textContent = "Couldn't load this skin. Your previous selection is restored.";
      console.warn("Collection swap", error);
    } finally {
      busy = false;
      if (page && dialog === pauseDialog) {
        page.inert = false;
        page.querySelector(".es-round-back")?.focus();
      }
    }
  }

  window.addEventListener("keydown", e => {
    if (!pauseDialog) return;
    if (e.key === "Escape") {
      e.preventDefault();
      if (!busy && !e.repeat) close();
    }
    e.stopImmediatePropagation();
  }, true);

  function tiles(w) {
    // one tile per family; a family tile shows the equipped or first variant
    const out = [], seen = new Map();
    for (const s of w.skins) {
      if (!s.family) { out.push([s]); continue; }
      if (!seen.has(s.family)) { const group = []; seen.set(s.family, group); out.push(group); }
      seen.get(s.family).push(s);
    }
    return out;
  }

  function enableDragScroll(row) {
    let drag = null;
    let suppressClick = false;

    row.addEventListener("pointerdown", (event) => {
      suppressClick = false;
      if (!event.isPrimary || event.pointerType === "touch" || event.button !== 0 ||
          row.scrollWidth <= row.clientWidth) return;
      drag = { pointerId: event.pointerId, startX: event.clientX, scrollLeft: row.scrollLeft };
    });
    row.addEventListener("pointermove", (event) => {
      if (drag?.pointerId !== event.pointerId) return;
      const distance = event.clientX - drag.startX;
      if (!suppressClick) {
        if (Math.abs(distance) < 6) return;
        suppressClick = true;
        row.setPointerCapture(event.pointerId);
        row.classList.add("is-dragging");
      }
      row.scrollLeft = drag.scrollLeft - distance;
    });

    function stopDrag(event) {
      if (drag?.pointerId !== event.pointerId) return;
      drag = null;
      row.classList.remove("is-dragging");
    }
    row.addEventListener("pointerup", stopDrag);
    row.addEventListener("pointercancel", stopDrag);
    row.addEventListener("lostpointercapture", stopDrag);
    row.addEventListener("pointerleave", (event) => {
      if (!suppressClick) stopDrag(event);
    });
    row.addEventListener("click", (event) => {
      if (suppressClick && event.detail > 0) {
        event.preventDefault();
        event.stopPropagation();
      }
    }, true);
  }

  // buddies-in-collection-v1 (16 Dec 2026): "Buddies" is the last tab of the weapon row; its view is
  // drawn by buddy-collection.js (window.__aimBuddyPanel) into this same page.
  const tabRow = (activeId) => `<div class="es-col-tabs" role="tablist">${WEAPONS.map((x) => `<button type="button" role="tab" aria-selected="${x.id === activeId}" class="${x.id === activeId ? "is-on" : ""}" data-weapon="${x.id}">${x.label}</button>`).join("")}${window.__aimBuddyPanel ? `<button type="button" role="tab" aria-selected="${activeId === "buddies"}" class="es-col-buddies-tab${activeId === "buddies" ? " is-on" : ""}" data-weapon="buddies">Buddies</button>` : ""}</div>`;
  const backButton = () => (pauseDialog ? '<button type="button" class="es-round-back">Back to pause <kbd>Esc</kbd></button>' : "");

  function render() {
    if (!page) return;
    if (state.weapon === "buddies" && window.__aimBuddyPanel) {
      window.__aimBuddyPanel.render(page, { tabs: tabRow("buddies"), back: backButton() });
      return;
    }
    if (page.dataset.view === "buddies") window.__aimBuddyPanel?.dispose();
    if (state.weapon === "buddies") state.weapon = "vandal";
    const w = WEAPONS.find((x) => x.id === state.weapon);
    const previousRow = page.querySelector(".es-col-row");
    const scrollLeft = previousRow?.dataset.weapon === w.id ? previousRow.scrollLeft : 0;
    const on = equipped(w);
    const cur = w.skins.find((s) => s.id === state.preview) || w.skins.find((s) => s.id === on);
    state.preview = cur.id;
    const fam = cur.family ? w.skins.filter((s) => s.family === cur.family) : [];
    const isOn = cur.id === on;
    page.innerHTML = `
      ${pauseDialog ? '<button type="button" class="es-round-back">Back to pause <kbd>Esc</kbd></button>' : ""}<div class="es-col-head"><span class="es-col-kicker">Collection</span><h1>${w.label}</h1>
        <p>${w.skins.length} skin${w.skins.length === 1 ? "" : "s"} · ${pauseDialog ? "Equip now without restarting your round" : "applied the next time you start a round"}</p></div>
      <div class="es-col-stage"><img class="es-col-hero" alt="" src="${IMG(w.id, cur.id)}" decoding="async"></div>
      <div class="es-col-info">
        <b>${cur.name}</b>
        ${fam.length ? `<small>Variant · ${cur.variant}</small><div class="es-col-swatches" role="radiogroup" aria-label="Variant">${fam.map((s) => `<button type="button" role="radio" aria-checked="${s.id === cur.id}" class="${s.id === cur.id ? "is-on " : ""}${s.swatch ? "" : "es-col-variant-text"}" data-skin="${s.id}" title="${s.variant}"${s.swatch ? ` style="--sw:${s.swatch}"` : ""}>${s.swatchImage ? `<img alt="" src="/aim-ui/collection/${s.swatchImage}" width="14" height="14"> ` : ""}${s.swatch ? "" : s.variant}</button>`).join("")}</div>` : `<small>${isOn ? "Equipped" : "Not equipped"}</small>`}
        <button type="button" class="es-col-equip${isOn ? " is-equipped" : ""}" ${isOn ? "disabled" : ""}>${isOn ? "Equipped" : "Equip"}</button>
      </div>
      <div class="es-col-strip">
        ${tabRow(w.id)}
        <div class="es-col-rail"><button type="button" class="es-col-arrow is-prev" aria-label="Previous skins">&#8249;</button><div class="es-col-row" data-weapon="${w.id}">${tiles(w).map((group) => {
          const show = group.find((s) => s.id === cur.id) || group.find((s) => s.id === on) || group[0];
          const sel = group.some((s) => s.id === cur.id), eq = group.some((s) => s.id === on);
          const label = group[0].family ? group[0].name : show.name;
          return `<button type="button" class="es-col-tile${sel ? " is-on" : ""}${eq ? " is-eq" : ""}" data-skin="${show.id}"><img alt="" draggable="false" loading="lazy" decoding="async" src="${IMG(w.id, show.id)}"><span>${label}</span>${group.length > 1 ? `<i>${group.length} variants</i>` : ""}</button>`;
        }).join("")}</div><button type="button" class="es-col-arrow is-next" aria-label="More skins">&#8250;</button></div>
      </div>`;
    const row = page.querySelector(".es-col-row");
    row.scrollLeft = scrollLeft;
    enableDragScroll(row);
    enableRailHints(row);
  }

  // The tile row hides its scrollbar, so arrows and edge fades show when more skins sit past
  // either edge, and the mouse wheel scrolls the row sideways.
  function enableRailHints(row) {
    const rail = row.parentElement;
    const update = () => {
      const max = row.scrollWidth - row.clientWidth;
      rail.classList.toggle("can-prev", row.scrollLeft > 1);
      rail.classList.toggle("can-next", row.scrollLeft < max - 1);
    };
    rail.querySelectorAll(".es-col-arrow").forEach((arrow) => {
      arrow.addEventListener("click", (event) => {
        event.stopPropagation();
        const dir = arrow.classList.contains("is-prev") ? -1 : 1;
        row.scrollBy({ left: dir * row.clientWidth * 0.8, behavior: "smooth" });
      });
    });
    row.addEventListener("wheel", (event) => {
      if (row.scrollWidth <= row.clientWidth || Math.abs(event.deltaX) > Math.abs(event.deltaY)) return;
      event.preventDefault();
      row.scrollBy({ left: event.deltaY, behavior: "auto" });
    }, { passive: false });
    row.addEventListener("scroll", update, { passive: true });
    new ResizeObserver(update).observe(row);
    // Lazy tile images can change the row width after the first layout.
    row.querySelectorAll("img").forEach((img) => img.addEventListener("load", update, { once: true }));
    update();
  }

  function onPageClick(e) {
    const t = e.target.closest("button");
    if (!t || !page.contains(t) || busy) return;
    if (t.classList.contains("es-round-back")) { close(); return; }
    if (t.dataset.weapon) { state.weapon = t.dataset.weapon; state.preview = null; render(); return; }
    if (state.weapon === "buddies") { window.__aimBuddyPanel?.click(t, render); return; }
    const w = WEAPONS.find((x) => x.id === state.weapon);
    if (t.dataset.skin) { state.preview = t.dataset.skin; render(); return; }
    if (t.classList.contains("es-col-equip") && !t.disabled) {
      if (pauseDialog) return applyInRound(w, state.preview);
      equip(w, state.preview); render();
    }
  }

  function open(weapon) {
    if (weapon) { state.weapon = weapon; state.preview = null; }
    if (page) { render(); return; }
    page = document.createElement("section");
    page.className = "es-col";
    page.setAttribute("aria-label", "Collection");
    page.addEventListener("click", onPageClick);
    if (pauseDialog) { pauseDialog.append(page); render(); return; }
    document.body.append(page);
    deactivated = [...document.querySelectorAll(".hall-tabs .hall-tab.is-active")].filter((b) => b !== tabButton);
    for (const b of deactivated) b.classList.remove("is-active");
    tabButton?.classList.add("is-active");
    render();
  }
  function close() {
    if (!page) return;
    if (page.dataset.view === "buddies") window.__aimBuddyPanel?.dispose();
    page.remove(); page = null;
    if (pauseDialog) {
      pauseDialog.close(); pauseDialog.remove(); pauseDialog = null;
      pauseButton?.focus(); pauseButton = null; return;
    }
    tabButton?.classList.remove("is-active");
    for (const b of deactivated || []) if (b.isConnected) b.classList.add("is-active");
    deactivated = null;
  }
  window.__aimOpenCollection = open;

  function mountTab() {
    const nav = document.querySelector(".hall-topnav .hall-tabs");
    if (!nav) return;
    if (tabButton && tabButton.isConnected) return;
    const settings = [...nav.querySelectorAll(".hall-tab")].find((b) => /settings/i.test(window.__aimLang?.sourceText?.(b) ?? b.textContent));
    tabButton = document.createElement("button");
    tabButton.type = "button";
    tabButton.className = "hall-tab es-col-tab";
    tabButton.textContent = "Collection";
    tabButton.addEventListener("click", (e) => { e.stopPropagation(); page ? close() : open(); });
    nav.insertBefore(tabButton, settings || null);
    // any other tab closes the Collection
    nav.addEventListener("click", (e) => { if (e.target.closest(".hall-tab") && !e.target.closest(".es-col-tab")) close(); }, true);
  }

  // Settings > Visuals: the old skin rows are hidden by theme-esports.css; one line points here.
  function mountNote() {
    const vandal = document.querySelector(".es-vandal-row");
    if (!vandal || document.querySelector(".es-col-note")) return;
    const inLobby = !!vandal.closest(".st-view");
    const note = document.createElement("div");
    note.className = "hall-field es-col-note";
    note.innerHTML = `<span class="hall-field-text"><b>Weapon skins</b><small>${inLobby ? "Skins are chosen in Collection, in the lobby's top bar." : "Skins are chosen in Collection, in the lobby's top bar. Applied the next time you start a round."}</small></span>${inLobby ? '<button type="button" class="es-col-note-open">Open Collection</button>' : ""}`;
    note.querySelector(".es-col-note-open")?.addEventListener("click", () => open());
    vandal.before(note);
  }

  // a round started (or the lobby is gone): close
  function check() {
    mountPause();
    if (pauseDialog) {
      if (!pauseButton?.isConnected || document.pointerLockElement) close();
      return;
    }
    mountTab();
    mountNote();
    if (page && (!document.querySelector(".hall-root") || document.querySelector(".al-trainer-shell.al-session-active"))) close();
  }
  addEventListener("keydown", (e) => { if (e.key === "Escape" && page) close(); });
  let queued = false;
  window.__aimWatchPage?.(() => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; check(); }); }, { subtree: true, childList: true });
  check();
})();

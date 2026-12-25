// Collection: a lobby tab for weapon skins (vc-collection-v5: overview > weapon detail > inspect, see below).
// Pictures are pre-rendered stills in /aim-ui/collection/ (made once from the game's own
// skin models by previews/skin-renders/), so the page draws no 3D and costs no frame time.
// The lobby and both pause menus share the same picker.
// Equip writes the same keys the old Settings > Visuals rows used (local-customization.js).
(() => {
  if (window.__aimCollection) return;
  window.__aimCollection = true;

  const folderImages = new Map();
  const placeholder = "data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='540' height='200'%3E%3Ctext x='270' y='106' font-size='20' text-anchor='middle' fill='%239aa8bc'%3EPreview pending%3C/text%3E%3C/svg%3E";
  function IMG(weapon, id) {
    if (TOP_PLAYER_PART && /^vct-202[56]-(sigil|karambit)-.+-mvp$/.test(id)) id = id.slice(0, -4); // the plain look, as in the game's icon
    if (id === "default" && iconDefaults.has(weapon)) return "/local/equipment-icons/" + weapon + ".png";
    const key = weapon + "--" + id;
    if (folderImages.has(key)) {
      if (folderImages.get(key)) return "/aim-ui/collection/" + key + ".png";
      return placeholder;
    }
    return `/aim-ui/collection/${weapon}--${id}.${(id === 'phaseguard-ghost' /* mystbloom-cards-v2: oni + mystbloom use fitted webp */ || id.startsWith('kuronami-sheriff-')) ? 'png' : 'webp'}`;
  }
  // family: skins shown as one tile with a variant picker
  const TOP_PLAYER_PART = window.__aimSkinStateParts === true; // skin-state-parts-v1, see the VCT knives below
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
        // skin-state-parts-v1: with an engine that switches parts by state rules, one entry per color: the MVP pack,
        // whose top player outline shows from the first kill (registry.json state rule). Otherwise both, as before.
        if (TOP_PLAYER_PART) return [{ id: id + "-mvp", name: "VCT 2026 Sigil", family, swatch, variant: label }];
        return [
          { id, name: "VCT 2026 Sigil", family, swatch, variant: label },
          { id: id + "-mvp", name: "VCT 2026 Sigil", family, variant: label + " MVP" }
        ];
      }),
      /* vct-2025-karambit-v1 */
      ...[["standard","Standard","#d7c295"],["cn","CN","#a72c64"],["pacific","Pacific","#1ea7b8"],["americas","Americas","#c2402a"],["emea","EMEA","#87a06a"]].flatMap(([color, label, swatch]) => {
        const family = "vct-2025-karambit";
        const id = family + "-" + color;
        if (TOP_PLAYER_PART) return [{ id: id + "-mvp", name: "VCT 2025 Karambit", family, swatch, variant: label }];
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
      { id: "prime-karambit", name: "Prime Karambit", family: "prime-karambit", swatch: "#e3b23c", variant: "Level 2", vfx: "#3d6bff" /* Prime//2.0 blade VFX (prime-karambit-fx.json idle colour) */ },
      { id: "prime-karambit-lv1", name: "Prime Karambit", family: "prime-karambit", swatch: "#d9d9de", variant: "Level 1" },
      /* kogitsune-v7 */
      { id: "kogitsune", name: "Kogitsune", family: "kogitsune", swatch: "#e8e2d6", variant: "Standard" },
      { id: "kogitsune-red", name: "Kogitsune", family: "kogitsune", swatch: "#c0313a", variant: "Red", vfx: "#ff4646" },
      { id: "kogitsune-pink", name: "Kogitsune", family: "kogitsune", swatch: "#e07aa8", variant: "Pink" },
      { id: "kogitsune-blue", name: "Kogitsune", family: "kogitsune", swatch: "#3f7fd9", variant: "Blue" },
      { id: "kogitsune-red-lv1", name: "Kogitsune", family: "kogitsune", swatch: "#c0313a", variant: "Red Lv1 (No VFX)" },
      { id: "half-life-crowbar", name: "Half Life Crowbar" },
      { id: "damascus-karambit", name: "Champions 2021 Karambit", family: "champions-2021-karambit", variant: "Normal" },
      { id: "champions-2021-karambit-mvp", name: "Champions 2021 Karambit", family: "champions-2021-karambit", variant: "MVP" },
    ] },
  ];

  // Guns without a skin of ours: the lobby icon is the plain gun. Each joins the wall only while a skin for it is installed.
  const weaponOrder = "classic shorty frenzy ghost bandit sheriff stinger spectre bucky judge bulldog guardian warden phantom vandal marshal outlaw operator ares odin melee".split(" ");
  const PLAIN = weaponOrder.filter(id => !WEAPONS.some(w => w.id === id)).map(id => {
    const label = id[0].toUpperCase() + id.slice(1);
    return { id, label, key: "es-" + id + "-skin", global: "__aim" + label + "Skin", fallback: "default", skins: [{ id: "default", name: label }] };
  });
  const iconDefaults = new Set(PLAIN.map(w => w.id));
  const stock = new Map([...WEAPONS, ...PLAIN].map(w=>[w.id,w.skins.slice()]));
  const store = window.__aimDesktop?.skins;
  // on-demand-content-v1: openVaim's own skins download like the CustomSkins ones: same tile, same buttons
  // (content-api.js). One offer per skin with all its colors and levels.
  const content = window.__aimContent?.enabled ? window.__aimContent : null;
  const contentOf = id => content?.groupOf(id);
  function contentOffers() {
    if (!content) return [];
    // more: skins of data/skins/collection.json that are not here. One takes the place of openVaim's older version of it.
    const list = new Map(), more = window.__aimMoreSkins || [], older = new Set(more.map(s => s.replaces && contentOf(s.replaces)).filter(Boolean));
    for (const w of WEAPONS) for (const s of [...stock.get(w.id), ...more.filter(s => s.weapon === w.id)]) {
      const group = contentOf(s.id);
      if (!group || here(s) || older.has(group)) continue;
      if (list.has(group)) list.get(group).variants++;
      else list.set(group, {...s,weapon:w.id,bytes:content.skin(s.id).bytes,variants:0,offer:true,builtIn:true});
    }
    return [...list.values()];
  }
  const contentManaged = () => content ? content.list("skin").filter(g => g.state === "installed").flatMap(g => g.ids.map(id => ({id,bytes:g.bytes,group:g.id}))) : [];
  let offers = contentOffers(), managed = contentManaged(), checking = false, transfer = null, warning = "", retry = false;
  let observer;
  const photos = new Map();
  const familyId = s => s.family?.startsWith("custom:") ? s.family.slice(7) : s.id;
  const size = bytes => (bytes < 1000000 ? Math.ceil(bytes / 1000) + " KB" : (bytes / 1000000).toFixed(1) + " MB");
  function setInstalled(list) {
    // on-demand-content-v1: a built-in skin whose files are not on this PC is a download (contentOffers), not a skin.
    window.__aimFolderSkins = list;
    folderImages.clear();
    for (const gun of PLAIN) {
      const at = WEAPONS.indexOf(gun), owned = [...list, ...(window.__aimMoreSkins || [])].some(s => s.weapon === gun.id && !s.sameAs);
      if (owned && at < 0) WEAPONS.push(gun); else if (!owned && at >= 0) WEAPONS.splice(at, 1);
    }
    for (const skin of window.__aimMoreSkins || []) folderImages.set(skin.weapon + "--" + skin.id,skin.hasPreview);
    WEAPONS.sort((a, b) => weaponOrder.indexOf(a.id) - weaponOrder.indexOf(b.id));
    for (const w of WEAPONS) w.skins = stock.get(w.id).filter(here);
    for (const skin of list) {
      const w = WEAPONS.find(x => x.id === skin.weapon);
      if (!w || skin.sameAs || w.skins.some(s => s.id === skin.id)) continue;
      if (skin.replaces) w.skins = w.skins.filter(s => s.id !== skin.replaces); // skin-merge.js
      folderImages.set(skin.weapon + "--" + skin.id,skin.hasPreview);
      const last = skin.family ? w.skins.findLastIndex(s => s.family === skin.family) : -1;
      w.skins.splice(last >= 0 ? last + 1 : 1, 0, skin);
    }
    // skin-dedupe-v1: an original without a family takes the family of its import, whose other colors then sit on
    // its tile, right after it.
    for (const skin of list) {
      const w = skin.adopt && WEAPONS.find(x => x.id === skin.weapon), at = w ? w.skins.findIndex(s => s.id === skin.sameAs) : -1;
      if (at < 0 || w.skins[at].family) continue;
      const own = {...w.skins[at], family: skin.family, variant: w.skins[at].variant || skin.variant, swatch: w.skins[at].swatch || skin.swatch};
      const rest = w.skins.filter((s, i) => i !== at && s.family === skin.family);
      const before = w.skins.slice(0, at).filter(s => s.family !== skin.family).length;
      w.skins = w.skins.filter((s, i) => i !== at && s.family !== skin.family);
      w.skins.splice(before, 0, own, ...rest);
    }
  }
  function here(s) {
    const content = window.__aimContent;
    if (!content?.enabled || [...stock.values()].some(list => list[0] === s)) return true; // the plain guns are core
    return !!content.groupOf(s.id) && content.skin(s.id).state === "installed";
  }
  setInstalled(window.__aimFolderSkins || []);

  async function browse(refresh=false,keepPreview=false) {
    if (!store || checking || transfer || (pauseDialog && !keepPreview)) return;
    checking = true;
    retry = false;
    warning = "";
    if (!keepPreview) render();
    try {
      const result = await store.list(refresh);
      managed = [...result.managed,...contentManaged()];
      offers = [...contentOffers(),...result.available.map(s => ({...s,offer:true}))];
      retry = result.offline || result.incomplete;
      if (retry) warning = result.offline ? "Offline. Installed skins still work." : "Some downloads are unavailable.";
    } catch {
      warning = "Could not load downloads.";
      retry = true;
    } finally {
      checking = false;
      render();
    }
  }
  // Request only visible thumbnails. Share the in-flight request between the rail and hero.
  function watchPhotos() {
    observer?.disconnect();
    if (!page?.querySelector("[data-photo]")) return;
    observer = new IntersectionObserver(entries => {
      for (const {target,isIntersecting} of entries) {
        if (!isIntersecting) continue;
        observer.unobserve(target);
        const s = offers.find(x => x.id === target.dataset.photo);
        if (!s) continue;
        if (!photos.has(s.tree)) {
          const photo = {};
          photos.set(s.tree,photo);
          photo.ready = store.preview(s.id).then(bytes => {
            if (bytes?.length) photo.url = URL.createObjectURL(new Blob([bytes],{type:"image/png"}));
          }).catch(() => photos.delete(s.tree));
        }
        const photo = photos.get(s.tree);
        photo.ready.then(() => { if (target.isConnected && photo.url) setArt(target, photo.url); });
      }
    });
    page.querySelectorAll("[data-photo]").forEach(img => observer.observe(img));
  }
  function drawProgress() {
    if (!transfer || !page) return;
    const label = page.querySelector(".vcc-st-pct");
    if (label) label.textContent = transfer.percent + "%";
    const bar = page.querySelector(".vcc-st-bar progress");
    if (bar) bar.value = transfer.percent;
    const cur = page.querySelector(".vcc-equip.is-getting"); // the skin on the stage is the one that downloads
    if (cur) {
      cur.style.setProperty("--dl", transfer.percent + "%");
      cur.querySelector("b").textContent = transfer.percent + "%";
      cur.querySelector("small").textContent = transfer.total ? `${size(transfer.done)} of ${size(transfer.total)}, click to cancel` : "Click to cancel";
    }
    const tile = page.querySelector(".vcc-s.is-getting");
    if (tile) tile.style.setProperty("--dl", transfer.percent + "%");
  }
  store?.onProgress(({id,done,total}) => {
    if (transfer?.id !== id) return;
    Object.assign(transfer,{done,total,percent:Math.floor(100*done/total)});
    drawProgress();
  });
  window.addEventListener("aim-content", ({detail}) => {
    if (transfer?.group !== detail.id || detail.kind !== "skin" || detail.state !== "downloading") return;
    Object.assign(transfer,{done:detail.done,total:detail.total,percent:content.percent(detail)});
    drawProgress();
  });
  // After a download or a delete the main process looks again: which skins are here, which level looks and pictures.
  async function freshSkins() {
    const now = await content.skins();
    if (now?.list) { window.__aimFolderSkins = now.list; window.__aimMoreSkins = now.more; window.__aimSkinLevels = now.levels; levelsById = null; }
    return window.__aimFolderSkins || [];
  }
  // Same answers as the CustomSkins calls: { list } done, { cancelled }, { error }.
  function changeContent(action,group) {
    if (action === "delete") return content.remove("skin",group).then(async r => r?.ok ? {list:await freshSkins()} : r);
    return new Promise(resolve => {
      const check = ({detail}) => {
        if (detail.kind !== "skin" || detail.id !== group || ["queued","downloading"].includes(detail.state)) return;
        window.removeEventListener("aim-content",check);
        resolve(detail.state === "installed" ? freshSkins().then(list => ({list})) : detail.state === "error" ? {error:detail.error} : {cancelled:true});
      };
      window.addEventListener("aim-content",check);
      content.download("skin",group);
    });
  }
  // skin-delete-inline-v1 (18 Dec 2026): Delete asks on the button itself (second click within 3 s), no Windows pop-up.
  let armedDelete = null, armedTimer = 0;
  function disarmDelete() { clearTimeout(armedTimer); armedDelete = null; }
  function armDelete(w) {
    const s = w.skins.find(x=>x.id === state.preview);
    if (!s || !store || checking || transfer || pauseDialog) return;
    const id = familyId(s);
    if (armedDelete === id) { disarmDelete(); return changeSkin(w,"delete"); }
    disarmDelete();
    armedDelete = id;
    armedTimer = setTimeout(() => { armedDelete = null; render(); }, 3000);
    render();
  }
  async function changeSkin(w,action) {
    if (!store || checking || transfer || pauseDialog) return;
    const s = (action === "download" ? offers : w.skins).find(x=>x.id === state.preview);
    if (!s) return;
    const id = familyId(s), group = contentOf(s.id), same = x => x && (group ? contentOf(x.id) === group : familyId(x) === id);
    transfer = {id,action,name:s.name,percent:0,group};
    warning = "";
    render();
    let refresh = false;
    try {
      const result = group ? await changeContent(action,group) : await store[action](id);
      if (result?.cancelled) return;
      if (!result?.list) throw Error(result?.error || "Could not change this skin.");
      if (action === "delete") {
        const selected = w.skins.find(item=>item.id === equipped(w));
        if (same(selected)) equip(w,stock.get(w.id)[0].id);
        try { localStorage.removeItem(variantKey("custom:"+id)); } catch {}
      }
      setInstalled(result.list);
      offers = offers.filter(o=>!same(o));
      if (action === "delete") managed = managed.filter(item=>group ? item.group !== group : item.id !== id);
      if (group && action === "delete") { offers = [...contentOffers(),...offers.filter(o=>!o.builtIn)]; state.preview = offers.find(same)?.id ?? state.preview; }
      if (state.weapon === w.id && (state.preview === id || state.preview?.startsWith(id+"--"))) state.preview = id;
      refresh = true;
    } catch (error) {
      warning = error.message || "Skin change failed. Try again.";
    } finally {
      transfer = null;
      if (refresh) {
        await browse(false,true);
        reveal();
      } else render();
    }
  }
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
    const alias = id => window.__aimSkinAlias?.(w.id,id) ?? id; // skin-merge.js
    v = alias(v);
    if (w.skins.some((s) => s.id === v)) return v;
    // Native starts with the stock Phantom; the Web catalog's legacy default is BlastX.
    if (w.id === "phantom" && nativeCollection()) return "default";
    return alias(w.fallback);
  };
  const variantKey = family => "es-variant-" + family;
  function remembered(group) {
    if (!group[0].family?.startsWith("custom:")) return;
    try {
      const saved = localStorage.getItem(variantKey(group[0].family));
      return group.find(s => s.id === saved);
    } catch {}
  }
  // skin-favorites-v1 (21 Dec 2026): favorites work like VALORANT's: a star per skin (the whole family, every
  // chroma and level), kept in its own key and never tied to equip. Favorite A, equip B: A stays a favorite.
  const FAV_KEY = "es-skin-favorites";
  const favId = (w, s) => w.id + ":" + (s.family || s.id);
  let favs = null;
  const favSet = () => {
    if (favs) return favs;
    try { const v = JSON.parse(localStorage.getItem(FAV_KEY) || "[]"); favs = new Set(Array.isArray(v) ? v.filter(x => typeof x === "string") : []); }
    catch { favs = new Set(); }
    // skin-dedupe-v1: a favorite follows its skin to the tile that shows it now (skin-merge.js). The old key stays,
    // so the favorite comes back if the other version takes over again.
    const before = favs.size;
    for (const s of window.__aimFolderSkins || []) {
      const from = s.adopt ? s.sameAs : s.wasFamily, to = s.family;
      if (from && to && from !== to && favs.has(s.weapon + ":" + from)) favs.add(s.weapon + ":" + to);
    }
    if (favs.size !== before) try { localStorage.setItem(FAV_KEY, JSON.stringify([...favs])); } catch {}
    return favs;
  };
  const isFav = (w, s) => !!s && !s.offer && favSet().has(favId(w, s));
  function toggleFav(w, s) {
    if (!s || s.offer) return false;
    const set = favSet(), id = favId(w, s), on = !set.has(id);
    if (on) set.add(id); else set.delete(id);
    try { localStorage.setItem(FAV_KEY, JSON.stringify([...set])); } catch {}
    dispatchEvent(new CustomEvent("aim-skin-favorite", { detail: { weapon: w.id, skin: s.family || s.id, on } }));
    return on;
  }
  addEventListener("storage", e => { if (e.key === FAV_KEY) favs = null; });
  window.__aimSkinFavorites = { isFavorite: (weapon, skin) => { const w = WEAPONS.find(x => x.id === weapon), s = w?.skins.find(x => x.id === skin); return !!(w && isFav(w, s)); } };

  let audioSoon = 0;
  function equip(w, id) {
    const family = w.skins.find(s => s.id === id)?.family;
    if (family?.startsWith("custom:")) {
      try { localStorage.setItem(variantKey(family), id); } catch {}
    }
    if (w.id === "vandal" && /^prelude-vandal(-|$)/.test(id)) {
      try { localStorage.setItem(PRELUDE_CHROMA, id.slice("prelude-vandal-".length) || "standard"); } catch {}
      id = "prelude-vandal";
    }
    try { localStorage.setItem(w.key, id); } catch {}
    window[w.global] = id;
    clearTimeout(audioSoon); audioSoon = setTimeout(() => { try { window.__aimPrepareSkinAudio?.(); } catch {} }, 120); // once, after the click has been drawn: a set or a shuffle equips many
    dispatchEvent(new CustomEvent("aim-skin-change", { detail: { weapon: w.id, skin: id } }));
  }

  // ---------------------------------------------------------------------------------------------------------------
  // vc-collection-r12 (21 Dec 2026): the Collection as openVaim's own weapon wall.
  // Overview: the whole loadout on three lit rails, every weapon at a size that follows its length, the light in the
  // skin's colour; finishes switch right there, loadouts are saved and applied, guns without skins are one quiet line.
  // Weapon page: the render over a slanted plane of its colour, levels and finishes always visible, compare two skins,
  // the rest of the set, and under it a reel with every skin as its full render (virtual: only the cells on screen exist).
  // One tab per weapon plus "All skins". Buddies: buddy-collection.js draws into .vcc-bud.
  // The render flies between the wall and the stage as one picture (transform only, re-measured each frame).
  // Esc steps back one level: inspect > compare > filters > weapon/buddies > overview > where you came from.
  // Equip keys, downloads, delete and the in-round swap are unchanged.
  // ---------------------------------------------------------------------------------------------------------------
  const CATEGORIES = [
    { key: "sidearms", label: "Sidearms", guns: [["classic", "Classic"], ["shorty", "Shorty"], ["frenzy", "Frenzy"], ["ghost", "Ghost"], ["bandit", "Bandit"], ["sheriff", "Sheriff"]] },
    { key: "smgs", label: "SMGs", guns: [["stinger", "Stinger"], ["spectre", "Spectre"]] },
    { key: "shotguns", label: "Shotguns", guns: [["bucky", "Bucky"], ["judge", "Judge"]] },
    { key: "rifles", label: "Rifles", guns: [["bulldog", "Bulldog"], ["guardian", "Guardian"], ["warden", "Warden"], ["phantom", "Phantom"], ["vandal", "Vandal"]] },
    { key: "snipers", label: "Sniper rifles", guns: [["marshal", "Marshal"], ["outlaw", "Outlaw"], ["operator", "Operator"]] },
    { key: "mgs", label: "Machine guns", guns: [["ares", "Ares"], ["odin", "Odin"]] },
    { key: "melee", label: "Melee", guns: [["melee", "Melee"]] },
  ];
  const BUDDY_GUNS = new Set(["ghost", "sheriff", "vandal", "phantom", "guardian", "operator", "warden"]);
  const esc = v => String(v ?? "").replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
  const SVG = {
    back: '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M17 10H4M9 4.5 3.5 10 9 15.5" fill="none" stroke="currentColor" stroke-width="2"/></svg>',
    search: '<svg viewBox="0 0 20 20" aria-hidden="true"><circle cx="8.5" cy="8.5" r="5.5" fill="none" stroke="currentColor" stroke-width="1.8"/><path d="m12.6 12.6 4.6 4.6" stroke="currentColor" stroke-width="1.8"/></svg>',
    shuffle: '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M2 5.5h3.5l8 9H18M2 14.5h3.5l2.6-3M11 8.4l2.5-2.9H18M15.5 3 18 5.5 15.5 8M15.5 12 18 14.5 15.5 17" fill="none" stroke="currentColor" stroke-width="1.7"/></svg>',
    inspect: '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M6 3.5v13l11-6.5Z" fill="currentColor"/></svg>',
    star: '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="m10 1.8 2.5 5.3 5.8.7-4.3 4 1.1 5.7L10 14.7l-5.1 2.8L6 11.8l-4.3-4 5.8-.7Z" fill="currentColor"/></svg>',
    // the favorite star (VALORANT's five points): outline off, solid on (collection.css swaps the fill)
    fav: '<svg class="vcc-fav-ico" viewBox="0 0 24 24" aria-hidden="true"><path class="vcc-fav-fill" d="M12 1.9 14.76 9.1 22.46 9.5 16.47 14.35 18.47 21.8 12 17.6 5.53 21.8 7.53 14.35 1.54 9.5 9.24 9.1Z"/><path class="vcc-fav-line" d="M12 1.9 14.76 9.1 22.46 9.5 16.47 14.35 18.47 21.8 12 17.6 5.53 21.8 7.53 14.35 1.54 9.5 9.24 9.1Z"/></svg>',
    lock: '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M6 9V6.5a4 4 0 0 1 8 0V9" fill="none" stroke="currentColor" stroke-width="1.8"/><rect x="4" y="9" width="12" height="9" fill="currentColor"/></svg>',
    down: '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M10 2.5v10M5.5 8.5 10 13l4.5-4.5M3 17h14" fill="none" stroke="currentColor" stroke-width="1.9"/></svg>',
    equip: '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M10 1.5 18.5 10 10 18.5 1.5 10Z" fill="none" stroke="currentColor" stroke-width="1.6"/><path d="m6.8 10.3 2.2 2.2 4.4-4.6" fill="none" stroke="currentColor" stroke-width="1.8"/></svg>',
    check: '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="m3.5 10.5 4 4 9-9" fill="none" stroke="currentColor" stroke-width="2.6"/></svg>',
  };
  // Shared icon set (vc-ui/icons.js) when it is loaded, else the local glyph.
  const ICON = name => {
    try {
      const v = typeof window.__vcIcon === "function" ? window.__vcIcon(name) : null;
      if (typeof v === "string" && v.includes("<svg")) return v;
      if (v && typeof v.outerHTML === "string") return v.outerHTML;
    } catch {}
    return SVG[name] || "";
  };

  // The levels of a skin, from what its variants are called ("Level 1", "Lv1 (No VFX)", "...-lv1"): openVaim keeps
  // lower levels as variants of the family. A family without such variants has one level.
  const levelOf = s => {
    const m = /\blevel\s*(\d)\b|\blv\s*(\d)\b/i.exec(s.variant || "") || /-(?:lv|level-)(\d)$/i.exec(s.id);
    return m ? Number(m[1] || m[2]) : 0;
  };
  // skin-levels-v1: the game's own upgrade levels (native/data/skins/levels.json). The choice per skin is kept in
  // "es-skin-levels" as {family: level}, which host_settings.cpp reads; a skin without an entry plays its highest
  // level. As in VALORANT every colour but the first needs the highest level; nothing is locked here, picking a
  // lower level shows the first colour and picking a colour plays the highest level.
  const LEVELS_KEY = "es-skin-levels";
  let levelsById = null;
  function chosenLevels() {
    try { const v = JSON.parse(localStorage.getItem(LEVELS_KEY)); return v && typeof v === "object" && !Array.isArray(v) ? v : {}; } catch { return {}; }
  }
  // picking a level only previews it (state.lv); Equip keeps it. `have` = the level that is kept, `na` = the game gives
  // this level its own look and that look is not on this PC, so it can be looked up but not equipped.
  const levelIn = (e, n) => (Number.isInteger(n) && n >= 1 && n < e.levels.length ? n : e.levels.length);
  const levelEntry = id => (levelsById ||= new Map((window.__aimSkinLevels || []).flatMap(e => e.ids.map(id => [id, e])))).get(id);
  // level-looks-v1: the first colour at its previewed or chosen level; its picture only when that level has another look.
  function shownLevel(id) {
    const e = levelEntry(id);
    if (!e?.base.includes(id)) return null;
    const n = levelIn(e, state.lv?.family === e.family ? state.lv.n : Number(chosenLevels()[e.family]));
    return { n, pic: e.levels[n - 1].pic };
  }
  function levelPic(weapon, id) {
    const pic = shownLevel(id)?.pic;
    return pic ? "/aim-ui/collection/" + weapon + "--" + pic + ".png" : null;
  }
  function upgradesOf(cur, fam) {
    const e = !cur.offer && !fam.levels.length && levelEntry(cur.id);
    if (!e || e.levels.length < 2) return null;
    const max = e.levels.length, isBase = e.base.includes(cur.id), have = isBase ? levelIn(e, Number(chosenLevels()[e.family])) : max;
    const base = isBase ? cur : fam.members.find(s => e.base.includes(s.id)), n = isBase && state.lv?.family === e.family ? levelIn(e, state.lv.n) : have;
    return { ...e, max, isBase, baseId: base?.id, have, n, na: n !== have && levelMissing(e, n) };
  }
  const levelMissing = (e, n) => n < e.levels.length && !!e.levels[n - 1].otherLook && !e.levels[n - 1].pic;
  function pickLevel(w, n) {
    const cur = w.skins.find(s => s.id === state.preview), up = cur && upgradesOf(cur, familyOf(w, cur));
    if (!up) return;
    if (n < up.max && up.baseId) state.preview = up.baseId;
    state.lv = { family: up.family, n };
  }
  // Equip: the previewed level becomes the level this skin plays at. true = it changed.
  function keepLevel(w, id) {
    const cur = w.skins.find(s => s.id === id), up = cur && upgradesOf(cur, familyOf(w, cur));
    state.lv = null;
    if (!up?.isBase || up.n === up.have) return false;
    const all = chosenLevels();
    if (up.n >= up.max) delete all[up.family]; else all[up.family] = up.n;
    try { localStorage.setItem(LEVELS_KEY, JSON.stringify(all)); } catch {}
    return true;
  }
  const upgradeRow = (up, icon = () => "") => `<div class="vcc-block"><span class="vcc-lab">Levels</span>
      <div class="vcc-rungs" role="radiogroup" aria-label="Level">${up.levels.map((l, i) => `<button type="button" role="radio" aria-checked="${i + 1 === up.n}" class="${i < up.n ? "is-lit" : ""}${i + 1 === up.n ? " is-cur" : ""}${i + 1 !== up.have && levelMissing(up, i + 1) ? " is-na" : ""}" data-level="${i + 1}" aria-label="Level ${i + 1}, ${esc(l.label)}"><b>${i + 1}</b><i>${icon(l.label)}</i><span>${esc(l.label)}</span></button>`).join("")}</div></div>`;
  function familyOf(w, cur) {
    if (!cur.family) return { chromas: [], levels: [], members: [cur] };
    const members = w.skins.filter(s => s.family === cur.family);
    const levels = members.filter(levelOf);
    const chromas = members.filter(s => !levelOf(s));
    // a family made only of levels ("Level 1", "Level 2"): its highest level is the finished skin, not one more node
    if (!chromas.length && levels.length > 1) {
      const top = levels.reduce((a, b) => levelOf(b) > levelOf(a) ? b : a);
      levels.splice(levels.indexOf(top), 1); chromas.push(top);
    }
    return { chromas, levels, members };
  }

  // Per-skin tint for the backdrop: the variant swatch, else the render's own colour (one 24x10 read, cached).
  const tints = new Map();
  function tintOf(src, done) {
    if (tints.has(src)) return done(tints.get(src));
    const img = new Image();
    img.decoding = "async";
    const read = () => { // after decode(): drawing an undecoded picture would decode it on the main thread
      let tint = null;
      try {
        const c = document.createElement("canvas");
        c.width = 24; c.height = 10;
        const g = c.getContext("2d", { willReadFrequently: true });
        g.drawImage(img, 0, 0, 24, 10);
        const d = g.getImageData(0, 0, 24, 10).data;
        // the strongest colour family of the render, not its average (gold + violet would average to brown)
        const bins = Array.from({ length: 13 }, () => [0, 0, 0, 0]);
        for (let i = 0; i < d.length; i += 4) {
          if (d[i + 3] < 120) continue;
          const mx = Math.max(d[i], d[i + 1], d[i + 2]), df = mx - Math.min(d[i], d[i + 1], d[i + 2]);
          const h = df < 38 ? 12 : Math.floor(((60 * (mx === d[i] ? (d[i + 1] - d[i + 2]) / df + 6 : mx === d[i + 1] ? (d[i + 2] - d[i]) / df + 2 : (d[i] - d[i + 1]) / df + 4) + 15) % 360) / 30), wgt = h === 12 ? .12 : (df / 255) * (df / 255);
          const bin = bins[h]; bin[0] += d[i] * wgt; bin[1] += d[i + 1] * wgt; bin[2] += d[i + 2] * wgt; bin[3] += wgt;
        }
        const colors = bins.slice(0, 12).sort((x, y) => y[3] - x[3])[0], best = colors[3] > .35 ? colors : bins[12][3] ? bins[12] : colors;
        // a dark finish still throws a readable light: lift its colour, keep its hue
        const lift = best === colors ? Math.max(1, 168 * best[3] / Math.max(1, ...best.slice(0, 3))) : 1;
        if (best[3]) tint = `rgb(${best.slice(0, 3).map(v => Math.min(255, Math.round(v * lift / best[3]))).join()})`;
      } catch {}
      tints.set(src, tint);
      done(tint);
    };
    img.src = src;
    img.decode().then(read, () => { tints.set(src, null); done(null); });
  }

  const motionOff = () => document.documentElement.getAttribute("data-vc-motion") === "off" || matchMedia("(prefers-reduced-motion: reduce)").matches;

  let page = null, tabButton = null, deactivated = null;
  const state = { view: "overview", weapon: "vandal", preview: null, query: "", inspect: false, from: "overview", scope: "vandal", favOnly: false, kind: "", tier: "", hue: "", sort: "", cmp: null, trySkin: null };

  let pauseDialog = null, pauseButton = null, busy = false, held = "";
  const engine = () => window.__aimDrillPreparation?.engine;
  const statusLine = () => page?.querySelector(".vcc-note");
  const nativePaused = () => window.__aimNativeEngine?.engine === engine() && window.__aimNativeEngine?.state?.() === "paused";
  const nativeCollection = () => {
    try {
      return nativePaused() || (!engine() && !!window.__aimDesktop?.native && localStorage.getItem("aim-3d-engine-v1") === "native");
    } catch { return false; }
  };

  function mountPause() {
    for (const menu of document.querySelectorAll(".al-pause-acts, .al-pause-lite-acts")) {
      if (menu.querySelector(".es-change-skin")) continue;
      const resume = menu.querySelector(".al-pause-act.is-primary");
      if (!resume) continue;
      const button = document.createElement("button");
      button.type = "button";
      button.className = "al-pause-act es-change-skin";
      button.append("Change skin");
      const worn = document.createElement("span"); worn.className = "es-skin-now"; button.append(worn);
      paintWorn(button);
      button.addEventListener("click", async () => {
        const game = engine();
        if (!game?.skinWeapon || busy || pauseDialog) return;
        const current = await game.skinWeapon().catch(() => null);
        const nativePause = nativePaused();
        if ((!current && !nativePause) || !button.isConnected || document.pointerLockElement || pauseDialog) return;
        close(true);
        pauseButton = button; held = current;
        pauseDialog = document.createElement("dialog");
        pauseDialog.className = "es-round-collection vcc-dialog";
        pauseDialog.setAttribute("aria-label", "Change skin"); pauseDialog.tabIndex = -1; pauseDialog.style.outline = "none";
        pauseDialog.addEventListener("cancel", e => { e.preventDefault(); if (!busy) back(); });
        document.body.append(pauseDialog);
        // the whole Loadout wall, with the gun in your hands marked; a weapon's page is one click deeper
        state.weapon = WEAPONS.some(w => w.id === current) ? current : "vandal"; state.preview = null;
        open();
        pauseDialog.showModal();
        pauseDialog.focus({ preventScroll: true }); // not the Back arrow: Enter must not close the wall right away
      });
      resume.after(button);
    }
  }

  // the pause row shows what the gun in your hands wears now
  async function paintWorn(button) {
    const id = await engine()?.skinWeapon?.().catch(() => null), w = WEAPONS.find(x => x.id === id), host = button.querySelector(".es-skin-now");
    if (!host) return;
    if (!w) { host.replaceChildren(); return; }
    const s = w.skins.find(x => x.id === equipped(w)) || w.skins[0], img = new Image(), name = document.createElement("span");
    img.alt = ""; img.decoding = "async"; img.onerror = () => img.remove(); img.src = srcOf(w, s);
    name.textContent = s.id === w.skins[0].id ? "Standard " + w.label : s.name;
    host.replaceChildren(name, img);
  }

  // Loadouts, shuffle and sets from the pause menu: same all-or-nothing rule as one skin.
  async function wearInRound(set, text) {
    const game = engine(), before = wearing(), dialog = pauseDialog;
    if (!game || busy) return;
    busy = true; page.inert = true;
    try {
      wear(set);
      // Nothing in hand yet (held is null): the round reads the loadout when it resumes.
      const [ok] = await Promise.all([held ? game.refreshSkin(held) : true, window.__aimPrepareSkinAudio?.()]);
      if (!ok) throw new Error("Round changed during skin selection");
    } catch (error) {
      wear(before); text = "Couldn't load these skins. Your previous loadout is restored."; before.failed = true;
      if (held && engine() === game) await game.refreshSkin(held).catch(() => {});
      console.warn("Collection swap", error);
    } finally { busy = false; }
    if (!page || dialog !== pauseDialog) return;
    page.inert = false;
    render();
    if (state.view === "overview") intro(page.querySelector(".vcc-scene"), "is-relight", 1100);
    toast(text, before.failed ? null : () => wearInRound(before, "Previous loadout restored"));
  }

  async function applyInRound(w, id) {
    const game = engine(), previous = equipped(w), dialog = pauseDialog;
    if (!game || busy || previous === id) return;
    busy = true;
    page.inert = true;
    const note = statusLine();
    const wait = [...page.querySelectorAll(".vcc-equip.is-wear")].find(b => b.dataset.cmpEquip === id) || page.querySelector(".vcc-act .vcc-equip");
    wait?.setAttribute("aria-busy", "true");
    if (note) note.textContent = "Loading skin…";
    try {
      equip(w, id);
      const [ok] = await Promise.all([game.refreshSkin(w.id), window.__aimPrepareSkinAudio?.()]);
      if (!ok) throw new Error("Round changed during skin selection");
      if (dialog === pauseDialog) {
        render();
        if (state.view === "detail") { intro(wait, "is-done", 900); intro(page.querySelector(".vcc-stage"), "is-equip", 1000); }
        const n = statusLine();
        const said = nativePaused() ? "Selected" : w.skins.find(s => s.id === id).name + " equipped · Resume to play";
        if (state.view === "overview") toast(said); else if (n) n.textContent = said;
      }
    } catch (error) {
      equip(w, previous);
      if (engine() === game) await game.refreshSkin(w.id).catch(() => {});
      render();
      const n = statusLine();
      const said = "Couldn't load this skin. Your previous selection is restored.";
      if (state.view === "overview") toast(said); else if (n) n.textContent = said;
      console.warn("Collection swap", error);
    } finally {
      busy = false;
      if (page && dialog === pauseDialog) {
        page.inert = false;
        for (const b of page.querySelectorAll(".vcc-equip[aria-busy]")) b.removeAttribute("aria-busy");
        page.querySelector(".vcc-pause")?.focus();
      }
    }
  }

  function tiles(w) {
    // one tile per family; a family tile shows the equipped or first variant
    const out = [], seen = new Map();
    for (const s of w.skins) {
      if (!s.family) { out.push([s]); continue; }
      if (!seen.has(s.family)) { const group = []; seen.set(s.family, group); out.push(group); }
      seen.get(s.family).push(s);
    }
    if (!pauseDialog) {
      const downloads = offers.filter(s => s.weapon === w.id && !w.skins.some(x => x.id === s.id));
      out.splice(1, 0, ...downloads.map(s => [s]));
    }
    return out;
  }
  const srcOf = (w, s) => s.offer && !s.builtIn ? (photos.get(s.tree)?.url || placeholder) : levelPic(w.id, s.id) || IMG(w.id, s.id);
  // big-pictures-v1: everything drawn large (the stage, the wall, compare, inspect, the buddy preview) asks artOf, the
  // only place that knows a skin's sharpest picture: largePath gives its address or "", a missing file falls back to
  // srcOf by itself. Lists and thumbnails keep srcOf.
  const largePath = (w, s) => s.large || (s.offer && !s.builtIn ? "" : `/aim-ui/collection/large/${w.id}--${s.id}${levelPic(w.id, s.id) ? "--l" + shownLevel(s.id).n : ""}.webp`); // collection-large-v1: --lN is a level with its own look
  const smallOf = new Map(), noLarge = new Set(); // large address -> today's picture; large addresses that failed
  const artOf = (w, s) => {
    const small = srcOf(w, s), large = largePath(w, s);
    if (!large || noLarge.has(large)) return small;
    smallOf.set(large, small);
    return large;
  };
  // No picture is drawn past MAX_UP screen pixels per picture pixel: srcset tells the browser how dense the file is, and
  // object-fit: scale-down (collection.css) then stops at that size instead of blowing a thumbnail up.
  const MAX_UP = 1.25;
  const setOfSrc = src => /^(?:data:|$)|[\s,]/.test(src) ? "" : `${src} 1000w`; // density = 1000 / sizes, whatever the file's real width
  const artSizes = () => Math.round(1000 * MAX_UP / (window.devicePixelRatio || 1)) + "px";
  const artAttrs = src => { const set = setOfSrc(src); return `src="${esc(src)}"${set ? ` srcset="${esc(set)}" sizes="${artSizes()}"` : ""}`; };
  function setArt(img, src) {
    const set = setOfSrc(src);
    if (set) { img.sizes = artSizes(); img.srcset = set; } else img.removeAttribute("srcset");
    img.src = src;
  }
  // a large picture that is not there: today's picture takes its place and the address is not asked again
  function smallInstead(img) {
    const src = img.getAttribute("src"), small = smallOf.get(src);
    if (!small || small === src) return false;
    noLarge.add(src);
    if (shownSrc === src) shownSrc = small;
    setArt(img, small);
    return true;
  }
  // a thumbnail cut to the gun's outline (downloads, packs), unlike the framed renders with air around the gun
  const isTight = (w, s) => !!((s.offer && !s.builtIn) || folderImages.has(w.id + "--" + s.id) || /\.png$/.test(srcOf(w, s)));
  window.__aimCollectionPic = { set: setArt, attrs: artAttrs };
  // The equipped skin's render of a gun (buddy-collection.js draws its gun tiles with it; big = its large preview).
  window.__aimCollectionArt = (id, skin, big) => { const w = WEAPONS.find(x => x.id === id); if (!w) return ""; if (skin === "stock") return IMG(w.id, w.skins[0].id); const on = equipped(w); return (big ? artOf : srcOf)(w, (skin && w.skins.find(x => x.id === skin)) || w.skins.find(x => x.id === on) || w.skins[0]); };
  window.__aimCollectionHas = id => WEAPONS.some(x => x.id === id);
  window.__aimSkinName = (id, skin) => WEAPONS.find(x => x.id === id)?.skins.find(x => x.id === skin)?.name || "";
  // run-look-v1 (22 Dec 2026): Watch on a leaderboard (leaderboards.js) asks for the skin of someone's run.
  // state: here | offer (get() downloads it) | gone (not here, no download). id: what to equip, null = the plain gun.
  const words = id => String(id).replace(/--/g, "-").split(/[-_]/).filter(Boolean).map(x => x[0].toUpperCase() + x.slice(1)).join(" ");
  window.__aimSkinFind = async (gun, skin) => {
    const w = WEAPONS.find(x => x.id === gun), label = w?.label || words(gun);
    const full = name => w?.id === "melee" || name.toLowerCase().includes(gun) ? name : name + " " + label;
    if (!skin || !w || skin === w.skins[0].id) return { state: "here", gun, id: null, name: label, art: w ? IMG(w.id, stock.get(w.id)[0].id) : "" };
    const id = () => { const to = window.__aimSkinAlias?.(w.id, skin) ?? skin; return w.skins.find(s => s.id === to || s.id === skin); };
    const built = stock.get(w.id).find(s => s.id === skin) || (window.__aimMoreSkins || []).find(s => s.id === skin && s.weapon === w.id), content = window.__aimContent; // content-api.js, when this build has it
    const missing = !!built && !!content?.enabled && content.skin(skin).state !== "installed", mine = id();
    if (mine && !(missing && mine.id === skin)) return { state: "here", gun, id: mine.id, name: full(mine.name), art: srcOf(w, mine) };
    const after = (list, base) => { setInstalled(list); offers = offers.filter(o => o.id !== base); return id() ? { ok: true, id: id().id } : { error: "The download does not have this color." }; };
    if (missing) {
      return { state: "offer", gun, id: skin, name: full(built.name), bytes: content.skin(skin).bytes, art: IMG(w.id, skin), cancel: () => content.cancel("skin", skin),
        get: report => new Promise(resolve => {
          const check = () => {
            const s = content.skin(skin);
            if (s.state === "queued" || s.state === "downloading") return report(content.percent(s));
            window.removeEventListener("aim-content", check);
            resolve(s.state === "installed" ? freshSkins().then(list => after(list, skin)) : s.state === "error" ? { error: s.error || "The download failed." } : { cancelled: true });
          };
          Promise.resolve(content.download("skin", skin)).then(() => { window.addEventListener("aim-content", check); if (content.skin(skin).state !== "missing") check(); }, error => resolve({ error: error.message }));
        }) };
    }
    const base = skin.split("--")[0];
    let offer = null;
    try { offer = (await store?.list())?.available.find(s => s.id === base && s.weapon === w.id); } catch {}
    if (!offer) return { state: "gone", gun, id: skin, name: full(built?.name || words(skin)) };
    let art = "";
    if (offer.hasPreview) try { const bytes = await store.preview(base); if (bytes?.length) art = URL.createObjectURL(new Blob([bytes], { type: "image/png" })); } catch {}
    return { state: "offer", gun, id: skin, name: full(offer.name), bytes: offer.bytes, art, cancel: () => store.cancel(base),
      get: async report => {
        if (transfer || checking) return { error: "Another skin is downloading. Try again when it is done." };
        transfer = { id: base, action: "download", name: offer.name, percent: 0 };
        const stop = store.onProgress(p => { if (p.id === base) report(Math.floor(100 * p.done / p.total)); });
        try {
          const r = await store.download(base);
          return r?.list ? after(r.list, base) : r?.cancelled ? { cancelled: true } : { error: r?.error || "The download failed." };
        } catch (error) { return { error: error.message }; }
        finally { stop(); transfer = null; if (page) render(); }
      } };
  };

  // ---------- shared element flight (tile <-> stage) ----------
  const bez = (x1, y1, x2, y2) => {
    const cx = 3 * x1, bx = 3 * (x2 - x1) - cx, ax = 1 - cx - bx, cy = 3 * y1, by = 3 * (y2 - y1) - cy, ay = 1 - cy - by;
    const sx = t => ((ax * t + bx) * t + cx) * t, sy = t => ((ay * t + by) * t + cy) * t, dx = t => (3 * ax * t + 2 * bx) * t + cx;
    return x => {
      if (x <= 0) return 0; if (x >= 1) return 1;
      let t = x;
      for (let i = 0; i < 8; i++) { const e = sx(t) - x, d = dx(t); if (Math.abs(e) < 1e-5 || Math.abs(d) < 1e-6) break; t -= e / d; }
      return sy(Math.min(1, Math.max(0, t)));
    };
  };
  const EASE_FLY = bez(.65, 0, .2, 1);
  // Where an <img> draws its picture now (object-fit: contain), in viewport px.
  function drawn(img, aspect, cap) {
    if (!img?.isConnected) return null;
    const r = img.getBoundingClientRect();
    if (!r.width || !r.height) return null;
    const a = img.naturalWidth && img.naturalHeight ? img.naturalWidth / img.naturalHeight : aspect || 0;
    if (!a) return { left: r.left, top: r.top, width: r.width, height: r.height };
    const max = getComputedStyle(img).objectFit === "scale-down" ? (img.naturalWidth || cap || Infinity) * (r.width / (img.offsetWidth || r.width)) : Infinity;
    const wd = Math.min(r.width, r.height * a, max), ht = wd / a;
    return { left: r.left + (r.width - wd) / 2, top: r.top + (r.height - ht) / 2, width: wd, height: ht };
  }
  let flight = null;
  function fly({ src, toSrc, from, to, ms, land, out }) {
    flight?.();
    const first = to();
    if (!from || !first || motionOff()) { land(); return; }
    const big = first.width > from.width ? first : from;
    const g = document.createElement("div");
    g.className = "vcc-ghost" + (out ? " is-out" : "");
    g.setAttribute("aria-hidden", "true");
    Object.assign(g.style, { width: big.width + "px", height: big.height + "px" });
    const layer = s => { const i = document.createElement("img"); i.alt = ""; i.decoding = "sync"; i.src = s; g.append(i); return i; };
    layer(src);
    const swap = toSrc && toSrc !== src ? layer(toSrc) : null;
    if (swap) swap.style.opacity = "0";
    const streak = document.createElement("i");
    g.append(streak);
    const put = (b, lift) => { g.style.transform = `translate3d(${b.left}px,${b.top - lift}px,0) scale(${b.width / big.width})`; };
    put(from, 0);
    document.body.append(g);
    const t0 = performance.now();
    let raf = 0, done = false;
    const timer = setTimeout(() => finish(), ms + 600);
    function finish() {
      if (done) return;
      done = true; flight = null;
      cancelAnimationFrame(raf); clearTimeout(timer);
      try { land(); } catch {}
      g.remove();
    }
    const step = now => {
      if (done) return;
      const p = Math.min(1, (now - t0) / ms), dest = to();
      if (!dest || p >= 1) return finish();
      const e = EASE_FLY(p), l = (a, b) => a + (b - a) * e;
      put({ left: l(from.left, dest.left), top: l(from.top, dest.top), width: l(from.width, dest.width) }, Math.sin(Math.PI * e) * Math.min(30, Math.abs(dest.top - from.top) * .1 + 10));
      g.style.setProperty("--p", e.toFixed(3));
      if (swap) swap.style.opacity = String(Math.min(1, Math.max(0, (e - .3) / .45)));
      raf = requestAnimationFrame(step);
    };
    raf = requestAnimationFrame(step);
    flight = finish;
  }

  // ---------- one-shot choreography ----------
  // Nothing of a screen shows before its art is decoded (max 900 ms); then the class starts one staggered entrance.
  // Dropped when the page closed or the user went elsewhere meanwhile (window.__vcNav token).
  let revealTok = 0;
  function whenDrawn(imgs, max, done) {
    const p = page, tok = ++revealTok, nav = window.__vcNav?.token?.() ?? 0;
    const pending = imgs.filter(i => i.getAttribute("src") && !(i.complete && i.naturalWidth));
    const run = () => { if (tok === revealTok && page === p) done((window.__vcNav?.token?.() ?? 0) === nav); };
    if (!pending.length || motionOff()) return run();
    Promise.race([Promise.all(pending.map(i => i.decode().catch(() => {}))), new Promise(r => setTimeout(r, max))]).then(run);
  }
  function revealOverview() {
    page.classList.add("is-wait");
    whenDrawn([...page.querySelectorAll(".vcc-b-img")], 900, same => { page.classList.remove("is-wait"); if (same) intro(page, "is-intro", 1900); });
  }
  function reelIn() {
    page.classList.add("is-wait-reel");
    whenDrawn([...page.querySelectorAll(".vcc-track img")], 700, () => { page.classList.remove("is-wait-reel"); intro(page.querySelector(".vcc-track"), "is-in", 1100); });
  }
  function intro(el, cls, ms) {
    if (!el) return;
    if (el === page) for (const c of ["is-intro", "is-enter", "is-back", "is-return"]) el.classList.remove(c);
    el.classList.remove(cls);
    if (motionOff()) return;
    void el.offsetWidth;
    el.classList.add(cls);
    clearTimeout(el._vccT?.[cls]);
    (el._vccT ||= {})[cls] = setTimeout(() => el.classList.remove(cls), ms);
  }

  // ---------- the catalogue: one entry per skin (its whole family), with what the filters and the sets need ----------
  // Tiers and what a skin has come from the game's own level data (native/data/skins/levels.json); a skin without an
  // entry simply shows none.
  const TIERS = { Select: "#5a9fe2", Deluxe: "#1fa88f", Premium: "#d1548d", Exclusive: "#f5955b", Ultra: "#fad663" };
  const TIER_ORDER = Object.keys(TIERS);
  const HUES = [["red", "Red", "#d8323f"], ["orange", "Orange", "#ee7a30"], ["yellow", "Gold", "#f0bd2f"], ["green", "Green", "#49b85c"], ["cyan", "Teal", "#27bfb4"], ["blue", "Blue", "#3f74f2"], ["purple", "Purple", "#8351dc"], ["pink", "Pink", "#ea6fb2"], ["white", "White", "#e9edf2"], ["black", "Black", "#23262d"]];
  function hueOf(color) {
    let r, g, b, m;
    if ((m = /^#([0-9a-f]{6})$/i.exec(color || ""))) { const n = parseInt(m[1], 16); r = n >> 16; g = n >> 8 & 255; b = n & 255; }
    else if ((m = /^rgb\((\d+),(\d+),(\d+)\)$/.exec(color || ""))) { r = +m[1]; g = +m[2]; b = +m[3]; if (Math.max(r, g, b) - Math.min(r, g, b) < 50) return ""; } // a render's average: only a clear colour counts
    else return "";
    const mx = Math.max(r, g, b), mn = Math.min(r, g, b), d = mx - mn;
    if (mx < 58) return "black";
    if (d < 34 || d / mx < .16) return mx > 175 ? "white" : mx < 90 ? "black" : "";
    const h = (60 * (mx === r ? (g - b) / d + 6 : mx === g ? (b - r) / d + 2 : (r - g) / d + 4)) % 360;
    return h < 14 || h >= 344 ? "red" : h < 38 ? "orange" : h < 66 ? "yellow" : h < 160 ? "green" : h < 198 ? "cyan" : h < 250 ? "blue" : h < 292 ? "purple" : "pink";
  }
  const levelData = levelEntry;
  const fromPack = (w, s) => s.id.startsWith("custom") || (s.family || "").startsWith("custom:") || (!s.local && folderImages.has(w.id + "--" + s.id));
  const chromaHue = (w, s) => hueOf(s.swatch) || hueOf(tints.get(srcOf(w, s)) || "");
  const SEQ = ["vandal", "phantom", "operator", "guardian", "warden", "ghost", "sheriff", "melee"];
  const guns = () => WEAPONS.slice().sort((a, b) => (SEQ.indexOf(a.id) + 99) % 99 - (SEQ.indexOf(b.id) + 99) % 99);
  let cat = [], catKey = "", setNames = null;
  function catalogue() {
    const lists = guns().map(w => [w, tiles(w)]);
    const key = lists.map(([w, l]) => w.id + l.length).join() + "|" + WEAPONS.map(w => w.skins.length).join() + "|" + offers.length + "|" + tints.size + "|" + !!pauseDialog;
    if (key === catKey) return cat;
    catKey = key; setNames = null;
    cat = lists.flatMap(([w, l]) => l.map((g, i) => {
      const s = g[0], lv = g.map(x => levelData(x.id)).find(Boolean);
      return { w, g, key: w.id + ":" + (s.family || s.id), name: s.name, tier: lv?.tier || "", kind: s.offer ? "get" : s.id === w.skins[0].id ? "stock" : fromPack(w, s) ? "community" : "mine",
        hues: new Set(g.map(x => chromaHue(w, x)).filter(Boolean)), order: i,
        hay: (s.name + " " + w.label + " " + (lv?.tier || "") + " " + g.map(x => x.variant || "").join(" ")).toLowerCase() };
    }));
    return cat;
  }
  const entryOf = (w, s) => catalogue().find(e => e.w === w && e.g.some(x => x.id === s.id));
  // A set is every weapon that wears the same name: "Prime Vandal" + "Prime Guardian" + "Prime Axe". Read off the names only.
  function setOf(w, s) {
    if (!setNames) {
      setNames = new Map();
      const add = (n, e) => { if (!setNames.has(n)) setNames.set(n, []); setNames.get(n).push(e); };
      const rifles = [], knives = [];
      for (const e of catalogue()) if (e.kind !== "stock" && e.kind !== "get") (e.w.id === "melee" ? knives : rifles).push(e);
      for (const e of rifles) if (!e.g.some(x => x.id === "vct-2025-vandal")) add(/* really the Champions 2025 Vandal: no set with the VCT 2025 Karambit */ e.name.replace(new RegExp("\\s+" + e.w.label + "$", "i"), "").toLowerCase(), e);
      const names = [...setNames.keys()].filter(n => n.length > 2).sort((a, b) => b.length - a.length);
      for (const e of knives) { const l = e.name.toLowerCase(), n = names.find(x => l.startsWith(x + " ")); if (n) add(n, e); }
    }
    for (const [name, list] of setNames) if (new Set(list.map(e => e.w.id)).size > 1 && list.some(e => e.w === w && e.g.some(x => x.id === s.id))) return { name: list[0].name.slice(0, name.length), list };
    return null;
  }
  // set-look-v1: the finish of another skin that goes with this one: the same name ("Blue"), else the nearest colour,
  // else its own standard finish. A look without a colour of its own goes with the standard finish.
  const rgbOf = (w, s) => { const c = s.swatch || tints.get(srcOf(w, s)) || "", h = /^#([0-9a-f]{6})$/i.exec(c), m = /^rgb\((\d+),(\d+),(\d+)\)$/.exec(c); if (h) { const n = parseInt(h[1], 16); return [n >> 16, n >> 8 & 255, n & 255]; } return m ? [+m[1], +m[2], +m[3]] : null; };
  const isMvp = s => /mvp/i.test(s.variant || "") || /-mvp$/.test(s.id);
  const lookName = s => String(s.variant || "").toLowerCase().replace(/\bmvp\b/, "").trim();
  function matchLook(e, w, cur) {
    if (e.g.some(s => s.id === cur.id)) return cur;
    const own = e.g.filter(s => !levelOf(s)), top = own.filter(s => !isMvp(s)), looks = top.length ? top : own.length ? own : e.g.slice().sort((a, b) => levelOf(b) - levelOf(a)).slice(0, 1);
    if (looks.length < 2) return looks[0];
    const name = lookName(cur), mine = familyOf(w, cur).chromas;
    const same = name && !/^level/.test(name) && looks.find(s => lookName(s) === name);
    if (same) return same;
    // standard goes with standard, and so does a skin with one finish: it wears the plain knife, not a team's
    if (mine[0].id === cur.id || mine.length < 2) return looks.find(s => lookName(s) === "standard" || /-standard(-mvp)?$/.test(s.id)) || looks[0];
    const a = rgbOf(w, cur); if (!a) return looks[0];
    let best = looks[0], d = Infinity;
    for (const s of looks) { const b = rgbOf(e.w, s); if (!b) continue; const x = (a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 + (a[2] - b[2]) ** 2; if (x < d) { d = x; best = s; } }
    return best;
  }
  // The set as it would be worn: one skin per weapon. Where the set has several (Prime's knives) `options` holds them all;
  // the one on the stage counts, then the player's pick, then the equipped one.
  const setPick = {};
  function setPlan(w, cur, set) {
    const out = [];
    for (const id of new Set(set.list.map(e => e.w.id))) {
      const options = set.list.filter(e => e.w.id === id), on = equipped(options[0].w);
      const e = options.find(x => x.g.some(s => s.id === cur.id)) || options.find(x => x.key === setPick[set.name + ":" + id]) || options.find(x => x.g.some(s => s.id === on)) || options[0];
      out.push({ e, w: e.w, options, skin: matchLook(e, w, cur), here: id === w.id });
    }
    return out;
  }
  // The level goes with the set too: Prime at level 2 means every item of the set at level 2 (or as high as it goes).
  function setLevels(w, cur, plan) {
    const up = upgradesOf(cur, familyOf(w, cur)), all = chosenLevels();
    if (!up) return;
    for (const p of plan) {
      const u = !p.here && upgradesOf(p.skin, familyOf(p.w, p.skin));
      if (!u || !u.isBase) continue;
      if (up.n >= up.max || up.n >= u.max) delete all[u.family]; else all[u.family] = up.n;
    }
    try { localStorage.setItem(LEVELS_KEY, JSON.stringify(all)); } catch {}
  }

  // which finish of a skin a cell shows: the one on the stage, the one in the picked colour, the equipped one, the last used
  function faceOf(e, on = equipped(e.w)) {
    return e.g.find(s => s.id === state.preview && e.w.id === state.weapon) || (state.hue && e.g.find(s => chromaHue(e.w, s) === state.hue)) || e.g.find(s => s.id === on) || remembered(e.g) || e.g.find(s => !levelOf(s)) || e.g[0];
  }
  const inScope = () => catalogue().filter(e => state.scope === "all" || e.w.id === state.weapon);
  function visible() {
    const q = state.query.split(/\s+/).filter(Boolean);
    const out = inScope().filter(e => (!q.length || q.every(x => e.hay.includes(x))) && (!state.favOnly || isFav(e.w, e.g[0])) && (!state.kind || (state.kind === "mine" ? e.kind !== "get" : e.kind === state.kind)) &&
      (!state.tier || e.tier === state.tier) && (!state.hue || e.hues.has(state.hue)) && !(state.scope === "all" && e.kind === "stock"));
    const by = { name: (a, b) => a.name.localeCompare(b.name), tier: (a, b) => TIER_ORDER.indexOf(b.tier) - TIER_ORDER.indexOf(a.tier), finishes: (a, b) => b.g.length - a.g.length }[state.sort];
    return by ? out.sort(by) : out;
  }
  // Finishes without a swatch get their colour from their own render, one at a time while the browser is idle.
  let huesDone = false;
  function readHues() {
    if (huesDone || !page) return;
    huesDone = true;
    const todo = catalogue().filter(e => e.kind !== "get").flatMap(e => e.g.filter(s => !s.swatch).map(s => srcOf(e.w, s))).filter(src => !tints.has(src));
    const idle = f => setTimeout(() => (window.requestIdleCallback || (g => g()))(f, { timeout: 2000 }), 50);
    const step = () => {
      if (!page) { huesDone = false; return; }
      if (document.pointerLockElement) return setTimeout(step, 2000);
      const src = todo.shift();
      if (src) return tintOf(src, () => idle(step));
      catalogue();
      if (state.view === "detail") filterBar();
    };
    setTimeout(step, 2500);
  }

  // ---------- shell ----------
  function shell() {
    page.innerHTML = `
      <div class="vcc-bg" aria-hidden="true"><i class="vcc-wall"></i><i class="vcc-place"></i><i class="vcc-place"></i><div class="vcc-bgl"></div><div class="vcc-bgl"></div><div class="vcc-hall"><b class="vcc-word"></b><div class="vcc-floor"><i class="vcc-grid"></i><i class="vcc-ring"></i></div></div><i class="vcc-vig"></i></div>
      <header class="vcc-top">
        <button type="button" class="vcc-back" aria-label="Back" title="Back (Esc)">${ICON("back")}</button>
        <nav class="vcc-tabs" role="tablist" aria-label="Collection"></nav>
        <div class="vcc-status" role="status"></div>
        ${pauseDialog ? '<button type="button" class="vc-btn vcc-pause"><i class="vc-chev vcc-chev-l"></i>Back to round <kbd class="vc-kbd">Esc</kbd></button>'
          : '<span class="vcc-esc"><kbd class="vc-kbd">Esc</kbd>Back</span>'}
      </header>
      <div class="vcc-ov"></div>
      <div class="vcc-det">
        <div class="vcc-stage"><div class="vcc-tilt"><img class="vcc-hero" alt="" decoding="async" draggable="false"></div><span class="vcc-noart">Render not installed on this PC</span></div>
        <div class="vcc-info"><div class="vcc-head"></div><div class="vcc-meta"></div><div class="vcc-act"></div></div>
        <div class="vcc-fin"></div>
        <div class="vcc-cmp" hidden></div>
        <div class="vcc-shelf">
          <div class="vcc-bar"><label class="vcc-search">${ICON("search")}<input type="search" class="vcc-q" placeholder="Search skins" spellcheck="false" autocomplete="off" aria-label="Search skins"></label><div class="vcc-filters"></div></div>
          <div class="vcc-reel" role="listbox" aria-label="Skins" tabindex="-1"><div class="vcc-track"></div></div>
          <div class="vcc-empty" hidden><b>No skins match</b><button type="button" class="vc-btn vc-btn-sm" data-clear>Clear filters</button></div>
        </div>
        <div class="vcc-insp-hint">Drag to move<i></i>Wheel to zoom<i></i><kbd class="vc-kbd">Esc</kbd> to leave</div>
      </div>
      <div class="vcc-bud"></div>
      <div class="vcc-toast" role="status" hidden></div>`;
    const q = page.querySelector(".vcc-q");
    q.addEventListener("input", () => { state.query = q.value.trim().toLowerCase().slice(0, 60); refilter(); });
    q.addEventListener("keydown", e => {
      if (e.key === "Escape") {
        e.preventDefault(); e.stopPropagation();
        if (q.value) { q.value = ""; state.query = ""; refilter(); } else q.blur();
        return;
      }
      e.stopPropagation(); // typing never reaches the lobby's shortcuts
    });
    const reel = page.querySelector(".vcc-reel");
    // the wheel scrolls freely; once it rests, the same movement eases on to the next whole column (no stop, no jump).
    let glide = 0, target = 0, pos = 0, at = 0, way = 0, rest = 0, soft = 0;
    const max = () => reel.scrollWidth - reel.clientWidth;
    const step = now => {
      if (!reel.isConnected) { glide = 0; return; }
      const dt = Math.min(50, now - at || 16); at = now;
      pos += (target - pos) * (1 - Math.exp(-dt / (soft ? 130 : 75)));
      if (Math.abs(target - pos) < .4) pos = target;
      reel.scrollLeft = pos;
      glide = pos === target ? 0 : requestAnimationFrame(step);
    };
    const run = () => { if (motionOff()) { reel.scrollLeft = target; return; } if (!glide) { at = performance.now(); glide = requestAnimationFrame(step); } };
    const halt = () => { if (glide) cancelAnimationFrame(glide); glide = 0; };
    const settle = () => {
      const w = geo.cw + geo.gap, c = (glide ? target : reel.scrollLeft) / w;
      if (!geo.cw || reel._held) return;
      if (!glide) pos = reel.scrollLeft;
      target = Math.max(0, Math.min(max(), (way > 0 ? Math.ceil(c - .12) : way < 0 ? Math.floor(c + .12) : Math.round(c)) * w));
      way = 0; soft = 1;
      if (Math.abs(target - pos) > .5) run();
    };
    const settleSoon = ms => { clearTimeout(rest); rest = setTimeout(settle, ms); };
    reel.addEventListener("wheel", e => {
      e.stopPropagation();
      if (e.ctrlKey || Math.abs(e.deltaX) > Math.abs(e.deltaY)) return;
      e.preventDefault();
      if (!glide) pos = target = reel.scrollLeft;
      target = Math.max(0, Math.min(max(), target + e.deltaY * (e.deltaMode === 1 ? 40 : 1.6)));
      way = Math.sign(e.deltaY); soft = 0; settleSoon(130); run();
    }, { passive: false });
    reel._halt = halt;
    reel.addEventListener("scrollend", () => { if (!glide) settleSoon(60); });
    reel.addEventListener("pointerdown", () => { reel._held = true; addEventListener("pointerup", () => { reel._held = false; settleSoon(60); }, { once: true }); halt(); });
    let queued = 0;
    reel.addEventListener("scroll", () => { if (!queued) queued = requestAnimationFrame(() => { queued = 0; drawReel(false, true); }); }, { passive: true });
    new ResizeObserver(() => { if (page && state.view === "detail") { drawReel(true); if (reel._see) { reel._see = false; reveal(); } } }).observe(reel);
    // a cell shows its art only once it is there; art that is not on this PC shows the stock gun as an outline
    reel.addEventListener("load", e => { if (e.target.tagName === "IMG") e.target.closest(".vcc-skin")?.classList.remove("is-loading"); }, true);
    reel.addEventListener("error", e => {
      const img = e.target, b = img.closest?.(".vcc-skin");
      if (img.tagName !== "IMG" || !b || img.dataset.photo) return;
      b.classList.add("is-noart");
      const w = WEAPONS.find(x => x.id === b.dataset.weapon), stockSrc = w && IMG(w.id, w.skins[0].id);
      if (!img.dataset.fallback && stockSrc && img.getAttribute("src") !== stockSrc) { img.dataset.fallback = "1"; img.src = stockSrc; }
      else b.classList.remove("is-loading");
    }, true);
    // any other render that is missing (finishes, sets, compare): dimmed stock gun, never a broken-image box
    page.addEventListener("error", e => {
      const img = e.target;
      if (img.tagName === "IMG" && smallInstead(img)) return e.stopImmediatePropagation(); // capture: before the stage's own handler
      if (img.tagName !== "IMG" || !img.dataset.stock) return;
      const src = img.dataset.stock; delete img.dataset.stock;
      img.classList.add("is-broken"); setArt(img, src);
    }, true);
    setupInspect(page.querySelector(".vcc-stage"));
    const hero = page.querySelector(".vcc-hero");
    hero.addEventListener("error", () => {
      const w = WEAPONS.find(x => x.id === state.weapon), stockSrc = w && IMG(w.id, w.skins[0].id);
      hero.classList.add("is-broken"); hero.closest(".vcc-stage")?.classList.add("is-noart");
      if (stockSrc && hero.getAttribute("src") !== stockSrc) setArt(hero, stockSrc);
    });
    hero.addEventListener("load", () => {
      const w = WEAPONS.find(x => x.id === state.weapon), fallback = w && hero.getAttribute("src") === IMG(w.id, w.skins[0].id) && shownSrc !== hero.getAttribute("src");
      hero.classList.toggle("is-broken", !!fallback); hero.closest(".vcc-stage")?.classList.toggle("is-noart", !!fallback);
    });
  }
  const pic = (w, s, cls = "") => `<img class="${cls}${isTight(w, s) ? " is-tight" : ""}" alt="" draggable="false" decoding="async" ${artAttrs((cls ? artOf : srcOf)(w, s))} data-stock="${esc(IMG(w.id, w.skins[0].id))}">`;

  // ---------- toast: what a one-click change did, with Undo ----------
  let toastT = 0, undo = null;
  function toast(text, back, art = "") {
    const t = page?.querySelector(".vcc-toast");
    if (!t) return;
    undo = back || null;
    t.innerHTML = `${art ? `<span class="vcc-toast-art" aria-hidden="true">${art}</span>` : `<i class="vcc-toast-ic">${SVG.check}</i>`}<span class="vcc-toast-t">${esc(text)}</span>${back ? '<button type="button" class="vc-btn vcc-btn" data-undo>Undo</button>' : ""}<i class="vcc-toast-time"></i>`;
    t.classList.remove("is-out"); t.hidden = false; intro(t, "is-in", 500);
    const end = () => { t.classList.add("is-out"); undo = null; toastT = setTimeout(() => { t.hidden = true; }, 220); };
    const wait = ms => { clearTimeout(toastT); toastT = setTimeout(end, ms); };
    // the line under it is the time left; it stands still while the pointer is on it
    t.onpointerenter = () => { if (!t.classList.contains("is-out")) clearTimeout(toastT); }; t.onpointerleave = () => { if (!t.classList.contains("is-out")) wait(2500); };
    wait(6000);
  }

  // ---------- backdrop: a dark hall; the skin's own colour is only the light on the floor under it ----------
  // Behind it a stage in the skin's colour (scene.js): every skin family has its own arrangement, and it only changes once the
  // picker rests on a skin, so holding an arrow key stays as fast as before.
  let placeT = 0, placeKey = "";
  function place(name, tint) {
    if (!window.__vcScene) return;
    const key = name + (tint || "");
    if (key === placeKey) return;
    clearTimeout(placeT);
    placeT = setTimeout(() => {
      placeKey = key;
      window.__vcScene.stage(name, { tint: tint || "#7f97b4", power: 1.35 }).then((u) => {
        if (!u || placeKey !== key || !page) return;
        const [a, b] = page.querySelectorAll(".vcc-place"), next = a.classList.contains("is-in") ? b : a;
        next.style.backgroundImage = `url(${u})`; next.classList.add("is-in"); (next === a ? b : a).classList.remove("is-in");
      });
    }, placeKey ? 180 : 0);
  }
  let bgIdx = 0;
  function backdrop(tint, name) {
    place(name, tint);
    const layers = page?.querySelectorAll(".vcc-bgl");
    if (!layers?.length) return;
    const key = tint || "stock";
    if (layers[bgIdx].dataset.k === key) return;
    const was = layers[bgIdx];
    bgIdx ^= 1;
    const next = layers[bgIdx];
    next.dataset.k = key;
    next.style.setProperty("--t1", tint || "#54657a");
    page.querySelector(".vcc-floor").style.setProperty("--vcc-tint", tint || "#8fa2b8"); // not on the page: every element under it would be restyled
    was.classList.remove("is-on"); next.classList.add("is-on");
  }

  // ---------- loadouts: every weapon's skin and buddy under one name, applied through the same equip path ----------
  const LOAD_KEY = "es-skin-loadouts", LOAD_MAX = 5;
  const loadouts = () => { try { const v = JSON.parse(localStorage.getItem(LOAD_KEY) || "[]"); return Array.isArray(v) ? v.filter(l => l && typeof l.name === "string" && l.skins && typeof l.skins === "object").slice(0, LOAD_MAX) : []; } catch { return []; } };
  const keepLoadouts = list => { try { localStorage.setItem(LOAD_KEY, JSON.stringify(list)); } catch {} };
  const wearing = () => ({ skins: Object.fromEntries(WEAPONS.map(w => [w.id, equipped(w)])), buddies: Object.fromEntries([...BUDDY_GUNS].map(id => [id, buddyIcon(id) || "none"])) });
  function wear(set) {
    for (const w of WEAPONS) { const to = set.skins?.[w.id]; if (to && to !== equipped(w) && w.skins.some(s => s.id === to)) equip(w, to); }
    for (const [gun, buddy] of Object.entries(set.buddies || {})) if (BUDDY_GUNS.has(gun) && (buddyIcon(gun) || "none") !== buddy) window.__aimBuddyPanel?.equip?.(gun, buddy);
  }
  // Applies several skins at once and offers the way back.
  function wearAll(set, text, also) {
    if (pauseDialog) return wearInRound(set, text);
    const before = wearing();
    wear(set);
    render();
    if (state.view === "overview") intro(page.querySelector(".vcc-scene"), "is-relight", 1100);
    toast(text, () => { also?.(); wear(before); render(); });
  }
  function shuffleLoadout() {
    const skins = {};
    for (const w of WEAPONS) {
      const all = catalogue().filter(e => e.w === w && e.kind !== "get" && e.kind !== "stock"), favs = all.filter(e => isFav(w, e.g[0]));
      const pool = (favs.length > 1 ? favs : all).filter(e => !e.g.some(s => s.id === equipped(w)));
      const e = pool[Math.floor(Math.random() * pool.length)];
      if (!e) continue;
      const looks = e.g.filter(s => !levelOf(s));
      skins[w.id] = (looks.length ? looks : e.g)[Math.floor(Math.random() * (looks.length || e.g.length))].id;
    }
    wearAll({ skins }, "New random loadout equipped");
  }

  // ---------- overview: the whole loadout as one lit weapon wall ----------
  let ovHtml = "";
  const buddyIcon = id => { try { const b = window.__aimBuddyPanel?.buddyOf?.(id); return b && b !== "none" ? b : ""; } catch { return ""; } };
  // the wall-spray key as the lobby shows it (Settings > Keybinds)
  const sprayKey = () => {
    try {
      const k = window.__aimKeybinds?.wallSpray, code = Array.isArray(k) ? (k[0] || k[1]) : null;
      if (!code) return window.__aimKeybinds ? "" : "G";
      return code.replace(/^Key|^Digit/, "").replace(/^Mouse(\d)$/, (_, n) => "M" + (+n + 1)).slice(0, 5);
    } catch { return "G"; }
  };
  const plural = (n, one, many = one + "s") => n + " " + (n === 1 ? one : many);
  // three rails; the width of a bay follows the length of its weapon
  const RAILS = [[["vandal", 1], ["phantom", .98]], [["operator", 1.16], ["guardian", .92]], [["ghost", .82], ["sheriff", .62], ["melee", .92]]];
  function overview() {
    const host = page.querySelector(".vcc-ov");
    const list = catalogue(), have = new Map(WEAPONS.map(w => [w.id, w]));
    let n = 0;
    const bay = ([id, grow], r) => {
      const w = have.get(id);
      if (!w) return "";
      const on = equipped(w), s = w.skins.find(x => x.id === on) || w.skins[0], skinned = s.id !== w.skins[0].id;
      const e = entryOf(w, s), mine = list.filter(x => x.w === w && x.kind !== "stock" && x.kind !== "get").length, bud = BUDDY_GUNS.has(id) ? buddyIcon(id) : "";
      const looks = e ? e.g.filter(x => !levelOf(x) && x.swatch && !/mvp/i.test(x.variant || "")).slice(0, 6) : [];
      return `<div class="vcc-bay${skinned ? " is-skinned" : ""}" data-bay="${id}" style="--g:${grow};--n:${n++};--r:${r}${s.swatch ? ";--tint:" + esc(s.swatch) : ""}">
        <button type="button" class="vcc-b-hit" data-weapon="${id}" aria-label="${esc(w.label)}: ${esc(s.name)} equipped. Change skin"></button>
        <i class="vcc-b-glow"></i><i class="vcc-b-rail"></i>
        <span class="vcc-b-pic"><img class="vcc-b-img" alt="" draggable="false" decoding="async" ${artAttrs(artOf(w, s))} data-stock="${esc(IMG(w.id, w.skins[0].id))}"></span>
        <div class="vcc-b-txt"><b class="vcc-b-gun">${esc(w.label)}${isFav(w, s) ? `<i class="vcc-b-fav" title="Favorite">${SVG.fav}</i>` : ""}${pauseDialog && id === held ? '<em class="vcc-b-held">In your hands</em>' : ""}</b>
          <span class="vcc-b-skin">${e?.tier ? `<i class="vcc-pip" style="--tier:${TIERS[e.tier]}" title="${e.tier}"></i>` : ""}${esc(skinned ? s.name.replace(new RegExp("\\s+" + w.label + "$", "i"), "") : "Standard")}${skinned && s.variant && s.variant !== "Standard" ? `<em>${esc(s.variant)}</em>` : ""}</span>
          <span class="vcc-b-n">${mine ? plural(mine, "skin") : "No skins yet"}</span></div>
        ${looks.length > 1 ? `<div class="vcc-b-looks" role="group" aria-label="${esc(w.label)} finish">${looks.map(x => `<button type="button" data-quick="${esc(x.id)}" data-gun="${id}" class="${x.id === on ? "is-on" : ""}" style="--sw:${esc(x.swatch)}" title="${esc(x.variant || x.name)}" aria-label="Equip ${esc(x.variant || x.name)}"></button>`).join("")}</div>` : ""}
        ${bud ? `<img class="vcc-b-bud" alt="" title="Buddy: ${esc(bud)}" draggable="false" src="/aim-viewmodel/gun-buddy-${esc(bud)}-icon.png" onerror="this.remove()">` : ""}</div>`;
    };
    const unlocks = (() => { try { const v = JSON.parse(localStorage.getItem("es-buddy-unlocks") || "[]"); return Array.isArray(v) ? v : []; } catch { return []; } })();
    const icon = unlocks.includes("radiant") ? "radiant" : unlocks.includes("immortal") ? "immortal" : "", key = sprayKey();
    const hooks = `<div class="vcc-hooks" style="--n:${n}">
        ${window.__aimBuddyPanel ? `<button type="button" class="vcc-hook is-bud" data-weapon="buddies" aria-label="Gun buddies"><i class="vcc-hook-wire"></i><img class="${icon ? "" : "is-locked"}" alt="" draggable="false" ${artAttrs(`/aim-viewmodel/gun-buddy-${icon || "radiant"}-icon.png`)} onerror="this.remove()"><b>Buddies</b><span>${unlocks.length ? unlocks.length + " earned" : "Earned on Leaderboards"}</span></button>` : ""}
        <div class="vcc-hook is-spray"><i class="vcc-hook-wire"></i><img alt="" draggable="false" decoding="async" src="/aim-sprays/snow-leopard.jpg" onerror="this.remove()"><b>Snow Leopard</b><span>${key ? `<kbd class="vc-kbd">${esc(key)}</kbd> sprays it in a round` : "Wall spray unbound"}</span></div></div>`;
    const known = new Set(RAILS.flat().map(([id]) => id)), extra = WEAPONS.filter(w => !known.has(w.id)).map(w => [w.id, .8]);
    const rails = RAILS.map((row, r) => `<div class="vcc-rail" style="--r:${r}">${(r === 2 ? [...row, ...extra] : row).map(b => bay(b, r)).join("")}${r === 2 ? hooks : ""}</div>`).join("");
    // guns openVaim has no skins for: one quiet line of silhouettes under the wall
    const quiet = CATEGORIES.flatMap(c => c.guns).filter(([id]) => !have.has(id));
    const owned = list.filter(e => e.kind !== "stock" && e.kind !== "get").length, finishes = list.filter(e => e.kind !== "stock" && e.kind !== "get").reduce((a, e) => a + e.g.length, 0);
    const skinnedN = WEAPONS.filter(w => equipped(w) !== w.skins[0].id).length, favN = list.filter(e => isFav(e.w, e.g[0])).length;
    const now = JSON.stringify(wearing().skins), saved = loadouts();
    const head = `<header class="vcc-ohead"><div class="vcc-otitle"><h1>Loadout</h1><p>${skinnedN} of ${WEAPONS.length} weapons skinned<i></i>${plural(owned, "skin")}, ${plural(finishes, "finish", "finishes")}${favN ? `<i></i>${plural(favN, "favorite")}` : ""}${pauseDialog ? "<i></i>Changes show when you resume" : ""}</p></div>
      <div class="vcc-loads" role="group" aria-label="Saved loadouts">${saved.map((l, i) => `<div class="vcc-load${JSON.stringify(l.skins) === now ? " is-on" : ""}" style="--i:${i}"><button type="button" class="vcc-load-go" data-load="${i}" title="Equip ${esc(l.name)}"><span class="vcc-load-art">${miniArt(l)}</span><b>${esc(l.name)}</b></button><button type="button" class="vcc-load-x" data-load-x="${i}" title="Delete ${esc(l.name)}" aria-label="Delete ${esc(l.name)}">${ICON("close")}</button></div>`).join("")}
        ${saved.length < LOAD_MAX ? `<button type="button" class="vc-btn vcc-btn vcc-load-new" data-load-new title="Save the skins and buddies you wear now as a loadout">${ICON("plus")}<span>Save loadout</span></button>` : ""}
        <button type="button" class="vc-btn vcc-btn vcc-obtn" data-shuffle title="${favN > 1 ? "Random loadout from your favorites" : "Random loadout"}">${ICON("shuffle")}<span>Shuffle</span></button>
        <button type="button" class="vc-btn vcc-btn vcc-obtn" data-find title="Search every skin">${ICON("search")}<span>Find a skin</span></button></div></header>`;
    const html = `${head}<div class="vcc-scene">${rails}</div>
      <footer class="vcc-quiet"><span>No skins yet</span><p>${quiet.map(([, label]) => esc(label)).join(", ")}</p></footer>`;
    if (html === ovHtml && host.firstElementChild) return;
    ovHtml = html;
    // swap only what changed so a quick finish change never redraws the other guns
    const old = new Map([...host.querySelectorAll(".vcc-bay")].map(b => [b.dataset.bay, b]));
    const t = document.createElement("template"); t.innerHTML = html;
    if (old.size) for (const b of t.content.querySelectorAll(".vcc-bay")) {
      const was = old.get(b.dataset.bay);
      if (!was) continue;
      const a = was.querySelector(".vcc-b-img"), z = b.querySelector(".vcc-b-img");
      if (a.getAttribute("src") === z.getAttribute("src")) z.replaceWith(a);
      else if (!motionOff() && state.view === "overview") {
        // the new look wipes over the old one once it is decoded
        const ghost = a.cloneNode(false); ghost.className = "vcc-b-img is-old"; z.before(ghost); z.classList.add("is-next");
        z.decode().catch(() => {}).then(() => { z.classList.replace("is-next", "is-wipe"); setTimeout(() => { ghost.remove(); z.classList.remove("is-wipe"); }, 560); });
      }
    }
    host.replaceChildren(t.content);
    for (const img of host.querySelectorAll(".vcc-b-img")) { if (img.complete) fitGun(img); img.addEventListener("load", () => fitGun(img)); }
    // the light on a bay takes the render's own colour when the finish has no swatch
    host.querySelectorAll(".vcc-bay.is-skinned:not([style*='--tint'])").forEach(b => tintOf((x => smallOf.get(x) || x)(b.querySelector(".vcc-b-img").getAttribute("src")), c => { if (c) { b.style.setProperty("--tint", c); bayPlace(b, c); } }));
    host.querySelectorAll(".vcc-bay:not(.is-skinned), .vcc-bay[style*='--tint']").forEach(b => bayPlace(b, b.style.getPropertyValue("--tint")));
  }
  // each bay of the loadout wall shows the stage of its skin, the same one its weapon page uses
  function bayPlace(b, tint) {
    if (!window.__vcScene) return;
    const w = WEAPONS.find(x => x.id === b.dataset.bay), s = w && (w.skins.find(x => x.id === equipped(w)) || w.skins[0]); if (!s) return;
    const stock = s.id === w.skins[0].id;
    window.__vcScene.stage(stock ? w.label : s.family || s.name, { tint: tint || "#7f97b4", width: 960 }).then((u) => { if (u && b.isConnected) { b.style.setProperty("--place", `url(${u})`); b.classList.add("has-place"); } });
  }
  // renders come with very different empty margins, so a bay fits what is really drawn: the visible box of each picture
  // is read once (small canvas) and collection.css centres that box in the bay's free area.
  const bounds = new Map();
  function fitGun(img) {
    const src = img.currentSrc || img.src;
    if (!img.naturalWidth) return;
    let b = bounds.get(src);
    if (!b) {
      b = [0, 0, 1, 1];
      try {
        const W = 160, H = Math.max(8, Math.round(W * img.naturalHeight / img.naturalWidth)), c = document.createElement("canvas");
        c.width = W; c.height = H;
        const g = c.getContext("2d", { willReadFrequently: true }); g.drawImage(img, 0, 0, W, H);
        const d = g.getImageData(0, 0, W, H).data;
        let l = W, t = H, r = -1, m = -1;
        for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) if (d[(y * W + x) * 4 + 3] > 40) { if (x < l) l = x; if (x > r) r = x; if (y < t) t = y; if (y > m) m = y; }
        if (r > l && m > t) b = [l / W, t / H, (r + 1) / W, (m + 1) / H];
      } catch {}
      bounds.set(src, b);
    }
    const a = img.naturalHeight / img.naturalWidth;
    for (const [k, v] of [["--bw", b[2] - b[0]], ["--bh", (b[3] - b[1]) * a], ["--bx", (b[0] + b[2]) / 2], ["--by", (b[1] + b[3]) / 2], ["--ar", 1 / a]]) img.style.setProperty(k, v.toFixed(4));
    img.style.setProperty("--cap", img.naturalWidth + "px");
    img.classList.add("is-fit");
  }
  const miniArt = l => ["vandal", "phantom", "melee"].map(id => { const w = WEAPONS.find(x => x.id === id), s = w?.skins.find(x => x.id === l.skins[id]) || w?.skins[0]; return s ? pic(w, s) : ""; }).join("");
  function saveLoadout() {
    const list = loadouts();
    if (list.length >= LOAD_MAX) return;
    let i = 1; while (list.some(l => l.name === "Loadout " + i)) i++;
    list.push({ name: "Loadout " + i, ...wearing() });
    keepLoadouts(list); overview();
    const cards = page.querySelectorAll(".vcc-load"), card = cards[cards.length - 1], b = card?.querySelector("b");
    if (!b) return;
    intro(card, "is-new", 600);
    const input = document.createElement("input");
    input.className = "vcc-load-name"; input.maxLength = 18; input.value = b.textContent; input.setAttribute("aria-label", "Loadout name"); input.spellcheck = false;
    const at = list.length - 1;
    let done = false;
    const end = ok => { if (done) return; done = true; const l = loadouts(), v = input.value.trim(); if (ok && v && l[at]) { l[at].name = v; keepLoadouts(l); } ovHtml = ""; if (page && state.view === "overview") overview(); };
    input.addEventListener("keydown", e => { e.stopPropagation(); if (e.key === "Enter") end(true); else if (e.key === "Escape") { e.preventDefault(); end(false); } });
    input.addEventListener("blur", () => end(true));
    card.append(input); card.classList.add("is-naming"); input.focus(); input.select();
  }

  // ---------- the reel: every skin as its full render, two rows, only the cells on screen exist ----------
  let shown = [], cells = new Map(), geo = { cw: 0, ch: 0, gap: 0, per: 0, rows: 2 };
  function refilter(keep) {
    shown = visible();
    const reel = page?.querySelector(".vcc-reel");
    if (!reel) return;
    if (!keep) { reel._halt?.(); reel.scrollLeft = 0; }
    page.querySelector(".vcc-empty").hidden = shown.length > 0;
    drawReel(true);
    filterBar();
  }
  function drawReel(measure, moved) {
    const reel = page?.querySelector(".vcc-reel"), track = reel?.firstElementChild;
    if (!reel || !reel.clientWidth) return;
    // a handful of hits gets one row of big cells instead of a corner of small ones
    const rows = shown.length > 4 ? 2 : 1;
    if (measure || !geo.cw || geo.rows !== rows) {
      const gap = Math.round(Math.max(6, reel.clientHeight * .03)), ch = Math.floor((reel.clientHeight - (rows - 1) * gap) / rows), cw0 = Math.round(ch * (rows > 1 ? 2.02 : 1.6));
      // whole cells only: a gun is never cut by the edge of the reel (settle() stops the scrolling on a column)
      const fit = Math.max(1, Math.round((reel.clientWidth + gap) / (cw0 + gap))), cw = rows > 1 || shown.length * (cw0 + gap) - gap > reel.clientWidth ? Math.floor((reel.clientWidth + gap) / fit) - gap : cw0;
      geo = { cw, ch, gap, rows, fit, wide: reel.clientWidth, from: 0, per: Math.ceil(reel.clientWidth / (cw + gap)) + 1 };
      track.style.setProperty("--cw", cw + "px"); track.style.setProperty("--ch", ch + "px");
    }
    const cols = Math.ceil(shown.length / rows);
    const wide = (cols > geo.fit ? (cols - geo.fit) * (geo.cw + geo.gap) + reel.clientWidth : Math.max(0, cols * (geo.cw + geo.gap) - geo.gap)) + "px"; // the last stop is a whole column too
    geo.from = Math.floor(Math.min(reel.scrollLeft, Math.max(0, parseInt(wide) - geo.wide)) / (geo.cw + geo.gap)); // the only layout read: cells are written in one go
    if (track.style.width !== wide) track.style.width = wide;
    // a tile stays once it is made: scrolling then only moves the picture, and the rest of the list is made while nothing moves
    const first = Math.max(0, geo.from - 1) * rows, last = Math.min(shown.length, first + (geo.per + 2) * rows);
    const on = new Map(WEAPONS.map(w => [w.id, equipped(w)]));
    if (moved) { let all = true; for (let i = first; all && i < last; i++) all = cells.has(shown[i].key); if (all) return; }
    const live = moved ? null : new Map(shown.map((e, i) => [e.key, i]));
    if (live) for (const [k, b] of cells) { if (live.has(k)) paint(b, shown[live.get(k)], on.get(shown[live.get(k)].w.id), live.get(k), measure); else { b.remove(); cells.delete(k); } }
    addCells(track, first, last, on);
    clearTimeout(fill); fill = setTimeout(fillReel, 500);
    watchPhotos();
  }
  let fill = 0;
  function fillReel() {
    const track = page?.querySelector(".vcc-reel")?.firstElementChild;
    if (!track || state.view !== "detail" || cells.size >= shown.length) return;
    if (page.querySelector(".is-swap,.is-enter,.is-flying")) { fill = setTimeout(fillReel, 300); return; }
    addCells(track, 0, shown.length, new Map(WEAPONS.map(w => [w.id, equipped(w)])));
    watchPhotos();
  }
  function addCells(track, first, last, on) {
    const fresh = document.createDocumentFragment();
    for (let i = first; i < last; i++) {
      const e = shown[i];
      if (cells.has(e.key)) continue;
      const b = document.createElement("button");
      b.type = "button"; b.className = "vcc-skin"; b.setAttribute("role", "option"); b.dataset.weapon = e.w.id;
      b.style.setProperty("--ph", `url("${IMG(e.w.id, e.w.skins[0].id)}")`);
      b.innerHTML = `<span class="vcc-s-in"><i class="vcc-s-ph"></i><img alt="" draggable="false" decoding="async"><i class="vcc-s-rail"></i><span class="vcc-s-name"></span><span class="vcc-s-dots"></span><i class="vcc-s-eq">${SVG.check}</i><i class="vcc-s-fav" aria-hidden="true">${SVG.fav}</i></span>`;
      cells.set(e.key, b); fresh.append(b);
      paint(b, e, on.get(e.w.id), i, true);
    }
    if (fresh.firstChild) track.append(fresh);
  }
  function paint(b, e, on, i, place) {
    const s = faceOf(e, on), src = srcOf(e.w, s), img = b.querySelector("img");
    const col = Math.floor(i / geo.rows), row = i % geo.rows, pos = `${col * (geo.cw + geo.gap)}px ${row * (geo.ch + geo.gap)}px`;
    if (b._pos !== pos) b.style.translate = b._pos = pos; // the theme pins `transform` on buttons
    if (place) b.style.setProperty("--d", Math.max(0, Math.min(9, col - geo.from + row)));
    if (b.dataset.skin !== s.id) b.dataset.skin = s.id;
    img.classList.toggle("is-tight", isTight(e.w, s));
    if (img.dataset.want !== src) {
      img.dataset.want = src; delete img.dataset.fallback;
      b.classList.remove("is-noart"); b.classList.add("is-loading");
      img.src = src;
      if (img.complete && img.naturalWidth) b.classList.remove("is-loading");
    }
    if (s.offer && s.hasPreview && !photos.get(s.tree)?.url) img.dataset.photo = s.id; else delete img.dataset.photo;
    const sel = e.w.id === state.weapon && e.g.some(x => x.id === state.preview), eq = e.g.some(x => x.id === on), fav = isFav(e.w, e.g[0]);
    b.classList.toggle("is-on", sel); b.classList.toggle("is-eq", eq); b.classList.toggle("is-fav", fav); b.classList.toggle("is-offer", !!s.offer); b.classList.toggle("is-getting", !!s.offer && transfer?.action === "download" && (transfer.id === familyId(s) || !!transfer.group && transfer.group === contentOf(s.id)));
    b.classList.toggle("is-pin", !!state.cmp && e.g.some(x => x.id === state.cmp.skin) && state.cmp.weapon === e.w.id);
    b.setAttribute("aria-selected", String(sel));
    const key = [s.id, eq, fav, s.swatch].join();
    if (b._k === key) return;
    b._k = key;
    const looks = e.g.filter(x => !levelOf(x));
    b.style.setProperty("--tint", s.swatch || tints.get(src) || "rgba(236,232,225,.5)");
    b.querySelector(".vcc-s-name").innerHTML = `${e.tier ? `<i class="vcc-pip" style="--tier:${TIERS[e.tier]}"></i>` : ""}<span>${esc(e.name)}</span>`;
    b.querySelector(".vcc-s-dots").innerHTML = s.offer ? `<em>${SVG.down}${size(s.bytes)}</em>` : looks.length > 1 ? looks.slice(0, 6).map(x => `<i class="${x.id === s.id ? "is-face" : ""}" style="--sw:${esc(x.swatch || "#77828f")}"></i>`).join("") : "";
    b.title = [e.name, e.tier, s.offer ? "download, " + size(s.bytes) : looks.length > 1 ? looks.length + " finishes" : "", eq ? "equipped" : ""].filter(Boolean).join(" · ");
  }
  // bring the skin on the stage into the reel's view
  function reveal(smooth) {
    const reel = page?.querySelector(".vcc-reel");
    if (!reel) return;
    if (!reel.clientWidth) { reel._see = true; return; }
    if (!geo.cw) drawReel(true);
    const i = shown.findIndex(e => e.w.id === state.weapon && e.g.some(s => s.id === state.preview));
    if (i < 0) return;
    const x = Math.floor(i / geo.rows) * (geo.cw + geo.gap), pad = geo.fit > 2 ? geo.cw + geo.gap : 0;
    let to = reel.scrollLeft;
    if (x < to + pad) to = x - pad; else if (x + geo.cw > to + reel.clientWidth - pad) to = x + geo.cw + pad - reel.clientWidth;
    if (Math.abs(to - reel.scrollLeft) > 1) reel._halt?.(), reel.scrollTo({ left: Math.max(0, to), behavior: smooth && !motionOff() ? "smooth" : "instant" });
    drawReel();
  }

  // ---------- filters: only what this weapon's skins really have ----------
  let barHtml = "";
  function filterBar() {
    const host = page?.querySelector(".vcc-filters");
    if (!host) return;
    const all = inScope().filter(e => !(state.scope === "all" && e.kind === "stock"));
    const n = f => all.filter(f).length;
    const kinds = [["", "All", all.length], ["mine", "Installed", n(e => e.kind !== "get")], ["get", "To download", n(e => e.kind === "get")], ["community", "Community", n(e => e.kind === "community")]].filter(([k, , c]) => !k || c);
    const tiers = TIER_ORDER.map(t => [t, n(e => e.tier === t)]).filter(([, c]) => c), hues = HUES.map(h => [...h, n(e => e.hues.has(h[0]))]).filter(h => h[3]);
    const favN = n(e => isFav(e.w, e.g[0])), sort = { "": "Default", name: "Name", tier: "Tier", finishes: "Finishes" }[state.sort];
    const html = `<button type="button" class="vcc-ffav${state.favOnly ? " is-on" : ""}" aria-pressed="${state.favOnly}" title="Favorites only">${SVG.fav}<b>${favN}</b></button>
      ${kinds.length > 2 ? `<div class="vcc-fgrp">${kinds.map(([k, l, c]) => `<button type="button" class="vcc-fk${state.kind === k ? " is-on" : ""}" data-kind="${k}" aria-pressed="${state.kind === k}">${l}<b>${c}</b></button>`).join("")}</div>` : ""}
      ${tiers.length > 1 ? `<div class="vcc-fgrp is-tiers">${tiers.map(([t, c]) => `<button type="button" class="vcc-ft${state.tier === t ? " is-on" : ""}" data-tier="${t}" aria-pressed="${state.tier === t}" title="${t} · ${c}"><i class="vcc-pip" style="--tier:${TIERS[t]}"></i><span>${t}</span></button>`).join("")}</div>` : ""}
      ${hues.length > 1 ? `<div class="vcc-fgrp is-hues${state.hue ? " is-set" : ""}">${hues.map(([k, l, col, c]) => `<button type="button" class="vcc-fh${state.hue === k ? " is-on" : ""}" data-hue="${k}" aria-pressed="${state.hue === k}" title="${l} · ${plural(c, "skin")}" aria-label="${l}" style="--sw:${col}"></button>`).join("")}</div>` : ""}
      <span class="vcc-count">${shown.length === all.length ? plural(all.length, "skin") : shown.length + " of " + all.length}</span>
      <button type="button" class="vcc-sort" title="Change the order">Sort<b>${sort}</b></button>
      <button type="button" class="vcc-rand" title="${state.favOnly ? "Random favorite" : "Random skin"}" aria-label="Preview a random skin"${shown.length < 2 ? " disabled" : ""}>${ICON("shuffle")}</button>`;
    if (html !== barHtml || !host.firstElementChild) { barHtml = html; morph(host, html); }
  }

  // ---------- weapon page ----------
  let shownSkin = "", shownSrc = "";
  const RUNG = [[/sound|voice|song/i, "audio"], [/vfx|effect/i, "sparkle"], [/anim|transform|random|swap/i, "refresh"], [/frag/i, "trophy"], [/finisher|kill/i, "bolt"], [/banner/i, "flag"], [/sensor|map/i, "map"]];
  const rungIcon = l => ICON((RUNG.find(([re]) => re.test(l)) || [0, "visuals"])[1]);
  // the levels of a skin as rungs: {label, on, cur, attr}
  function rungs(w, cur, fam, up) {
    if (up) return up.levels.map((l, i) => ({ label: l.label, on: i < up.n, cur: i + 1 === up.n, attr: `data-level="${i + 1}"` }));
    if (!fam.levels.length) return [];
    const lv = fam.levels.slice().sort((a, b) => levelOf(a) - levelOf(b)), on = equipped(w);
    const top = fam.chromas.find(s => s.id === cur.id) || fam.chromas.find(s => s.id === on) || fam.chromas[0] || cur;
    const nodes = [...lv.map(s => ({ s, n: levelOf(s) })), { s: levelOf(cur) && top !== cur ? top : fam.chromas.includes(cur) ? cur : top, n: Math.max(...lv.map(levelOf)) + 1 }];
    const curN = (fam.levels.includes(cur) && levelOf(cur)) || nodes[nodes.length - 1].n;
    return nodes.map(({ s, n }, k) => ({ label: k < nodes.length - 1 ? (s.variant || "").replace(/^level\s*\d\s*/i, "").replace(/^\((.*)\)$/, "$1") || (k ? "Level " + n : "Base look") : s.vfx ? "VFX" : "Full look", on: n <= curN, cur: n === curN, attr: `data-skin="${esc(s.id)}"` }));
  }
  // Equip and Equipped are one button with two faces, kept in the page (feel.js), so the change can be seen: the green plate
  // runs over the red one behind a bright edge and the words roll. "load" while a running round fetches the skin.
  const morph = (host, html) => window.__vcMorph ? window.__vcMorph(host, html) : host.innerHTML = html;
  const wearButton = (is, attrs = "") => `<button type="button" data-k="wear" class="vcc-equip is-wear${is === "on" ? " is-equipped" : is === "na" ? " is-na" : ""}"${is === "on" ? ' aria-disabled="true" title="You are wearing this"' : ""}${is === "na" ? ' disabled title="This level has its own look in the game and it is not in openVaim yet"' : ""}${attrs}><i class="vcc-eq-f" aria-hidden="true"></i><i class="vcc-eq-p" aria-hidden="true"><i class="vcc-eq-on"></i><i class="vcc-eq-e"></i></i><span class="vcc-eq-l"><span class="vcc-eq-a"${is === "on" ? " aria-hidden=\"true\"" : ""}>${is === "na" ? "Unavailable" : 'Equip<i class="vc-chev"></i><i class="vc-chev"></i>'}</span><span class="vcc-eq-b"${is === "on" ? "" : " aria-hidden=\"true\""}><i class="vcc-eq-c">${SVG.check}</i>Equipped</span></span><i class="vcc-fav-burst" aria-hidden="true">${"<b></b>".repeat(8)}</i></button>`;
  function detail(entering) {
    const w = WEAPONS.find(x => x.id === state.weapon);
    page.dataset.weapon = w.id;
    const on = equipped(w);
    const cur = w.skins.find(s => s.id === state.preview) ||
      (!pauseDialog && offers.find(s => s.weapon === w.id && s.id === state.preview)) || w.skins.find(s => s.id === on);
    state.preview = cur.id;
    const up = upgradesOf(cur, familyOf(w, cur));
    if (state.lv && state.lv.family !== up?.family) state.lv = null;
    const isOn = cur.id === on && (!up || up.n === up.have), entry = entryOf(w, cur);
    if (entering) refilter(); else { shown = visible(); drawReel(); filterBar(); page.querySelector(".vcc-empty").hidden = shown.length > 0; }

    // stage: the render, swapped once the new picture is decoded
    const hero = page.querySelector(".vcc-hero");
    const src = artOf(w, cur);
    hero.classList.toggle("is-small", !!((cur.offer && !cur.builtIn) || (!cur.local && folderImages.has(w.id + "--" + cur.id))));
    // a level that adds VFX shows it (the lower levels share the same still, so the glow is the difference)
    const vfx = !cur.offer && cur.vfx && familyOf(w, cur).levels.length ? cur.vfx : "";
    hero.classList.toggle("is-vfx", !!vfx); if (vfx) hero.style.setProperty("--vfx", vfx); else hero.style.removeProperty("--vfx");
    if (cur.offer && cur.hasPreview && !photos.get(cur.tree)?.url) hero.dataset.photo = cur.id; else delete hero.dataset.photo;
    if (src !== shownSrc) {
      const first = !shownSrc || entering;
      shownSrc = src;
      if (first) setArt(hero, src);
      else {
        const pre = new Image(); setArt(pre, src);
        const swap = () => {
          if (shownSrc !== src || !hero.isConnected) return; // a large picture that fails here falls back in the page's error handler
          // the old render leaves with the slant while the new one is cut in behind it (never an empty stage)
          if (!motionOff() && hero.naturalWidth && !hero.classList.contains("is-broken")) {
            hero.parentElement.querySelectorAll(".vcc-hero-old").forEach(o => o.remove());
            const old = hero.cloneNode(false);
            old.className = hero.className.replace(/\bvcc-hero\b/, "vcc-hero-old");
            old.setAttribute("aria-hidden", "true");
            hero.after(old);
            setTimeout(() => old.remove(), 520);
          }
          setArt(hero, shownSrc); intro(page.querySelector(".vcc-stage"), "is-swap", 700);
        };
        (pre.decode ? pre.decode() : Promise.resolve()).then(swap, swap);
      }
    }
    const stock = cur.id === w.skins[0].id && !cur.offer;
    const home = cur.family || cur.name;
    if (stock) backdrop(null, w.label);
    else if (cur.swatch) backdrop(cur.swatch, home);
    else tintOf(srcOf(w, cur), t => { if (shownSkin === cur.id) backdrop(t, home); });

    // left: what it is, what it has, what you can do
    const fam = familyOf(w, cur), changed = shownSkin !== cur.id;
    shownSkin = cur.id;
    const word = page.querySelector(".vcc-word"), label = w.id === "melee" ? "Melee" : w.label;
    if (word.textContent !== label) { word.textContent = label; word.style.setProperty("--n", label.length); }
    if (changed && !entering) intro(page.querySelector(".vcc-floor"), "is-swap", 900);
    const head = page.querySelector(".vcc-head");
    const from = cur.offer ? "Not downloaded" : stock ? "Standard finish" : fromPack(w, cur) ? "Community skin" : "Installed";
    head.innerHTML = `<h1 class="vcc-name${cur.name.length > 21 ? " is-long" : ""}">${nameHtml(cur.name, w)}</h1>
      <p class="vcc-sub">${entry?.tier ? `<span class="is-tier"><i class="vcc-pip" style="--tier:${TIERS[entry.tier]}"></i>${entry.tier}</span>` : ""}<span>${from}</span>${cur.variant ? `<span>${esc(cur.variant)}</span>` : ""}${isOn ? '<span class="is-on">Equipped</span>' : ""}</p>`;
    if (changed && !entering) intro(head, "is-swap", 700);
    const row = up ? upgradeRow(up, rungIcon) : (r => r.length ? `<div class="vcc-block"><span class="vcc-lab">Levels</span><div class="vcc-rungs" role="radiogroup" aria-label="Level">${rungHtml(r)}</div></div>` : "")(rungs(w, cur, fam, null));
    const note = pauseDialog ? "Equip now without restarting your round" : cur.offer ? (cur.variants ? plural(cur.variants + 1, "finish", "finishes") + " included. " : "") + "Downloads to your library" : "";
    morph(page.querySelector(".vcc-meta"), (cur.offer ? "" : row) + (note ? `<p class="vcc-note">${esc(note)}</p>` : ""));

    const disabled = transfer || checking ? " disabled" : "", fav = isFav(w, cur);
    const pack = !pauseDialog && !cur.offer && managed.find(s => s.id === familyId(cur));
    const removing = transfer?.action === "delete" && transfer.id === familyId(cur);
    const getting = transfer?.action === "download" && cur.offer && (transfer.id === familyId(cur) || transfer.group && transfer.group === contentOf(cur.id));
    const main = getting ? `<button type="button" class="vcc-equip is-dl is-getting" data-library="cancel" title="Cancel the download"><i class="vcc-eq-f" aria-hidden="true"></i><span class="vcc-eq-l">Downloading <b>0%</b></span><small>Click to cancel</small></button>`
      : cur.offer ? `<button type="button" class="vcc-equip is-dl" data-library="download"${disabled}><span class="vcc-eq-l">${SVG.down}Download</span><small>${size(cur.bytes)}</small></button>`
      : wearButton(isOn ? "on" : up?.na ? "na" : "", removing ? " disabled" : "");
    morph(page.querySelector(".vcc-act"), `<div class="vcc-act-1">${main}
      ${cur.offer ? "" : `<button type="button" class="vcc-star vcc-fav${fav ? " is-on" : ""}" aria-pressed="${fav}" title="${fav ? "Remove from favorites" : "Add to favorites"}" aria-label="Favorite">${SVG.fav}<i class="vcc-fav-burst" aria-hidden="true">${"<b></b>".repeat(8)}</i></button>`}</div>
      <div class="vcc-act-2"><button type="button" class="vc-btn vcc-btn vcc-insp" aria-pressed="${state.inspect}">Inspect<kbd class="vc-kbd">F</kbd></button><button type="button" class="vc-btn vcc-btn" data-compare>Compare<kbd class="vc-kbd">C</kbd></button>
      ${pack ? `<button type="button" class="vc-btn vcc-btn is-del${armedDelete === pack.id ? " is-armed" : ""}" data-library="delete"${disabled}>${armedDelete === pack.id ? "Click again to delete" : "Delete" + (pack.bytes ? " · " + size(pack.bytes) : "")}</button>` : ""}</div>`);

    finishes(w, cur, fam, on, entering);
    compare(w, cur);
  }
  // "Prime Vandal" = PRIME big, with the gun's own word cut as an outline behind it
  const nameHtml = (name, w) => { const k = w.label && name.toLowerCase().endsWith(" " + w.label.toLowerCase()) ? name.length - w.label.length : 0; return k ? `<em>${esc(name.slice(0, k))}</em><span>${esc(name.slice(k))}</span>` : `<em>${esc(name)}</em>`; };
  // two finishes with the same name (a built-in and an imported pack) are numbered so they can be told apart
  const lookLabel = (looks, i) => { const k = looks.slice(0, i).filter(s => s.variant === looks[i].variant).length; return looks[i].variant + (k ? " " + (k + 1) : ""); };
  const rungHtml = r => r.map((l, i) => `<button type="button" role="radio" aria-checked="${l.cur}" class="${l.on ? "is-lit" : ""}${l.cur ? " is-cur" : ""}" ${l.attr} aria-label="Level ${i + 1}, ${esc(l.label)}"><b>${i + 1}</b><i>${rungIcon(l.label)}</i><span>${esc(l.label)}</span></button>`).join("");

  // right: every finish as its real render, the rest of the set, the buddy that hangs on this gun
  let finHtml = "";
  function finishes(w, cur, fam, on, entering) {
    const host = page.querySelector(".vcc-fin");
    const looks = cur.offer || fam.chromas.length < 2 ? [] : fam.chromas;
    const shownLook = looks.some(s => s.id === cur.id) ? cur.id : looks[0]?.id;
    const set = cur.offer ? null : setOf(w, cur), plan = set ? setPlan(w, cur, set) : [], others = plan.filter(p => !p.here), several = plan.filter(p => p.options.length > 1);
    const count = plan.length, setOn = count > 1 && plan.every(p => equipped(p.w) === p.skin.id);
    const short = e => e.w.id === "melee" ? e.name.slice(set.name.length).trim() || e.w.label : e.w.label;
    const bud = BUDDY_GUNS.has(w.id) && window.__aimBuddyPanel && !cur.offer ? buddyIcon(w.id) || "none" : "";
    const html = `${looks.length ? `<section class="vcc-looks${looks.length > (innerHeight < 900 ? 5 : 7) ? " is-many" : ""}"><span class="vcc-lab">Finishes<b>${looks.length}</b></span><div role="radiogroup" aria-label="Finish" style="--c:${looks.length === 2 ? 2 : looks.length < 6 ? looks.length - 1 : 3}">${looks.map((s, i) => `<button type="button" role="radio" aria-checked="${s.id === shownLook}" class="vcc-look${lookLabel(looks, i).length > 14 ? " is-long" : ""}${s.id === shownLook ? " is-on" : ""}${s.id === on ? " is-eq" : ""}" data-skin="${esc(s.id)}" style="--i:${i}${s.swatch ? ";--sw:" + esc(s.swatch) : ""}" title="${esc(s.variant)}">${pic(w, s)}<span>${esc(lookLabel(looks, i))}</span><i class="vcc-look-eq">${SVG.check}</i></button>`).join("")}</div></section>` : ""}
      ${others.length ? `<section class="vcc-set"><span class="vcc-lab">${esc(set.name)} set<b>${others.length} more</b></span><div>${others.map((p, i) => `<button type="button" class="vcc-set-i${equipped(p.w) === p.skin.id ? " is-eq" : ""}" data-goto="${p.w.id}" data-skin="${esc(p.skin.id)}" style="--i:${i}${p.skin.swatch ? ";--sw:" + esc(p.skin.swatch) : ""}" title="${esc(p.e.name + (p.skin.variant ? ", " + p.skin.variant : ""))}">${pic(p.w, p.skin)}<span>${esc(short(p.e))}</span><i class="vcc-look-eq">${SVG.check}</i></button>`).join("")}</div>
        ${several.map(p => `<div class="vcc-set-pick" role="radiogroup" aria-label="${esc(p.w.label)} in this set">${p.options.map(e => `<button type="button" role="radio" aria-checked="${e === p.e}" class="${e === p.e ? "is-on" : ""}" data-set-pick="${esc(e.key)}" data-gun="${p.w.id}">${pic(p.w, matchLook(e, w, cur))}<span>${esc(p.w.id === "melee" ? short(e) : e.name.slice(set.name.length).trim() || e.name)}</span></button>`).join("")}</div>`).join("")}
        ${count > 1 ? `<button type="button" class="vc-btn vcc-btn vcc-set-go" data-set${setOn ? " disabled" : ""}>${setOn ? SVG.check + "Set equipped" : "Equip the set"}</button>` : ""}</section>` : ""}
      ${bud ? `<button type="button" class="vcc-budlink" data-tryb title="See this skin with a buddy">${bud === "none" ? ICON("buddy") : `<img alt="" src="/aim-viewmodel/gun-buddy-${esc(bud)}-icon.png">`}<span>Buddy<b>${bud === "none" ? "None" : esc(bud)}</b></span><i>Try on</i></button>` : ""}`;
    if (html === finHtml && host.firstElementChild) return;
    const same = finHtml && host.dataset.of === (cur.family || cur.id);
    finHtml = html; if (same) morph(host, html); else host.innerHTML = html; host.dataset.of = cur.family || cur.id;
    if (!same && !entering) intro(host, "is-swap", 700);
  }

  // ---------- compare: the pinned skin over the one you pick, each with what it has ----------
  function compare(w, cur) {
    const host = page.querySelector(".vcc-cmp"), c = state.cmp, cw = c && WEAPONS.find(x => x.id === c.weapon);
    const a = cw && (cw.skins.find(s => s.id === c.skin) || offers.find(s => s.id === c.skin && s.weapon === cw.id));
    page.toggleAttribute("data-compare", !!a);
    host.hidden = !a;
    if (!a) { state.cmp = null; host.innerHTML = ""; return; }
    const has = (x, s) => { const f = familyOf(x, s), u = upgradesOf(s, f); return (u ? u.levels.map(l => l.label) : []).filter((l, i, all) => l !== "Base look" && all.indexOf(l) === i); };
    const ha = has(cw, a), hb = has(w, cur);
    const side = (x, s, mine, other, cls) => {
      const e = entryOf(x, s), on = equipped(x) === s.id, f = familyOf(x, s);
      return `<section class="vcc-cmp-s ${cls}">${cls === "is-a" ? pic(x, s, "vcc-cmp-img") : ""}
        <div class="vcc-cmp-t"><h2>${esc(s.name)}</h2><p class="vcc-sub">${e?.tier ? `<span class="is-tier"><i class="vcc-pip" style="--tier:${TIERS[e.tier]}"></i>${e.tier}</span>` : ""}<span>${esc(s.variant || x.label)}</span>${f.chromas.length > 1 ? `<span>${f.chromas.length} finishes</span>` : ""}</p>
        ${mine.length ? `<ul>${mine.map(l => `<li class="${other.includes(l) ? "" : "is-only"}">${rungIcon(l)}${esc(l)}</li>`).join("")}</ul>` : ""}</div>
        <div class="vcc-cmp-b">${s.offer ? `<span class="vcc-note">Not downloaded · ${size(s.bytes)}</span>` : wearButton(on ? "on" : "", ` data-cmp-equip="${esc(s.id)}" data-gun="${x.id}"`)}
        ${cls === "is-a" ? '<button type="button" class="vc-btn vcc-btn" data-cmp-swap>Change this one</button>' : ""}</div></section>`;
    };
    morph(host, side(cw, a, ha, hb, "is-a") + '<i class="vcc-cmp-line"></i>' + side(w, cur, hb, ha, "is-b") + `<button type="button" class="vc-btn vcc-btn vcc-cmp-x" data-compare>Close compare<kbd class="vc-kbd">C</kbd></button>`);
  }
  function setCompare(on) {
    if (state.view !== "detail") return;
    setInspect(false);
    if (!on) { state.cmp = null; detail(false); return; }
    state.cmp = { weapon: state.weapon, skin: state.preview };
    // start with something to compare to: the equipped skin, else the neighbour in the reel
    const w = WEAPONS.find(x => x.id === state.weapon), eq = equipped(w);
    if (eq !== state.preview) state.preview = eq;
    else { const i = shown.findIndex(e => e.w === w && e.g.some(s => s.id === eq)), e = [shown[i + 1], shown[i - 1]].find(x => x?.w === w) || shown[i + 1] || shown[i - 1]; if (e) { state.weapon = e.w.id; state.preview = faceOf(e).id; } }
    detail(false); reveal(true);
    intro(page.querySelector(".vcc-cmp"), "is-in", 800);
  }

  // One place every "show this skin" goes through.
  function show(weapon, skin, smooth) {
    if (weapon && weapon !== state.weapon) { state.weapon = weapon; if (state.scope !== "all") { state.scope = weapon; clearFilters(); refilter(); } }
    state.preview = skin;
    detail(false); top();
    if (smooth) reveal(true);
    watchPhotos();
  }
  function clearFilters() {
    Object.assign(state, { query: "", favOnly: false, kind: "", tier: "", hue: "" });
    const q = page?.querySelector(".vcc-q"); if (q) q.value = "";
  }
  const filtered = () => !!(state.query || state.favOnly || state.kind || state.tier || state.hue);

  // ---------- inspect: the chrome steps aside; the render follows the pointer, wheel zooms, drag pans ----------
  function setupInspect(stage) {
    const tilt = stage.querySelector(".vcc-tilt");
    let z = 1, px = 0, py = 0, rx = 0, ry = 0, drag = null, raf = 0;
    const apply = () => { raf = 0; tilt.style.transform = state.inspect ? `translate3d(${px}px,${py}px,0) perspective(1400px) rotateX(${rx}deg) rotateY(${ry}deg) scale(${z})` : ""; };
    const queue = () => { if (!raf) raf = requestAnimationFrame(apply); };
    stage.addEventListener("pointermove", e => {
      if (!state.inspect) return;
      if (drag) { px = drag.x + e.clientX - drag.sx; py = drag.y + e.clientY - drag.sy; }
      else if (!motionOff()) {
        const r = stage.getBoundingClientRect();
        ry = ((e.clientX - r.left) / r.width - .5) * 16; rx = -((e.clientY - r.top) / r.height - .5) * 10;
      }
      queue();
    });
    stage.addEventListener("pointerdown", e => {
      if (!state.inspect || e.button !== 0) return;
      drag = { sx: e.clientX, sy: e.clientY, x: px, y: py };
      stage.setPointerCapture(e.pointerId);
    });
    const stop = () => { drag = null; };
    stage.addEventListener("pointerup", stop); stage.addEventListener("pointercancel", stop);
    stage.addEventListener("wheel", e => {
      if (!state.inspect) return;
      e.preventDefault();
      z = Math.min(stage._vccZoom || 2.4, Math.max(.8, z * (e.deltaY < 0 ? 1.1 : 1 / 1.1)));
      queue();
    }, { passive: false });
    stage.addEventListener("dblclick", () => { if (state.inspect) setInspect(false); });
    stage._vccReset = () => { z = 1; px = py = rx = ry = 0; drag = null; apply(); };
  }
  function setInspect(on) {
    on = !!on && state.view === "detail" && !state.cmp && !!page;
    if (state.inspect === on) return;
    state.inspect = on;
    if (!page) return;
    if (on) { // the stage grows as far as the picture has pixels for it; the wheel goes on to 2 screen pixels per picture pixel
      const hero = page.querySelector(".vcc-hero"), stage = page.querySelector(".vcc-stage"), d = drawn(hero);
      const room = d && hero.naturalWidth ? hero.naturalWidth / d.width : 1.28, k = Math.min(1.28, Math.max(1, room));
      stage.style.setProperty("--insp", k.toFixed(3));
      stage._vccZoom = Math.min(2.4, Math.max(1.3, room * 2 / MAX_UP / k));
    }
    page.toggleAttribute("data-inspect", on);
    page.querySelector(".vcc-insp")?.setAttribute("aria-pressed", String(on));
    page.querySelector(".vcc-stage")?._vccReset?.();
  }

  // ---------- top bar: one tab per weapon, so you jump between guns without going back out ----------
  let tabsHtml = "";
  function top() {
    const v = state.view, host = page.querySelector(".vcc-tabs");
    const list = catalogue(), n = f => list.filter(e => e.kind !== "stock" && e.kind !== "get" && f(e)).length;
    const items = [["loadout", "Loadout", ""], ["all", "All skins", n(() => true)], ...guns().map(w => [w.id, w.label, n(e => e.w === w)]), ...(window.__aimBuddyPanel ? [["buddies", "Buddies", ""]] : [])];
    const html = items.map(([id, label, c]) => `<button type="button" role="tab" class="vcc-tab" data-tab="${id}"><span>${esc(label)}</span>${c === "" ? "" : `<b>${c}</b>`}</button>`).join("") + '<i class="vcc-tab-mark"></i>';
    if (html !== tabsHtml || !host.firstElementChild) { tabsHtml = html; morph(host, html); }
    const cur = v === "overview" ? "loadout" : v === "buddies" ? "buddies" : state.scope;
    let sel = null;
    for (const t of host.querySelectorAll(".vcc-tab")) { const on = t.dataset.tab === cur; t.classList.toggle("is-on", on); t.setAttribute("aria-selected", String(on)); if (on) sel = t; }
    const mark = host.querySelector(".vcc-tab-mark");
    if (sel && sel.offsetWidth) { mark.style.width = "100px"; mark.style.transform = `translate3d(${sel.offsetLeft}px,0,0) scaleX(${sel.offsetWidth / 100})`; }
    status();
  }
  function status() {
    const host = page?.querySelector(".vcc-status");
    if (!host) return;
    if (!store || pauseDialog) { host.innerHTML = ""; return; }
    const have = managed.filter((x, i) => !x.group || managed.findIndex(y => y.group === x.group) === i); // one per skin, not per color
    const bytes = have.reduce((sum, x) => sum + (x.bytes || 0), 0);
    const summary = [];
    if (offers.length) summary.push(offers.length + " to download");
    if (have.length) summary.push(have.length + " downloaded" + (have.every(s => s.bytes) ? " · " + size(bytes) : ""));
    const text = transfer ? (transfer.action === "download" ? "Downloading " : "Removing ") + transfer.name :
      checking ? "Checking available skins…" : warning || summary.join(" · ");
    host.dataset.state = transfer ? "busy" : checking ? "check" : warning ? "warn" : "idle";
    host.innerHTML = !text ? "" : `<i class="vcc-st-dot"></i><span class="vcc-st-msg" title="${esc(text)}">${esc(text)}</span>
      ${transfer?.action === "download" ? '<span class="vcc-st-bar"><progress max="100"></progress><b class="vcc-st-pct"></b></span><button type="button" class="vc-btn vc-btn-sm vc-btn-ghost" data-library="cancel">Cancel</button>' :
        retry && !checking && !transfer ? '<button type="button" class="vc-btn vc-btn-sm" data-library="retry"><i class="vc-chev"></i>Retry</button>' : ""}`;
  }

  // ---------- render / navigation ----------
  function render() {
    if (!page) return;
    if (!page.firstElementChild) shell();
    page.dataset.view = state.view;
    top();
    if (state.view === "overview") overview();
    else if (state.view === "detail") detail(false);
    else if (state.view === "buddies" && window.__aimBuddyPanel) {
      window.__aimBuddyPanel.render(page.querySelector(".vcc-bud"), { weapon: BUDDY_GUNS.has(state.weapon) ? state.weapon : null, skin: state.trySkin });
      backdrop("#6a4fd0");
    }
    drawProgress();
    watchPhotos();
  }
  function leaveBuddies() {
    if (state.view === "buddies") window.__aimBuddyPanel?.dispose();
  }
  function go(view, opts = {}) {
    if (!page) return;
    const prev = state.view;
    setInspect(false);
    if (prev === "buddies" && view !== "buddies") leaveBuddies();
    if (view !== "detail") state.cmp = null;
    if (view === "detail") {
      if (opts.weapon && opts.weapon !== state.weapon) { state.weapon = opts.weapon; state.preview = null; }
      if (prev === "overview" && !opts.keep) state.preview = null; // from the wall: what is equipped, not what was looked at last
      const scope = opts.scope || opts.weapon || (state.scope === "all" ? "all" : state.weapon);
      if (scope !== state.scope || prev === "overview") { state.scope = scope; clearFilters(); }
      if (prev !== "detail") { shownSrc = ""; shownSkin = ""; finHtml = ""; }
    }
    if (view === "buddies") { state.from = prev === "overview" ? "overview" : "detail"; state.trySkin = opts.skin || null; }
    state.view = view;
    page.dataset.view = view;
    document.documentElement.setAttribute("data-vc-collection", view);
    top();
    if (view === "overview") {
      ovHtml = ""; overview();
      if (prev === "detail") snapBack();
      else if (prev === "buddies") intro(page, "is-return", 400); // one short slide back, not the whole entrance again
      else revealOverview();
    } else if (view === "detail") {
      detail(prev !== "detail" || !!opts.tab);
      reveal();
      reelIn();
      if (prev === "overview" && opts.tile) flyOpen(opts.tile);
      else if (prev !== "detail") intro(page, "is-enter", 1500);
    } else {
      render();
      intro(page, "is-enter", 1500);
    }
    readHues();
    drawProgress();
    watchPhotos();
  }
  // the weapon tabs: same page, other gun. The stage swaps like any other skin change.
  function openTab(id) {
    if (id === "loadout") return state.view === "overview" ? undefined : go("overview");
    if (id === "buddies") { if (state.view === "buddies") return; if (!BUDDY_GUNS.has(state.weapon)) { state.weapon = "vandal"; state.preview = null; } return go("buddies"); }
    if (state.view === "detail" && state.scope === id) return;
    if (id === "all") return state.view === "detail" ? rescope("all", state.weapon) : go("detail", { weapon: state.weapon, scope: "all" });
    if (state.view === "detail") return rescope(id, id);
    const bay = state.view === "overview" && page.querySelector(`.vcc-bay[data-bay="${id}"]`);
    go("detail", { weapon: id, tile: bay || undefined });
  }
  function rescope(scope, weapon) {
    if (weapon !== state.weapon || scope !== "all") { state.weapon = weapon; state.preview = null; }
    state.scope = scope; state.cmp = null;
    clearFilters();
    for (const b of cells.values()) b.remove();
    cells.clear();
    page.querySelector(".vcc-reel").scrollLeft = 0;
    const src = shownSrc;
    detail(false); shownSrc = shownSrc || src;
    refilter(); reveal(); reelIn(); top();
  }

  function flyOpen(tile) {
    const img = tile.querySelector(".vcc-b-img"), hero = page.querySelector(".vcc-hero");
    const from = drawn(img), aspect = img.naturalWidth ? img.naturalWidth / img.naturalHeight : 0;
    hero.classList.add("is-await");
    intro(page, "is-enter", 1500);
    page.classList.add("is-flying");
    fly({ src: img.currentSrc || img.src, toSrc: hero.getAttribute("src"), from, to: () => drawn(hero, aspect, img.naturalWidth), ms: 600,
      land: () => { hero.classList.remove("is-await"); if (!page) return; page.classList.replace("is-flying", "is-flown"); const p = page; setTimeout(() => p.classList.remove("is-flown"), 1200); } });
  }
  function snapBack() {
    const hero = page.querySelector(".vcc-hero");
    const from = drawn(hero), aspect = hero.naturalWidth ? hero.naturalWidth / hero.naturalHeight : 0;
    const tile = page.querySelector(`.vcc-bay[data-bay="${state.weapon}"]`);
    const img = tile?.querySelector(".vcc-b-img");
    intro(page, "is-back", 900);
    if (!img || !from) return;
    tile.classList.add("is-await");
    fly({ src: hero.currentSrc || hero.src, toSrc: img.getAttribute("src"), from, to: () => drawn(img, aspect), ms: 520, out: true,
      land: () => { tile.classList.remove("is-await"); intro(tile, "is-landed", 800); } });
  }

  // Esc and the back arrow: one level up.
  function back() {
    if (!page || busy) return;
    if (state.inspect) return setInspect(false);
    if (state.view === "detail" && state.cmp) return setCompare(false);
    if (state.view === "detail" && filtered()) { clearFilters(); refilter(); reveal(); return; }
    if (state.view === "buddies" && state.from === "detail") return go("detail");
    if (state.view !== "overview") return go("overview");
    close();
  }

  // Equip from the weapon page, with the confirmation on the stage and on the reel's cell.
  function wearOne(w, id) {
    const leveled = keepLevel(w, id);
    if (pauseDialog && !(leveled && id === equipped(w))) return applyInRound(w, id);
    equip(w, id);
    detail(false);
    intro(page.querySelector(".vcc-act .vcc-equip"), "is-done", 900);
    intro(page.querySelector(".vcc-stage"), "is-equip", 1000);
    intro(page.querySelector(`.vcc-skin.is-eq[data-weapon="${w.id}"]`), "is-eqpop", 700);
  }

  function onPageClick(e) {
    const t = e.target.closest("button");
    if (!t || !page.contains(t) || busy) return;
    const d = t.dataset;
    if (t.classList.contains("vcc-pause")) { close(); return; }
    if (t.classList.contains("vcc-back")) { back(); return; }
    if (d.library === "cancel" && transfer) return transfer.group ? content.cancel("skin",transfer.group) : store.cancel(transfer.id);
    if (d.library === "retry") return browse(true);
    if ("undo" in d) { const f = undo; undo = null; page.querySelector(".vcc-toast").hidden = true; f?.(); return; }
    if (d.tab) return openTab(d.tab);
    if (state.view === "overview") {
      if (d.quick) {
        const w = WEAPONS.find(x => x.id === d.gun);
        if (w && d.quick !== equipped(w) && pauseDialog) return applyInRound(w, d.quick);
        if (w && d.quick !== equipped(w)) { equip(w, d.quick); overview(); intro(page.querySelector(`.vcc-bay[data-bay="${w.id}"]`), "is-landed", 800); }
      }
      else if (d.load) { const l = loadouts()[+d.load]; if (l) wearAll(l, l.name + " equipped"); }
      else if (d.loadX) {
        const at = +d.loadX, card = t.closest(".vcc-load");
        if (card.classList.contains("is-going")) return;
        card.classList.add("is-going");
        setTimeout(() => {
          const list = loadouts(), [gone] = list.splice(at, 1);
          if (!gone || !page) return;
          keepLoadouts(list); overview();
          toast(gone.name + " deleted", () => { const l = loadouts(); l.splice(at, 0, gone); keepLoadouts(l.slice(0, LOAD_MAX)); overview(); intro(page.querySelectorAll(".vcc-load")[at], "is-new", 600); }, miniArt(gone));
        }, motionOff() ? 0 : 200);
      }
      else if ("loadNew" in d) saveLoadout();
      else if ("shuffle" in d) shuffleLoadout();
      else if ("find" in d) { go("detail", { weapon: state.weapon, scope: "all" }); page.querySelector(".vcc-q")?.focus({ preventScroll: true }); }
      else if (d.weapon === "buddies") openTab("buddies");
      else if (d.weapon && WEAPONS.some(w => w.id === d.weapon)) go("detail", { weapon: d.weapon, tile: t.closest(".vcc-bay") });
      return;
    }
    if (state.view === "buddies") { window.__aimBuddyPanel?.click(t, render); return; }
    const w = WEAPONS.find(x => x.id === state.weapon);
    const action = d.library;
    if (action === "delete") return armDelete(w);
    if (armedDelete) disarmDelete();
    if (action === "download") return changeSkin(w, action);
    if (t.classList.contains("vcc-insp")) return setInspect(!state.inspect);
    if ("compare" in d) return setCompare(!state.cmp);
    if ("cmpSwap" in d) { const c = state.cmp; state.cmp = { weapon: state.weapon, skin: state.preview }; state.weapon = c.weapon; state.preview = c.skin; detail(false); reveal(true); return; }
    if (t.classList.contains("is-equipped")) return intro(t, "is-nod", 420);
    if (d.cmpEquip) { const gun = WEAPONS.find(x => x.id === d.gun); if (gun) { if (pauseDialog) return applyInRound(gun, d.cmpEquip); equip(gun, d.cmpEquip); detail(false); intro(t, "is-done", 900); } return; }
    if ("clear" in d) { clearFilters(); refilter(); reveal(); return; }
    if (t.classList.contains("vcc-ffav")) { state.favOnly = !state.favOnly; refilter(); intro(page.querySelector(".vcc-ffav"), "is-pop", 700); return; }
    if ("kind" in d) { state.kind = d.kind; return refilter(); }
    if (d.tier) { state.tier = state.tier === d.tier ? "" : d.tier; return refilter(); }
    if (d.hue) { state.hue = state.hue === d.hue ? "" : d.hue; return refilter(); }
    if (t.classList.contains("vcc-sort")) { const o = ["", "name", "tier", "finishes"].filter(x => x !== "tier" || inScope().some(y => y.tier)); state.sort = o[(o.indexOf(state.sort) + 1) % o.length]; return refilter(); }
    if (t.classList.contains("vcc-fav")) {
      const cur = w.skins.find(s => s.id === state.preview);
      if (!cur) return;
      const on = toggleFav(w, cur);
      detail(false);
      intro(page.querySelector(".vcc-act .vcc-fav"), on ? "is-pop" : "is-unpop", 760);
      if (on) intro(page.querySelector(".vcc-skin.is-on"), "is-favpop", 600);
      return;
    }
    if (t.classList.contains("vcc-rand")) {
      // one pick per skin (not per finish) out of what the filters show, never the one on the stage
      const pool = shown.filter(x => x.kind !== "get" && !(x.w === w && x.g.some(s => s.id === state.preview))), x = pool[Math.floor(Math.random() * pool.length)];
      if (x) show(x.w.id, faceOf(x).id, true);
      return;
    }
    if ("set" in d) {
      const cur = w.skins.find(s => s.id === state.preview), set = cur && setOf(w, cur);
      if (!set) return;
      const plan = setPlan(w, cur, set), look = familyOf(w, cur).chromas.length > 1 && cur.variant ? ", " + cur.variant : "", levels = localStorage.getItem(LEVELS_KEY);
      setLevels(w, cur, plan); keepLevel(w, cur.id);
      return wearAll({ skins: Object.fromEntries(plan.map(p => [p.w.id, p.skin.id])) }, `${set.name} set equipped${look}`, () => { try { levels === null ? localStorage.removeItem(LEVELS_KEY) : localStorage.setItem(LEVELS_KEY, levels); } catch {} });
    }
    if (d.setPick) {
      const cur = w.skins.find(s => s.id === state.preview), set = cur && setOf(w, cur), e = set?.list.find(x => x.key === d.setPick);
      if (!e) return;
      setPick[set.name + ":" + d.gun] = e.key;
      if (d.gun === w.id) return show(w.id, matchLook(e, w, cur).id); // the stage's own weapon: go to that one
      detail(false); return;
    }
    if ("tryb" in d) return go("buddies", { skin: { weapon: w.id, skin: state.preview } });
    if (d.level) { pickLevel(w, Number(d.level)); detail(false); return; }
    if (d.goto) return show(d.goto, d.skin, true);
    if (d.skin) return show(d.weapon, d.skin);
    if (t.classList.contains("vcc-equip") && !t.disabled && w.skins.some(s => s.id === state.preview)) wearOne(w, state.preview);
  }

  // keys of the weapon page: F inspect, C compare, arrows walk the reel
  function pageKey(e) {
    if (state.view !== "detail" || e.ctrlKey || e.metaKey || e.altKey || e.target.closest?.("input,textarea,[contenteditable]")) return false;
    if (/^f$/i.test(e.key)) { if (!e.repeat && !state.cmp) setInspect(!state.inspect); return true; }
    if (/^c$/i.test(e.key)) { if (!e.repeat) setCompare(!state.cmp); return true; }
    const by = { ArrowLeft: -geo.rows, ArrowRight: geo.rows, ArrowUp: -1, ArrowDown: 1 }[e.key];
    if (!by || state.inspect) return false;
    const at = shown.findIndex(x => x.w.id === state.weapon && x.g.some(s => s.id === state.preview));
    if (/Up|Down/.test(e.key) && at >= 0 && at % geo.rows === (by === 1 ? geo.rows - 1 : 0)) return true; // two rows: up and down stay in the column
    const x = shown[at < 0 ? 0 : Math.max(0, Math.min(shown.length - 1, at + by))];
    if (x) show(x.w.id, faceOf(x).id, true);
    return true;
  }
  function onKey(e) {
    if (!page || e.defaultPrevented) return;
    if (pauseDialog) {
      // the pause dialog owns the keyboard while it is open; text fields handle (and stop) their own keys
      if (e.target.closest?.(".vcc-load-name,.vcc-q")) return;
      if (e.key === "Escape") { e.preventDefault(); if (!e.repeat) back(); }
      else if (pageKey(e)) e.preventDefault();
      e.stopImmediatePropagation();
      return;
    }
    if (e.key === "Escape") {
      if (document.querySelector("dialog[open]") || e.target.closest?.(".vcc-load-name,.vcc-q")) return;
      e.preventDefault(); e.stopImmediatePropagation();
      if (!e.repeat) back();
    } else if (pageKey(e)) { e.preventDefault(); e.stopImmediatePropagation(); }
  }
  window.addEventListener("keydown", onKey, true);

  function open(weapon) {
    if (weapon) { state.weapon = weapon; state.preview = null; }
    if (page) { if (weapon) go("detail", { weapon }); else render(); return; }
    page = document.createElement("section");
    page.className = "vcc vc-root";
    page.setAttribute("aria-label", "Collection");
    page.addEventListener("click", onPageClick);
    Object.assign(state, { inspect: false, cmp: null, trySkin: null, sort: "" }); clearFilters();
    shownSrc = ""; shownSkin = ""; ovHtml = ""; finHtml = ""; barHtml = ""; tabsHtml = ""; cells = new Map(); bgIdx = 0;
    state.view = weapon ? "detail" : "overview"; state.scope = weapon || state.weapon;
    const nav = document.querySelector(".hall-topnav");
    if (nav && !pauseDialog) page.style.setProperty("--vcc-top", Math.round(nav.getBoundingClientRect().bottom) + "px");
    if (pauseDialog) { page.classList.add("is-pause"); pauseDialog.append(page); }
    else {
      document.body.append(page);
      deactivated = [...document.querySelectorAll(".hall-tabs .hall-tab.is-active")].filter((b) => b !== tabButton);
      for (const b of deactivated) b.classList.remove("is-active");
      tabButton?.classList.add("is-active");
    }
    document.documentElement.setAttribute("data-vc-collection", state.view);
    render();
    if (state.view === "detail") { detail(true); reveal(); reelIn(); intro(page, "is-enter", 1500); }
    else revealOverview();
    if (!pauseDialog) readHues();
    if (!pauseDialog && store && !retry && !checking && !transfer) browse();
  }
  function close(instant) {
    if (!page) return;
    flight?.();
    leaveBuddies();
    observer?.disconnect();
    // Retain a few previews across tab changes, without pinning the entire catalog.
    for (const [key,photo] of photos) {
      if (photos.size <= 16) break;
      photos.delete(key);
      photo.ready.then(()=>{ if (photo.url) URL.revokeObjectURL(photo.url); });
    }
    const old = page;
    page = null; state.inspect = false; state.cmp = null; state.view = "overview"; clearTimeout(toastT); undo = null;
    document.documentElement.removeAttribute("data-vc-collection");
    if (instant || pauseDialog || motionOff()) old.remove();
    else { old.classList.add("is-leaving"); old.inert = true; setTimeout(() => old.remove(), 200); }
    if (pauseDialog) {
      pauseDialog.close(); pauseDialog.remove(); pauseDialog = null;
      if (pauseButton) { paintWorn(pauseButton); pauseButton.focus(); }
      pauseButton = null; held = ""; return;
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
    nav.addEventListener("click", (e) => { if (e.target.closest(".hall-tab") && !e.target.closest(".es-col-tab")) close(true); }, true);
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
      if (!pauseButton?.isConnected || document.pointerLockElement) close(true);
      return;
    }
    mountTab();
    mountNote();
    if (page && (!document.querySelector(".hall-root") || document.querySelector(".al-trainer-shell.al-session-active") || document.pointerLockElement)) close(true);
  }
  let queued = false;
  window.__aimWatchPage?.(() => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; check(); }); }, { subtree: true, childList: true });
  check();
})();

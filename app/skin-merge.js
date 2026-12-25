// The same VALORANT skin can be here twice: openVaim's own version (built into Collection, or a CustomSkins
// download) and the import made on this PC (assets-local/skins.json). Collection shows one tile for it.
// Colors are listed as "imported color: openVaim id"; a list means more than one openVaim id plays that color
// (the first one is shown). Nothing here applies while the imported pack is missing.
//
// prefer, per pair:
//   "import" (every pair since 2026-12-21): the import replaces the original's colors, because it has the game's levels
//     and styles. A saved original id plays the matching imported color. Without the imported pack the original shows.
//   "original": openVaim's own skin stays on the tile and the import's copy of each of its colors is
//     hidden; imported colors it lacks join the same tile. A saved import id plays the matching original color.
const ORIGINAL = "original", IMPORT = "import";
const PAIRS = {
  // Built into Collection (app/collection.js). family: the Collection family of the original, if it has one.
  "rgx-11z-pro-vandal-all": {prefer:IMPORT, family:"rgx", colors:{yellow:"rgx-vandal-yellow", blue:"rgx-vandal-blue"}},
  "primordium-vandal-all": {prefer:IMPORT, family:"primordium", colors:{standard:"primordium-vandal", cobalt:"primordium-vandal-cobalt"}},
  "singularity-vandal-all": {prefer:IMPORT, colors:{standard:"singularity-vandal"}},
  "rogue-vandal-all": {prefer:IMPORT, family:"rogue-vandal", colors:{standard:"rogue-vandal", blue:"rogue-vandal-white"}}, // VALORANT's "Blue" is the white gun
  "evori-dreamwings-vandal-all": {prefer:IMPORT, family:"evori-vandal", colors:{pink:"evori-vandal-pink"}},
  "val-solarstride-vandal-all": {prefer:IMPORT, family:"solarstride-vandal", colors:{blue:"solarstride-vandal-blue", black:"solarstride-vandal-purple"}}, // pink lights
  "val-holo-meridian-vandal-all": {prefer:IMPORT, colors:{standard:"holo-meridian-level-2"}},
  "champions-2025-vandal": {prefer:IMPORT, colors:{standard:"vct-2025-vandal"}}, // openVaim's name is wrong: same materials (AK_Midas), VALORANT has no VCT 2025 Vandal
  "blastx-phantom-all": {prefer:IMPORT, colors:{standard:"blastx-phantom"}},
  "oni-phantom-all": {prefer:IMPORT, colors:{standard:"oni-phantom"}},
  "val-recon-phantom-all": {prefer:IMPORT, family:"recon", colors:{standard:"recon-phantom", "red-camo":"recon-phantom-red"}},
  "helix-phantom-all": {prefer:IMPORT, colors:{purple:"helix-phantom-purple"}},
  "phaseguard-ghost-all": {prefer:IMPORT, colors:{blue:"phaseguard-ghost"}},
  "singularity-sheriff-all": {prefer:IMPORT, colors:{standard:"singularity-sheriff"}},
  "prime-guardian-all": {prefer:IMPORT, colors:{standard:"prime-guardian"}},
  "rogue-operator-all": {prefer:IMPORT, colors:{standard:"rogue-operator"}},
  "kuronami-vandal-all": {prefer:IMPORT, family:"kuronami-vandal", colors:{standard:"kuronami-vandal-standard", black:"kuronami-vandal-black-red"}},
  "val-kuronami-sheriff-all": {prefer:IMPORT, family:"kuronami-sheriff", colors:{white:"kuronami-sheriff-white", black:"kuronami-sheriff-black-red"}},
  "gaias-vengeance-vandal-all": {prefer:IMPORT, family:"gaia", colors:{standard:"gaia-vandal-white", blue:"gaia-vandal-blue", orange:"gaia-vandal-orange"}},
  "melee-kuronami-no-yaiba": {prefer:IMPORT, colors:{standard:"kuronami"}},
  "melee-holoflare": {prefer:IMPORT, colors:{standard:"holoflare"}},
  // openVaim downloads (CustomSkins). Matched by the game mesh and materials inside the packs; variant vN is the
  // game's "Variant N". The import's kill banner names the game's code name (Ion = oblivion, CYRAX = syndra, ...).
  "champions-2023-vandal": {prefer:IMPORT, custom:true, colors:{standard:"champions-2023-vandal"}},
  "ion-operator": {prefer:IMPORT, custom:true, colors:{standard:"l4-oblivion-operator"}},
  "cyrax-vandal": {prefer:IMPORT, custom:true, colors:{standard:"l4-cyrax-vandal", red:"l4-cyrax-vandal--v1", yellow:"l4-cyrax-vandal--v2", purple:"l4-cyrax-vandal--v3"}},
  "aemondir-vandal": {prefer:IMPORT, custom:true, colors:{standard:"l3-legion-vandal", silver:"l3-legion-vandal--v1", bronze:"l3-legion-vandal--v2", obsidian:"l3-legion-vandal--v3"}},
  "neo-frontier-vandal": {prefer:IMPORT, custom:true, colors:{standard:"l4-gunslinger2-vandal", gold:"l4-gunslinger2-vandal--v1", silver:"l4-gunslinger2-vandal--v2", copper:"l4-gunslinger2-vandal--v3"}},
  "phaseguard-vandal": {prefer:IMPORT, custom:true, colors:{standard:"l4-phaseguard-vandal", blue:"l4-phaseguard-vandal--v1", black:"l4-phaseguard-vandal--v2", gold:"l4-phaseguard-vandal--v3"}},
  "neo-frontier-sheriff": {prefer:IMPORT, custom:true, colors:{standard:["l4-neo-frontier-sheriff","l1-neo-frontier-sheriff"], gold:"l4-neo-frontier-sheriff--v1", silver:"l4-neo-frontier-sheriff--v2", copper:"l4-neo-frontier-sheriff--v3"}},
  "val-nocturnum-phantom": {prefer:IMPORT, custom:true, colors:{standard:"l4-nocturnum-phantom", black:"l4-nocturnum-phantom--v1", blue:"l4-nocturnum-phantom--v2", yellow:"l4-nocturnum-phantom--v3"}},
  "melee-neo-frontier-axe": {prefer:IMPORT, custom:true, colors:{standard:["l2-neo-frontier-axe","l2-neo-frontier-axe--lv1"], gold:"l2-neo-frontier-axe--v1", silver:"l2-neo-frontier-axe--v2", copper:"l2-neo-frontier-axe--v3"}},
  "melee-oni-claw": {prefer:IMPORT, custom:true, colors:{standard:"l2-oni-melee"}},
  "melee-cyrax-fanblade": {prefer:IMPORT, custom:true, colors:{standard:"l2-syndra-melee", red:"l2-syndra-melee--v1", yellow:"l2-syndra-melee--v2", purple:"l2-syndra-melee--v3"}},
  "melee-suit-of-aeris": {prefer:IMPORT, custom:true, colors:{standard:"l2-skymage-melee", red:"l2-skymage-melee--v1", pink:"l2-skymage-melee--v2", purple:"l2-skymage-melee--v3"}},
  "blackthorn-vandal": {prefer:IMPORT, custom:true, colors:{standard:"l4-rose-vandal", gold:"l4-rose-vandal--v1", blue:"l4-rose-vandal--v2", "purple-shear":"l4-rose-vandal--v3"}},
  "melee-overdrive-blade": {prefer:IMPORT, custom:true, colors:{standard:"l2-overdrive-melee", cobalt:"l2-overdrive-melee--cobalt", bubblegum:"l2-overdrive-melee--bubblegum", onyx:"l2-overdrive-melee--onyx"}},
  "reaver-vandal": {prefer:IMPORT, custom:true, colors:{standard:"l4-soulstealer-vandal", red:"l4-soulstealer-vandal--red", black:"l4-soulstealer-vandal--black", white:"l4-soulstealer-vandal--white"}},
  "melee-wonderstallion-hammer": {prefer:IMPORT, custom:true, colors:{standard:"l2-unicorn-hammer"}},
};
const ids = v => Array.isArray(v) ? v : [v];
const preferOf = (key, prefer) => (prefer?.[key] ?? PAIRS[key]?.prefer) === IMPORT ? IMPORT : ORIGINAL;

// Marks the skins of both lists for Collection (collection.js setInstalled) and saved choices (local-customization.js):
//   sameAs    hidden; this id plays and shows instead
//   replaces  the Collection skin with this id is hidden; this one plays and shows instead
//   adopt     the original (sameAs) has no Collection family: it joins this skin's family and takes its color name
//   wasFamily the tile this skin's favorite was kept under before, so the favorite follows
// list: imported skins. custom: CustomSkins downloads. prefer: optional {pair key: "original" | "import"}.
function mergeSkins(list, hasPack = () => true, custom = [], prefer) {
  const customById = new Map(custom.map(s => [s.id, s]));
  const customTo = new Map(); // CustomSkins id -> imported id that replaces it
  const out = list.map(skin => {
    const pair = PAIRS[skin.family];
    if (!pair || !skin.id.startsWith(skin.family + "-") || !hasPack(skin.id)) return skin;
    const all = Object.values(pair.colors).flatMap(ids);
    const present = pair.custom ? all.filter(id => customById.has(id)) : all;
    if (!present.length) return skin; // the original is not installed: the import stands alone
    const matched = ids(pair.colors[skin.id.slice(skin.family.length + 1)] || []).filter(id => present.includes(id));
    const tile = (pair.custom ? customById.get(present[0]).family : pair.family) || skin.family;
    if (preferOf(skin.family, prefer) === IMPORT) {
      if (!matched.length) return skin;
      const was = tile === skin.family ? matched[0] : tile;
      if (pair.custom) { for (const id of matched) customTo.set(id, skin.id); return {...skin,wasFamily:was}; }
      return {...skin,replaces:matched[0],wasFamily:was};
    }
    const moved = tile === skin.family ? {} : {family:tile,wasFamily:skin.family};
    if (!matched.length) return {...skin,...moved};
    return {...skin,...moved,sameAs:matched[0],...(tile === skin.family ? {adopt:true} : {})};
  });
  const kept = custom.map(skin => customTo.has(skin.id) ? {...skin,sameAs:customTo.get(skin.id)} : skin);
  return [...out, ...kept];
}
// CustomSkins downloads not to offer: their pair prefers the other version, and that one is installed.
function retiredDownloads(list, hasPack = () => true, prefer) {
  const out = new Set(), have = new Set(list.filter(s => hasPack(s.id)).map(s => s.family));
  for (const [key, pair] of Object.entries(PAIRS))
    if (pair.custom && have.has(key) && preferOf(key, prefer) === IMPORT)
      for (const id of Object.values(pair.colors).flatMap(ids)) out.add(id.split("--")[0]);
  return out;
}
module.exports = { PAIRS, ORIGINAL, IMPORT, mergeSkins, retiredDownloads };

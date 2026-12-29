// on-demand-content-v1 (21 Dec 2026): which skin or map every left-out game file belongs to.
// Files without a group are the core: the first start downloads them. Everything else waits until the player
// picks that skin in Collection or a drill on that map (app/content-store.js). A file can be in several groups.
// Anything this does not recognise stays core, so a new file is never missing, only downloaded early.
import fs from "node:fs";
import path from "node:path";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const appDir = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..", "app");
const VIEW = "site/aim-viewmodel/";

// Collection's own list is the one place that knows every built-in skin: [{ weapon, id, group }], default guns left out.
export function builtInSkins(source = fs.readFileSync(path.join(appDir, "collection.js"), "utf8")) {
  const start = source.indexOf("const WEAPONS = ["), end = source.indexOf("\n  ];", start);
  if (start < 0 || end < 0) throw new Error("collection.js: the WEAPONS list was not found");
  // TOP_PLAYER_PART (the engine's skin-state-parts) changes which ids the VCT knives have: take those of both.
  const all = new Map();
  for (const TOP_PLAYER_PART of [false, true]) {
    const weapons = vm.runInNewContext("(" + source.slice(start + "const WEAPONS = ".length, end) + "\n])", { TOP_PLAYER_PART });
    for (const w of weapons) for (const s of w.skins.slice(1)) all.set(s.id, { weapon: w.id, id: s.id, group: s.family || s.id });
  }
  return [...all.values()];
}

// The skins with one engine pack per color, one group per skin: data/skins/collection.json names them, registry.json the
// folders their sounds are in (a skin can use another one's).
export function packSkins(data = path.join(path.dirname(appDir), "native", "data", "skins")) {
  const read = (name) => { try { return JSON.parse(fs.readFileSync(path.join(data, name), "utf8")); } catch (e) { if (e.code === "ENOENT") return null; throw e; } };
  const media = new Map((read("registry.json")?.skins || []).map(s => [s.family, [s.media, ...(s.colorSounds || []).map(c => c.media)].filter(Boolean)]));
  return (read("collection.json") || []).map(s => ({ weapon: s.weapon, id: s.id, group: s.family || s.id, media: media.get(s.family) || [] }));
}
// The group of a file of one of those skins (a pack, a level's look, a sight, a scope, sounds), or null.
export function packSkinOf(skins) {
  const names = new Map(), add = (key, group) => names.set(key, [...new Set([...(names.get(key) || []), group])]);
  for (const s of skins) for (const key of [s.id, s.group, ...s.media]) add(key, s.group);
  const longest = Math.max(0, ...[...names.keys()].map(k => k.length));
  return (rel) => {
    const m = /^native\/assets-local\/(?:content\/(?:viewmodels|sights)|aim-ads\/scope|(?:content\/audio\/)?media)\/([^/]+)/.exec(rel);
    if (m) for (let n = Math.min(m[1].length, longest); n; n--) if ((n === m[1].length || /[-./]/.test(m[1][n])) && names.has(m[1].slice(0, n))) return names.get(m[1].slice(0, n));
    return null;
  };
}

// File names that do not start with a skin's id or family. Several groups: each of them needs the file.
const ALIASES = {
  "ghost-smite": ["smite-ghost"], "champions-native": ["champions-vandal"],
  "champions-2021": ["champions-vandal", "champions-2021-karambit"], "melee-champions-2021": ["champions-2021-karambit"],
  "holo-meridian": ["holo-meridian-level-2"], "meridian-vfx": ["holo-meridian-level-2"],
  "champions-2024": ["champions-2024-blade"], "melee-champions-2024": ["champions-2024-blade"],
  "melee-vct-2025": ["vct-2025-karambit"], "melee-vct-2026": ["vct-2026-sigil"],
  "melee-xenohunter": ["xenohunter-knife"], "ayakashi": ["ayakashi-phantom"], "mystbloom": ["mystbloom-phantom"],
  "kuronami-reflex": ["kuronami-vandal"], "prime-reflex": ["prime-vandal"], "rogue-reflex": ["rogue-vandal"], "rogue-fx": ["rogue-vandal"],
  "evori-reflex": ["evori-vandal"], "evori-familiar": ["evori-vandal"], "oni-reflex": ["oni-phantom"], "oni-silencer": ["oni-phantom"],
  "prelude-chaos-vandal": ["prelude-vandal"], "naru-fx": ["naru-kami"], "reaver-fx": ["reaver-karambit"],
  // No longer in Collection (old saves are moved to other skins): never downloaded.
  "legion-vandal": ["legion-vandal"], "silkleaf-fan": ["silkleaf-fan"], "orange-butterfly": ["orange-butterfly"],
};
// Sounds one skin borrows from another (native/engine/audio/src/bank.cpp, app/local-customization.js).
const BORROWS = { "media/rogue-operator": ["rogue-vandal"], "media/kuronami-vandal-white": ["kuronami-sheriff"] };
// The plain Guardian reloads with this skin's sound.
const CORE = /\/media\/prime-guardian\//;
// Small arenas come with the game, so there is something to play before any map is downloaded.
const ARENAS = /^(aimrush\d+|fastreflex|boxyard)$/;
// The lobby and the Creator draw every map from these, installed or not.
const MAP_PREVIEW = /\.(cover|slice|minimap|settings-preview|layers|collision)\./;

const startsWithName = (name, key) => name === key || (name.startsWith(key) && /[-./]/.test(name[key.length]));

// paths: files under resources/. readText(path) gives a text file's content, or null when it is not on this PC.
// Returns { groups: Map(path -> [group]), info: { group: { ids } } }.
export function groupFiles(paths, { mapIds, skins = builtInSkins(), packSkins: packs = [], readText = () => null }) {
  const names = new Map();
  const add = (key, group) => names.set(key, [...new Set([...(names.get(key) || []), group])]);
  for (const s of skins) { add(s.id, s.group); add(s.group, s.group); }
  for (const [key, list] of Object.entries(ALIASES)) for (const group of list) if (!names.has(key) || !names.get(key).includes(group)) add(key, group);
  const keys = [...names.keys()].sort((a, b) => b.length - a.length);
  const skinOf = (name) => { const key = keys.find(k => startsWithName(name, k)); return key ? names.get(key) : null; };
  const mapOf = (name) => mapIds.find(id => startsWithName(name, id) && !ARENAS.test(id));

  const ofPack = packSkinOf(packs), skinIds = new Set(skins.map(s => s.id));
  const groups = new Map();
  for (const rel of paths) {
    let list = null, m;
    if (CORE.test(rel)) continue;
    const pack = ofPack(rel);
    if (pack && !skinIds.has(path.posix.basename(rel, ".pack"))) { 
      // openVaim's own version of a skin can have its sounds in the same folder.
      const folder = /\/media\/([^/]+)\//.exec(rel)?.[1], own = folder && (names.get(folder) || names.get(folder.replace(/^melee-/, "")));
      groups.set(rel, [...new Set([...(own || []), ...pack])].map(g => "skin:" + g));
      continue;
    }
    if ((m = /^(?:site|base|native\/assets-local)\/aim-maps\/(.+)$/.exec(rel))) {
      const id = !MAP_PREVIEW.test(m[1]) && mapOf(m[1]);
      if (id) list = ["map:" + id];
    } else if ((m = /^native\/assets-local\/(?:content\/maps|(?:content\/audio\/)?media\/ambience)\/(.+)$/.exec(rel))) {
      const id = mapOf(m[1]);
      if (id) list = ["map:" + id];
    } else if ((m = /^(?:site\/aim-viewmodel|native\/assets-local\/(?:aim-viewmodel|content\/viewmodels|content\/sights))\/(.+)$/.exec(rel))) {
      // The small shared scripts stay: skins import each other's.
      if (!rel.endsWith(".mjs")) list = skinOf(m[1]);
    } else if ((m = /^(?:site|native\/assets-local(?:\/content\/audio)?)\/(media\/([^/]+))\/./.exec(rel))) {
      const own = skinOf(m[2]) || skinOf(m[2].replace(/^melee-/, ""));
      if (own) list = [...own, ...(BORROWS[m[1]] || [])];
    }
    if (list) groups.set(rel, list.map(g => g.startsWith("map:") ? g : "skin:" + g));
  }

  // A skin's scripts and json can name a file filed under another skin (shared noise textures, for example).
  // Those are needed by both. Repeat, because the borrowed json can name more.
  const byName = new Map(paths.filter(p => p.startsWith(VIEW)).map(p => [p.slice(VIEW.length), p]));
  const mentions = new Map();
  for (const rel of byName.values()) {
    if (!/\.(json|mjs)$/.test(rel)) continue;
    const text = readText(rel);
    if (!text) continue;
    const found = new Set();
    for (const [, name] of text.matchAll(/["'`/]([\w.-]+\.(?:png|webp|jpg|bin|json))["'`]/g)) if (byName.has(name)) found.add(byName.get(name));
    // A script is core, but what it names belongs to the skin the script is for.
    const users = groups.get(rel) || (rel.endsWith(".mjs") && skinOf(rel.slice(VIEW.length))?.map(g => "skin:" + g));
    mentions.set(rel, { users, found });
  }
  for (let again = true; again;) {
    again = false;
    for (const [rel, { users, found }] of mentions) {
      const from = [...new Set([...(users || []), ...(groups.get(rel) || [])])];
      for (const target of found) {
        const have = groups.get(target);
        if (!have) continue;
        if (!from.length && rel.endsWith(".json")) { groups.delete(target); again = true; continue; } // core json: core file
        const merged = [...new Set([...have, ...from])];
        if (merged.length > have.length) { groups.set(target, merged); again = true; }
      }
    }
  }

  const info = {};
  for (const list of groups.values()) for (const g of list) info[g] ||= { ids: g.startsWith("map:") ? [g.slice(4)] : [...skins, ...packs].filter(s => "skin:" + s.group === g).map(s => s.id) };
  return { groups, info };
}

export const mapIds = () => JSON.parse(fs.readFileSync(path.join(appDir, "site", "local-api", "maps"), "utf8")).maps.map(m => m.id);

export function groupContent(paths) {
  const root = path.dirname(appDir);
  return groupFiles(paths, { mapIds: mapIds(), packSkins: packSkins(), readText: (rel) => {
    try { return fs.readFileSync(path.join(rel.startsWith("site/") ? appDir : root, ...rel.split("/")), "utf8"); } catch { return null; }
  } });
}

// files: [[path, size, originalSize?]] -> app/content-list.json rows [path, size, groups?, originalSize?]. Rows without
// groups are core. originalSize: the same file as older versions shipped it, before it was made smaller; it counts too.
export function writeContentList(files) {
  const { groups, info } = groupContent(files.map(f => f[0]));
  const rows = files.map(([rel, size, original]) => original ? [rel, size, groups.get(rel) || [], original] : groups.has(rel) ? [rel, size, groups.get(rel)] : [rel, size]);
  fs.writeFileSync(path.join(appDir, "content-list.json"), JSON.stringify({ format: 2, groups: info, files: rows }));
  const mb = (list) => (list.reduce((n, f) => n + f[1], 0) / 1048576).toFixed(0) + " MB";
  const core = rows.filter(r => !r[2]?.length);
  console.log(`content-list.json: ${rows.length} files, ${mb(rows)} left out of the setup.`);
  console.log(`First start downloads ${core.length} files (${mb(core)}). On demand: ${Object.keys(info).filter(g => g.startsWith("map:")).length} maps, ` +
    `${Object.keys(info).filter(g => g.startsWith("skin:")).length} skins (${mb(rows.filter(r => r[2]?.length))}).`);
  return rows;
}

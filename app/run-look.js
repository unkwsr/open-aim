// run-look-v1 (22 Dec 2026): a leaderboard run says which skins it was played with, so Watch shows them.
// The recording gets "look": { skins: { vandal: "prime-vandal" }, levels: { family: 1 } }. A gun without an entry had
// its plain look. Runs come from other players, so everything read from one is checked here.
"use strict";
const KEY = /^es-([a-z]{2,16})-skin$/, GUN = /^[a-z]{2,16}$/, ID = /^[a-z0-9][a-z0-9_-]{0,63}$/;
const CHROMA = "es-prelude-chroma", LEVELS = "es-skin-levels", PRELUDE = "prelude-vandal"; // collection.js
const plain = (v) => !!v && typeof v === "object" && !Array.isArray(v);

function clean(look) {
  if (!plain(look) || !plain(look.skins)) return null;
  const pick = (from, key, value) => Object.fromEntries(Object.entries(plain(from) ? from : {}).filter(([k, v]) => key.test(k) && value(v)).slice(0, 200));
  return { skins: pick(look.skins, GUN, (v) => typeof v === "string" && ID.test(v)), levels: pick(look.levels, ID, (v) => Number.isInteger(v) && v >= 1 && v <= 9) };
}
// What the settings of a round (the page's localStorage) equip.
function of(settings) {
  const skins = {};
  for (const [key, id] of Object.entries(settings || {})) {
    const gun = KEY.exec(key)?.[1];
    if (gun) skins[gun] = id === PRELUDE && ["green", "white", "blue"].includes(settings[CHROMA]) ? id + "-" + settings[CHROMA] : id;
  }
  let levels = {};
  try { levels = JSON.parse(settings[LEVELS]); } catch {}
  return clean({ skins, levels });
}
// The guns held in a run, the first one first. skin: an id, or null = plain look. recorded: false for older runs.
function used(run) {
  const look = clean(run?.look), names = [run?.launch?.start || run?.doc?.rules?.weapon];
  for (const e of Array.isArray(run?.events) ? run.events : []) if (e?.kind === "equip" || e?.kind === "buy") names.push(e.weapon);
  const guns = [...new Set(names.filter((n) => typeof n === "string" && GUN.test(n)))].slice(0, 8);
  return { recorded: !!look, guns: guns.map((weapon) => ({ weapon, skin: look?.skins[weapon] || null })) };
}
// The viewer's settings with the player's skins. skins: { weapon: id or null }, only the guns to change.
function wear(settings, skins, levels) {
  const next = { ...settings };
  for (const [gun, id] of Object.entries(plain(skins) ? skins : {})) {
    if (!GUN.test(gun) || (id !== null && !(typeof id === "string" && ID.test(id)))) continue;
    const key = "es-" + gun + "-skin";
    delete next[key];
    if (id === null) continue;
    const chroma = id.startsWith(PRELUDE + "-") ? id.slice(PRELUDE.length + 1) : "";
    next[key] = chroma ? PRELUDE : id;
    if (id.startsWith(PRELUDE)) next[CHROMA] = chroma || "standard";
  }
  if (plain(levels)) next[LEVELS] = JSON.stringify(levels);
  return next;
}
module.exports = { clean, of, used, wear };

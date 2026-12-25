// drill-catalog-v1: every drill the player can put in a playlist, from every source, in one read-only list.
//   window.__aimDrillCatalog.list()      -> Promise of [{ code, name, source, type, map, mapId, installed, author?, note?, ... }]
//     source  "training" (VALORANT Training) | "target" (Target Workshop) | "community" | "yours" (Creator) | "ai" (made by Coach)
//     type    the lobby's type words (Pre-aim, Angle holding, ...); Target Workshop: the task's skill (Flicking, Reaction, ...)
//     mapId   codename as in __aimLobby.drills() ("range" = no VALORANT map)
//     installed  plays without a download. false = a community drill that is not on this PC yet
//   .peek() the list as far as it is known right now   .find(code) one drill   .refresh() read everything again
//   .state  { training, community, downloads }: "" (not read) | "loading" | "ok" | "failed"
//   .covers(mapId) picture addresses, best first   .paint(el, mapId) sets the first one that loads as background
// Event "aim-drill-catalog" on window when the list changed. Also a node module (tests): the pure parts.
(() => {
  const AI = /^AI\s*·\s*/;
  const MAPS = { ascent: "Ascent", bonsai: "Split", triad: "Haven", plummet: "Summit", jam: "Lotus", infinity: "Abyss", rook: "Corrode",
    duality: "Bind", juliett: "Sunset", pitt: "Pearl", port: "Icebox", canyon: "Fracture", foxtrot: "Breeze" };
  const TYPES = { aim: "Pre-aim", hold: "Angle holding", flash: "Anti-flash", moment: "Scenarios", basic: "Fundamentals" };
  const SOURCES = { training: "VALORANT Training", community: "Community", target: "Target Workshop", yours: "Yours", ai: "AI Coach" };
  const DUELS = new Set(["a17a0060000001c0", "a17a0070000001c1", "b07c4a1e8d2f0612", "b07c4a1e8d2f0613", "b07c4a1e8d2f0614", "b07c4a1e8d2f0615"]); // as match-lobby.js
  const lc = (c) => String(c || "").toLowerCase();
  const isAi = (name) => AI.test(String(name || ""));
  const bare = (name) => String(name || "").replace(AI, "");
  function mapName(mapId, code, name) {
    if (/^aimrush/.test(mapId || "") || mapId === "boxyard" || /^Aim Rush\b/i.test(name || "")) return "Aim Rush";
    if (mapId === "fastreflex") return "Aim Reflex";
    if (DUELS.has(code) || (!mapId && /^(ISO|RAZE)\b/.test(name || ""))) return "Agent duels";
    return MAPS[mapId] || (mapId && mapId !== "range" ? mapId[0].toUpperCase() + mapId.slice(1) : "Range");
  }
  // The Target Workshop's own rule for a task's skill (the game's facts.skill), read from its scene.
  function skillOf(doc) {
    const kinds = (a) => new Set((Array.isArray(a?.behaviors) ? a.behaviors : []).map((b) => b?.kind).filter(Boolean));
    if (!doc?.rules) return "";
    if (doc.rules.scoring === "tracking") return "Tracking";
    const actors = new Map((doc.actors || []).map((a) => [a.id, a])), points = [];
    for (const d of doc.dispatchers || []) for (const r of d.routes || []) {
      const k = kinds(actors.get(r.templateId));
      if (r.point === true && !k.has("cross") && !k.has("strafe") && Number.isFinite(r.at?.x) && Number.isFinite(r.at?.y)) points.push(r.at);
    }
    const sp = [...(doc.spawners || [])].sort((a, b) => (b.maxAlive || 0) - (a.maxAlive || 0))[0];
    const k = kinds(sp ? actors.get(sp.actorTemplateId) : actors.get(doc.dispatchers?.[0]?.routes?.[0]?.templateId));
    if (points.length >= 2 && !sp) return "Reaction";
    if (k.has("strafe") || k.has("sway") || k.has("path")) return "Moving";
    if (k.has("blink")) return "Reaction";
    if (!["grid", "area", "slots"].includes(sp?.kind) && points.length >= 2) return "Reaction";
    return "Flicking";
  }
  /** stock = the training list (official, Creator and downloaded drills), community = the workshop's cards, downloads = codes on
   *  this PC, skills = { code: skill } of the target tasks. One entry per share code; a Easy / Hard pair shares `group`. */
  function merge({ stock = [], community = [], downloads = [], skills = {} }) {
    const have = new Set([...downloads].map(lc)), out = new Map(), comm = new Map(community.filter((i) => i?.code).map((i) => [lc(i.code), i]));
    for (const r of stock) {
      const code = r?.shareCode;
      if (!code || out.has(code)) continue;
      const full = String(r.name || ""), studio = /^studio-/.test(r.sceneKey || ""), pub = comm.get(lc(code)), down = have.has(lc(code)) || (!!pub && !studio);
      const source = down ? "community" : studio ? (isAi(full) ? "ai" : "yours") : r.type === "ball" ? "target" : "training";
      const level = /^(Easy|Hard)-(?=\S)/.exec(full)?.[1] || "", base = level ? full.slice(5) : full;
      const name = source === "training" ? /^(ISO|RAZE)\b/.test(base) ? base.replace(" — ", ": ") : base.replace(/^[^—]{2,24} — /, "").replace(/,? pre-aim$/i, "").replace(/,? pre-aim (\(.*\))$/i, " $1") || base : full || "Untitled drill";
      const mapId = r.mapId || "range";
      const e = { code, name, source, type: source === "target" || r.type === "ball" ? skills[code] || "Targets" : TYPES[r.type] || "", map: mapName(r.mapId, code, base), mapId, installed: true,
        group: source === "training" ? `${mapId}|${base.toLowerCase()}` : code, where: r.type === "ball" ? "target" : "lobby", timed: r.type === "moment" };
      if (level) e.level = level;
      const author = source === "community" ? pub?.authorName || r.authorNickname : ""; if (author) e.author = author;
      if (r.description || pub?.description) e.note = String(r.description || pub.description);
      out.set(code, e);
    }
    for (const i of comm.values()) {
      if (out.has(i.code) || out.has(lc(i.code))) continue;
      const mapId = i.mapId || "range";
      const e = { code: i.code, name: i.title || "Untitled creation", source: "community", type: TYPES[i.type] || (i.type === "ball" || !i.mapId ? "Targets" : ""), map: mapName(i.mapId, i.code, ""), mapId,
        installed: have.has(lc(i.code)), group: i.code, where: i.type === "ball" ? "target" : "lobby", timed: i.type === "moment" };
      if (i.authorName) e.author = i.authorName;
      if (i.description) e.note = String(i.description);
      out.set(i.code, e);
    }
    return [...out.values()];
  }
  // Every map's pictures, best first. Some builds lack one of them (Abyss has no lobby picture; map files can still be on
  // their way), so a card walks down the list instead of staying empty.
  function covers(mapId) {
    const id = String(mapId || "range");
    if (id === "range") return ["/local/loading/maps/range.cover.webp", "/local/training-range-thumb.png"];
    const own = { boxyard: "aimrush", aimrush1: "aimrush", aimrush2: "aimrush", fastreflex: "fastaim" }[id] || id;
    return [`/aim-maps/${id}.cover.webp`, `/local/loading/maps/${own}.cover.webp`, `/aim-maps/${id}.slice.webp`, `/aim-maps/${id}.minimap.png`];
  }

  const pure = { AI, MAPS, TYPES, SOURCES, isAi, bare, mapName, skillOf, merge, covers };
  if (typeof window === "undefined") { module.exports = pure; return; }
  if (window.__aimDrillCatalog) return;

  const ITEMS = "/prod-api/api/v1/public/val/aimlab/pw/items", STOCK = "/prod-api/api/v1/public/val/aimlab/workshop", SCENES = "/prod-api/api/v1/public/val/aimlab/scenes/";
  const state = { training: "", community: "", downloads: "" }, raw = { stock: [], community: [], downloads: [], skills: {} };
  let list = [], byCode = new Map(), sig = "", pending = null, readAt = 0;
  const json = async (url) => { const r = await fetch(url); if (!r.ok) throw new Error("HTTP " + r.status); return r.json(); };
  function rebuild() {
    list = merge(raw); byCode = new Map(list.map((d) => [d.code, d]));
    const now = JSON.stringify([list.map((d) => [d.code, d.name, d.type, d.source, d.installed]), state]);
    if (now === sig) return;
    sig = now;
    window.dispatchEvent(new CustomEvent("aim-drill-catalog"));
  }
  async function readStock() {
    if (state.training !== "ok") state.training = "loading";
    try { raw.stock = (await json(STOCK))?.data || []; state.training = "ok"; } catch { if (!raw.stock.length) state.training = "failed"; }
    rebuild();
    await Promise.all(raw.stock.filter((r) => r.type === "ball" && !raw.skills[r.shareCode]).map(async (r) => {
      try { const doc = (await json(SCENES + r.shareCode))?.data?.doc; raw.skills[r.shareCode] = skillOf(typeof doc === "string" ? JSON.parse(doc) : doc); } catch {}
    }));
    rebuild();
  }
  async function readCommunity() {
    if (state.community !== "ok") state.community = "loading";
    const all = [];
    try {
      for (let page = 1; page <= 30; page++) {
        const d = (await json(`${ITEMS}?pageNum=${page}&pageSize=100&sort=LATEST`))?.data;
        all.push(...(d?.list || []));
        if ((d?.list || []).length < 100 || all.length >= (d?.total || 0)) break;
      }
    } catch { all.length = 0; }
    // An empty catalog is what the local server answers when the workshop service can't be reached.
    if (all.length) { raw.community = all; state.community = "ok"; } else if (!raw.community.length) state.community = "failed";
    rebuild();
  }
  async function readDownloads() {
    const get = window.__aimDesktop?.workshop?.downloads;
    if (!get) { state.downloads = "ok"; return; }
    try { raw.downloads = (await get()) || []; state.downloads = "ok"; } catch { state.downloads = "failed"; }
    rebuild();
  }
  function refresh() {
    if (pending) return pending;
    readAt = Date.now();
    return (pending = Promise.all([readStock(), readCommunity(), readDownloads()]).then(() => { pending = null; return list; }));
  }
  const copy = (d) => ({ ...d });
  window.addEventListener("aim-downloads-changed", () => { if (readAt) Promise.all([readDownloads(), readStock()]); });

  const good = new Map(); // mapId -> the first picture that loaded
  function picture(mapId) {
    const id = String(mapId || "range");
    if (!good.has(id)) good.set(id, (async () => {
      for (const src of covers(id)) if (await new Promise((ok) => { const i = new Image(); i.onload = () => ok(true); i.onerror = () => ok(false); i.src = src; })) return src;
      good.delete(id); return "";
    })());
    return good.get(id);
  }
  function paint(node, mapId) { picture(mapId).then((src) => { if (src) node.style.backgroundImage = `url("${src}")`; }); return node; }

  window.__aimDrillCatalog = {
    ...pure, state,
    async list() { if (pending) await pending; else if (!readAt || Date.now() - readAt > 300000 || state.community === "failed") await refresh(); return list.map(copy); },
    peek: () => list.map(copy), find: (code) => (byCode.has(code) || byCode.has(lc(code)) ? copy(byCode.get(code) || byCode.get(lc(code))) : null),
    refresh, picture, paint, get ready() { return !!readAt && !pending; },
  };
})();

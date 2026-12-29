// on-demand-content-v1 (21 Dec 2026): skins and maps that are not part of the first download. content-list.json names
// the group ("skin:prime-vandal", "map:ascent") of every such file (scripts/content-groups.mjs). This keeps track of
// which groups are here, downloads them one after another in the background (also during a round, at a lower speed),
// and deletes them again. Downloading and checking is game-files.js: only missing files, gzip'd, sha256-checked, and a
// stopped download continues where it was.
// CustomSkins/ (skin-updates.js) is separate and unchanged.
const fs = (() => { try { return require("original-fs"); } catch { return require("node:fs"); } })();
const path = require("node:path");
const gameFiles = require("./game-files");

const STATE_FILE = "content-groups.json"; // in the profile: groups the player has, kept across updates
const IN_ROUND_CONNECTIONS = 2, CONNECTIONS = 8;

// list: rows of content-list.json, or null (source checkout, or a build that carries its files): then nothing is
// optional, everything counts as installed and nothing can be deleted.
function createStore({ list, info = {}, resources, userData, version, fetchImpl = globalThis.fetch, inRound = () => false,
  onChange = () => {}, onFiles = () => {}, download = gameFiles.download }) {
  const groups = new Map(), owners = new Map();
  for (const [rel, size, names, original] of list || []) {
    if (!Array.isArray(names) || !names.length) continue;
    owners.set(rel, names);
    for (const id of names) {
      if (!groups.has(id)) groups.set(id, { id, kind: id.slice(0, id.indexOf(":")), ids: info[id]?.ids || [], rows: [], bytes: 0,
        state: "missing", done: 0, total: 0, error: "" });
      const g = groups.get(id);
      g.rows.push([rel, size, names, original]); g.bytes += size;
    }
  }
  const enabled = groups.size > 0;
  const stateFile = path.join(userData, STATE_FILE);
  const file = (rel) => path.join(resources, ...rel.split("/"));
  const missing = (g) => gameFiles.missingFiles(resources, g.rows, true);
  let owned = null;
  try { const v = JSON.parse(fs.readFileSync(stateFile, "utf8")); if (Array.isArray(v.installed)) owned = new Set(v.installed.filter(x => typeof x === "string")); } catch {}
  function save() {
    try { fs.mkdirSync(userData, { recursive: true }); fs.writeFileSync(stateFile + ".tmp", JSON.stringify({ format: 1, installed: [...owned].sort() })); fs.renameSync(stateFile + ".tmp", stateFile); }
    catch (error) { console.warn("Content state:", error.message); }
  }
  const view = (g) => ({ kind: g.kind, id: g.id.slice(g.kind.length + 1), ids: g.ids, state: g.state, bytes: g.bytes, done: g.done, total: g.total, error: g.error });
  const set = (g, change) => { Object.assign(g, change); onChange(view(g)); };

  const queue = [];
  let running = null; // { g, controller }

  if (enabled) {
    // First start of this version for someone who had everything before: what is on disk is theirs.
    const first = !owned;
    owned ||= new Set();
    for (const g of groups.values()) {
      const gaps = missing(g);
      if (!gaps.length) { g.state = "installed"; owned.add(g.id); }
      else if (first && g.rows.some(([rel]) => owners.get(rel).length === 1 && fs.existsSync(file(rel)))) owned.add(g.id);
    }
    save();
  }
  // Groups the player has but whose files changed or went away with an update.
  function repair() { if (enabled) for (const g of groups.values()) if (owned.has(g.id) && g.state === "missing") request(g.id); }

  function request(id) {
    const g = groups.get(id);
    if (!g) return false;
    if (["installed", "queued", "downloading"].includes(g.state)) return true;
    queue.push(g);
    set(g, { state: "queued", done: 0, total: 0, error: "" });
    next();
    return true;
  }
  async function next() {
    if (running || !queue.length) return;
    const g = queue.shift(), controller = new AbortController();
    running = { g, controller };
    set(g, { state: "downloading" });
    try {
      const files = missing(g);
      if (files.length) await download({ version, resources, missing: files, fetchImpl, signal: controller.signal,
        connections: () => inRound() ? IN_ROUND_CONNECTIONS : CONNECTIONS,
        onProgress: ({ done, total }) => { if (!controller.signal.aborted) set(g, { done, total }); } });
      controller.signal.throwIfAborted();
      if (missing(g).length) throw new Error("Some files are still missing. Please try again.");
      owned.add(g.id); save();
      onFiles(g.kind);
      set(g, { state: "installed", error: "" });
    } catch (error) {
      if (controller.signal.aborted) set(g, { state: "missing", done: 0, total: 0 });
      else { const why = gameFiles.explain(error, version); console.warn("Download", g.id, error); set(g, { state: "error", error: why.title + ". " + why.body }); }
    } finally { running = null; next(); }
  }
  function cancel(id) {
    const g = groups.get(id), at = queue.indexOf(g);
    if (!g) return;
    if (at >= 0) { queue.splice(at, 1); set(g, { state: "missing" }); }
    else if (running?.g === g) running.controller.abort();
    else return;
    if (owned.delete(id)) save();
  }
  // Deletes only listed files that no other installed or requested group needs. Throws when Windows keeps one open.
  function remove(id) {
    const g = groups.get(id);
    if (!g || g.state !== "installed") throw new Error("This is not a downloaded skin or map.");
    if (inRound()) throw new Error("Finish the current round first.");
    onFiles(g.kind); // the idle engine lets go of the files
    const needed = (rel) => owners.get(rel).some(o => o !== id && ["installed", "queued", "downloading"].includes(groups.get(o).state));
    owned.delete(id); save();
    let failed = null;
    for (const [rel] of g.rows) {
      if (needed(rel)) continue;
      try { fs.rmSync(file(rel), { force: true, maxRetries: 5, retryDelay: 100 }); } catch (error) { failed = error; }
    }
    set(g, { state: missing(g).length ? "missing" : "installed", done: 0, total: 0, error: "" });
    if (failed) throw failed;
  }
  return {
    enabled, request, cancel, remove, repair,
    snapshot: () => [...groups.values()].map(view),
    get: (id) => groups.has(id) ? view(groups.get(id)) : null,
    // For the updater: which groups an update has to bring along. null = all.
    wanted: () => enabled ? new Set(owned) : null,
    stop() { queue.length = 0; running?.controller.abort(); },
  };
}

let store = null;
const current = () => store;

// Main process: one store per run. trusted(event) = the event comes from the game window's own page.
function register({ app, ipcMain, getWindow, trusted, inRound, engineFilesChanged, fetchImpl }) {
  // A build made on this PC (resources/local-build) has its own files: nothing is optional there.
  // Test runs from source only: AIM_CONTENT_TEST=<folder> stands in for resources/, with its own content-list.json.
  const test = !app.isPackaged && process.env.AIM_CONTENT_TEST ? path.resolve(process.env.AIM_CONTENT_TEST) : null;
  const resources = test || process.resourcesPath;
  const local = !test && (!app.isPackaged || process.platform === "darwin" || fs.existsSync(path.join(resources, "local-build"))); // the Mac: mac-setup.js always keeps every file
  const listFile = path.join(test || __dirname, "content-list.json");
  const list = local ? null : gameFiles.readList(listFile);
  let info = {};
  if (list) try { info = JSON.parse(require("node:fs").readFileSync(listFile, "utf8")).groups || {}; } catch {}
  const send = (state) => { const win = getWindow(); if (win && !win.isDestroyed()) win.webContents.send("aim:content:state", state); };
  store = createStore({ list, info, resources, userData: app.getPath("userData"), version: test ? "9.9.9" : app.getVersion(),
    fetchImpl, inRound, onChange: send, onFiles: engineFilesChanged });
  // Read by preload.js before any page script runs.
  ipcMain.on("aim:content:get", (event) => { event.returnValue = { enabled: store.enabled, groups: store.snapshot() }; });
  const known = (id) => typeof id === "string" && id.length < 100;
  ipcMain.handle("aim:content:download", (event, id) => trusted(event) && known(id) && store.request(id));
  ipcMain.handle("aim:content:cancel", (event, id) => { if (trusted(event) && known(id)) store.cancel(id); });
  ipcMain.handle("aim:content:remove", (event, id) => {
    if (!trusted(event) || !known(id)) return { error: "Request rejected." };
    try { store.remove(id); return { ok: true }; }
    catch (error) { return { error: ["EPERM", "EBUSY", "EACCES"].includes(error.code) ? "Another program is using the files. Wait a moment and try again." : error.message }; }
  });
  app.on("will-quit", () => store.stop());
  return store;
}

module.exports = { createStore, register, current };

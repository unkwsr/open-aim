// coach-switch-v1: Coach is the replay reader, the aim statistics and the connection to Claude and ChatGPT, behind one
// switch: Settings > General > AI coach, off by default. It is not in the setup. Switching it on downloads it
// (coach-package.js, about 17 MB), starts it and connects the assistants on this PC; then the player asks there. Later
// it starts with the lobby and ends with the game, as a utility process: no port, no tray icon, nothing to install.
// Switching it off disconnects the assistants and stops it; its data and the download stay for the next time.
// replays-download-v1: the Replays screen uses the same download as its replay reader, with a switch of its own. With only
// that one on, no assistant is connected and the AI coach stays off.
// Its code is in coach/ (apps/coach/src/embed is the part that runs in the game).
// A build without build/coach-package/coach-package.json (scripts/build-coach.mjs) has no AI coach and shows no trace of it.
"use strict";
const fs = require("node:fs"), path = require("node:path"), os = require("node:os");
const { randomUUID } = require("node:crypto");
const pkg = require("./coach-package");

const MAX_FILES = 500, START_MS = 3000, TIDY_MS = 60000, READY_MS = 90000;
const isVrf = (name) => /\.vrf$/i.test(name);
const homeOf = (env = process.env) => env.VAIM_COACH_HOME || path.join(env.APPDATA || path.join(os.homedir(), "AppData", "Roaming"), "VaimCoach");
// Run from source, the game keeps its player data in test-data/ (main.js), so Coach counts it as a test. This file in
// that folder says that the copy is somebody's real game: Coach then uses the normal data folder and the assistants.
const OWN_GAME = "own-game.json";
const PACKAGE = path.join(__dirname, "build", "coach-package");

function writeJson(file, value) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file + ".tmp", JSON.stringify(value));
  fs.renameSync(file + ".tmp", file);
}
/** The .vrf files behind what was picked: files as they are, folders with one level of subfolders. */
function vrfFiles(picked) {
  const out = [];
  const folder = (dir, deep) => {
    let all = []; try { all = fs.readdirSync(dir, { withFileTypes: true }); } catch {}
    for (const e of all) { if (e.isFile() && isVrf(e.name)) out.push(path.join(dir, e.name)); else if (deep && e.isDirectory()) folder(path.join(dir, e.name), false); }
  };
  for (const p of picked) { try { if (fs.statSync(p).isDirectory()) folder(p, true); else if (isVrf(p)) out.push(p); } catch {} }
  return [...new Set(out.map((p) => path.resolve(p)))].slice(0, MAX_FILES);
}
/** import-queue/<id>.json (vAim-Tools contracts ImportRequest): picked replays wait there until Coach has taken them. */
function queueImport(home, files, now = Date.now()) {
  const id = randomUUID();
  writeJson(path.join(home, "import-queue", id + ".json"), { v: 1, id, createdAt: now, files });
  return id;
}

function setup({ app, ipcMain, dialog, BrowserWindow, getWindow, trusted, web, packageDir = PACKAGE, source = require("./update-release-source.cjs").contentSource(),
  env = process.env, platform, fetchImpl, load = require, log = console.log, startMs = START_MS }) {
  // A test profile keeps Coach's data to itself and never touches the player's replays or their Claude.
  const isolated = !!env.AIM_PROFILE && !fs.existsSync(path.join(env.AIM_PROFILE, OWN_GAME));
  if (isolated) { env.VAIM_COACH_HOME ||= path.join(env.AIM_PROFILE, "VaimCoach"); env.VAIM_DEMOS_DIR ||= path.join(env.AIM_PROFILE, "Demos"); }
  const home = homeOf(env), dir = path.join(home, "app"), switchFile = path.join(home, "switch.json");
  const info = pkg.readInfo(path.join(packageDir, "coach-package.json"), platform);
  // on: the AI coach. replays: the replay reader. either one: Coach runs. goal: which of the two the phase below is about.
  let on = false, replays = false, goal = "ai", coach = null, busy = null, abort = null, readyTimer = 0;
  try { const saved = info ? JSON.parse(fs.readFileSync(switchFile, "utf8")) : {}; on = saved.on === true; replays = saved.replays === true; } catch {}
  const wanted = () => on || replays;
  if (!on && replays) goal = "replays";
  // phase: off | downloading | starting | on | stopping | error
  let now = { phase: wanted() ? "starting" : "off", done: 0, total: 0, message: "" };
  const state = () => ({ available: !!info, on, replays, goal, size: info?.size || 0, downloaded: !!info && pkg.installed(dir, info), ...now });
  function set(change) {
    now = { ...now, ...change };
    const win = getWindow();
    try { win?.webContents.send("aim:coach:state", state()); } catch {}
  }
  const fail = (e) => { clearTimeout(readyTimer); log(`COACH: ${e && e.stack || e}`); set({ phase: "error", message: e?.message || String(e) }); };
  const save = (change) => {
    ({ on, replays } = { on, replays, ...change });
    writeJson(switchFile, { v: 1, on, replays });
  };

  let shown = 0;
  function download() {
    abort = new AbortController();
    set({ phase: "downloading", done: 0, total: info.size, message: "" });
    return pkg.install({ dir, info, url: `${source}v${app.getVersion()}/${info.file}`, fetchImpl, signal: abort.signal,
      local: [path.join(packageDir, info.file)], // a build made on this PC has the file next to it
      onProgress: (done) => { if (Date.now() - shown < 200 && done < info.size) return; shown = Date.now(); set({ done }); } });
  }
  /** connect: the player just switched it on. */
  async function open(connect) {
    if (coach?.running()) {
      if (!connect) return set({ phase: "on" });
      set({ phase: "starting", message: "" });
      await coach.off(); // it ran for the replays only: start again, this time with the assistants
    }
    const from = await download();
    abort.signal.throwIfAborted();
    set({ phase: "starting" });
    if (abort.signal.aborted) throw abort.signal.reason;
    coach ||= load(path.join(from, "main.cjs")).createEmbeddedCoach({ exe: app.getPath("exe"), game: web, source: !app.isPackaged, version: app.getVersion(), isolated, getWindow, log,
      mcp: !env.PORTABLE_EXECUTABLE_FILE, // the portable exe runs from a temporary folder: Claude could not find it later
      onReady: (r) => { clearTimeout(readyTimer); if (now.phase === "stopping" || !wanted()) return; set({ phase: "on", message: r.message }); },
      onFailed: () => { if (wanted() && now.phase !== "stopping") fail(new Error("The AI coach stopped working. Restart the game to try again.")); } });
    if (!coach.start(connect)) throw new Error("The AI coach could not be started. Restart the game and try again.");
    clearTimeout(readyTimer);
    readyTimer = setTimeout(() => { if (now.phase === "starting") fail(new Error("The AI coach takes too long to start. Restart the game and try again.")); }, READY_MS);
    readyTimer.unref?.();
    setTimeout(() => pkg.tidy(dir, info), TIDY_MS).unref?.(); // by then the assistants know the new folder
  }
  /** One change at a time; a second click on the same side does nothing. which: "on" (AI coach) or "replays". */
  function change(which, value) {
    const mine = which === "on" ? "ai" : "replays", other = () => (which === "on" ? replays : on);
    if (!info) return state();
    if (value && busy) { if (goal !== mine) busy.then(() => change(which, true)); return state(); } // one after the other
    if (value && which === "replays" && replays && coach?.running()) return state();
    if (value) {
      goal = mine;
      busy = (async () => {
        const first = which === "on" ? !on : !replays, ran = !!coach?.running();
        try { await open(which === "on" && first); if (first) save({ [which]: true }); }
        catch (e) {
          if (!abort?.signal.aborted) fail(e);
          else if (other() && ran) await open(false).catch(fail); // cancelled, but the other one still needs it
          else set({ phase: "off", message: "" });
        }
        finally { busy = null; }
      })();
      return state();
    }
    if (now.phase === "downloading" && goal === mine) { abort?.abort(new Error("off")); if (which === "on" ? on : replays) save({ [which]: false }); return state(); }
    if (now.phase === "stopping") return state();
    if (which === "replays" && on) { save({ replays: false }); set({}); return state(); } // the AI coach still uses it
    if (which === "on" && !on && goal !== "ai") return state(); // it was off; the replays run
    const wait = busy;
    try { save({ [which]: false }); } catch (e) { fail(e); return state(); }
    abort?.abort(new Error("off"));
    clearTimeout(readyTimer);
    goal = mine;
    set({ phase: "stopping", message: "" });
    busy = (async () => {
      try { await wait; if (which === "on" ? on : replays) save({ [which]: false }); set({ phase: "stopping", message: "" }); await coach?.off(); } catch (e) { log(`COACH: ${e}`); }
      try { if (other()) { goal = which === "on" ? "replays" : "ai"; await open(false); } else set({ phase: "off", message: "" }); }
      catch (e) { fail(e); }
      finally { busy = null; }
    })();
    return state();
  }
  const turn = (value) => change("on", value);
  /** Whatever is switched on, without a change to the switches. */
  const run = () => (wanted() ? change(on ? "on" : "replays", true) : state());

  const guard = (f) => (event, ...a) => { if (!trusted(event)) throw new Error("Not allowed."); return f(event, ...a); };
  ipcMain.on("aim:coach:send", (event, json) => { if (coach && trusted(event)) coach.fromPage(json); });
  ipcMain.handle("aim:coach:state", guard(() => state()));
  ipcMain.handle("aim:coach:switch", guard((_event, value) => turn(value === true)));
  ipcMain.handle("aim:coach:replays", guard((_event, value) => change("replays", value === true)));
  ipcMain.handle("aim:coach:start", guard(() => (wanted() && !coach?.running() ? run() : state())));
  ipcMain.handle("aim:coach:import", guard(async (event, pick) => {
    const none = { ...state(), files: 0, canceled: false };
    if (!info) return none;
    const demos = path.join(env.LOCALAPPDATA || "", "VALORANT", "Saved", "Demos");
    const r = await dialog.showOpenDialog(BrowserWindow.fromWebContents(event.sender), {
      title: pick === "folder" ? "Import a folder of replays" : "Import replays",
      ...(fs.existsSync(demos) ? { defaultPath: demos } : {}),
      ...(pick === "folder" ? { properties: ["openDirectory"] } : { properties: ["openFile", "multiSelections"], filters: [{ name: "VALORANT replays", extensions: ["vrf"] }] }),
    });
    if (r.canceled) return { ...none, canceled: true };
    const files = vrfFiles(r.filePaths);
    if (files.length) { queueImport(home, files); if (coach?.running()) coach.importQueued(); else if (wanted()) run(); else change("replays", true); } // picking replays is using them
    return { ...state(), files: files.length, canceled: false };
  }));
  app.on("will-quit", () => { try { abort?.abort(new Error("off")); coach?.stop(); } catch (e) { log(`COACH: ${e}`); } });
  /** Switched on earlier: it starts once the first page is in. Loading the lobby goes first. */
  function startWith(win) {
    if (wanted()) win.webContents.once("did-finish-load", () => setTimeout(() => run(), startMs).unref?.());
  }
  return { state, turn, replays: (value) => change("replays", value), startWith, idle: () => busy };
}
module.exports = { setup, vrfFiles, queueImport, homeOf, OWN_GAME };

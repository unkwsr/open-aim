// Backups of the player's data: training history, personal bests, settings and
// studio scenes. The game keeps them in Chromium storage inside the app's data
// folder, so a backup is a copy of those storage folders.
//
// - A backup is made at every launch, before the page opens the storage
//   (the last 10 launch backups are kept; manual and imported ones stay).
// - Restoring copies a backup back. Chromium holds the storage open while the app
//   runs, so a restore is scheduled, the app restarts, and it is applied first
//   thing on the next start (after one more backup of the current data).
// - Backups live in "<appData>/AimTrainer-Backups", outside the app's own folder.
//
// settings-move-v1 (22 Dec 2026, WebView2 step 3): without Electron the page's storage is WebView2's, in its own folder
// (webStorage in electron-host.js). Backups look the same in both versions, so each can restore the other's. The first
// start copies Electron's storage over once; Electron's own folder is never changed.
const { app, dialog, session, shell, webStorage } = require("electron"); // webStorage: undefined in Electron
const fs = require("fs");
const path = require("path");

const PROFILE_ENTRIES = [
  "Local Storage", "IndexedDB", "WebStorage", "my-scenarios", "studio-drills",
  "studio-runs", "studio-bots", "shell-settings.json",
];
const KEEP_LAUNCH = 10;
const WEB_DIRS = ["Local Storage", "IndexedDB", "WebStorage"];
const PENDING = "restore-pending.json";

const root = () => path.join(app.getPath("appData"), "AimTrainer-Backups");
const userData = () => app.getPath("userData");
// Where the running version keeps one of PROFILE_ENTRIES.
const live = (name) => path.join(webStorage && WEB_DIRS.includes(name) ? webStorage.dir : userData(), name);

function sizeOf(dir) {
  let total = 0;
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const p = path.join(dir, entry.name);
    total += entry.isDirectory() ? sizeOf(p) : fs.statSync(p).size;
  }
  return total;
}

function stamp(date = new Date()) {
  const p = (n) => String(n).padStart(2, "0");
  return `${date.getFullYear()}-${p(date.getMonth() + 1)}-${p(date.getDate())}_${p(date.getHours())}-${p(date.getMinutes())}-${p(date.getSeconds())}`;
}

// Copies the storage folders from `from` (a backup folder; null = the live data) into a new backup.
function copyInto(from, reason) {
  fs.mkdirSync(root(), { recursive: true });
  let id = `${stamp()} ${reason}`;
  for (let i = 2; fs.existsSync(path.join(root(), id)); i++) id = `${stamp()} ${reason} ${i}`;
  const dest = path.join(root(), id);
  fs.mkdirSync(dest);
  for (const name of PROFILE_ENTRIES) {
    const src = from ? path.join(from, name) : live(name);
    if (fs.existsSync(src)) fs.cpSync(src, path.join(dest, name), { recursive: true });
  }
  fs.writeFileSync(path.join(dest, "backup.json"), JSON.stringify({ created: Date.now(), reason }, null, 2));
  return id;
}

function list() {
  if (!fs.existsSync(root())) return [];
  return fs.readdirSync(root(), { withFileTypes: true })
    .filter((e) => e.isDirectory() && fs.existsSync(path.join(root(), e.name, "Local Storage")))
    .map((e) => {
      const dir = path.join(root(), e.name);
      let info = {};
      try { info = JSON.parse(fs.readFileSync(path.join(dir, "backup.json"), "utf-8")); } catch {}
      return { id: e.name, created: info.created || fs.statSync(dir).mtimeMs, reason: info.reason || "manual", size: sizeOf(dir) };
    })
    .sort((a, b) => b.created - a.created);
}

function pruneLaunchBackups() {
  for (const old of list().filter((b) => b.reason === "launch").slice(KEEP_LAUNCH)) {
    fs.rmSync(path.join(root(), old.id), { recursive: true, force: true });
  }
}

// Replaces the storage folders with the ones in `from`, all or nothing: the backup is
// first copied next to the live folders, then each live folder is renamed aside and
// the copy renamed into place. If anything fails, the live folders are put back.
// (Copying over a folder that could not be fully deleted nests the copy inside it,
// where Chromium never finds it; renames avoid that.)
function swapIn(from, wanted = PROFILE_ENTRIES) {
  const tag = `.restore-${Date.now()}`;
  const names = wanted.filter((name) => fs.existsSync(path.join(from, name)));
  for (const name of names) fs.cpSync(path.join(from, name), live(name) + tag + ".new", { recursive: true });
  const done = [];
  try {
    for (const name of names) {
      if (fs.existsSync(live(name))) fs.renameSync(live(name), live(name) + tag + ".old");
      fs.renameSync(live(name) + tag + ".new", live(name));
      done.push(name);
    }
  } catch (err) {
    for (const name of [...done].reverse()) {
      fs.renameSync(live(name), live(name) + tag + ".failed");
      if (fs.existsSync(live(name) + tag + ".old")) fs.renameSync(live(name) + tag + ".old", live(name));
    }
    const rest = names.find((n) => !done.includes(n));
    if (rest && !fs.existsSync(live(rest)) && fs.existsSync(live(rest) + tag + ".old")) {
      fs.renameSync(live(rest) + tag + ".old", live(rest));
    }
    throw err;
  }
  // The replaced data is already saved as a "before ..." backup.
  for (const name of names) fs.rmSync(live(name) + tag + ".old", { recursive: true, force: true });
}

// settings-move-v1: once, bring over the settings, history and scores of the Electron version. What this version had
// until then stays as a "before move" backup. The mark is also set when there is nothing to move, so a later start
// never replaces newer data.
function moveFromElectron() {
  const mark = path.join(userData(), "webview2", "settings-moved.json");
  if (fs.existsSync(mark)) return;
  const found = fs.existsSync(path.join(userData(), "Local Storage", "leveldb", "CURRENT"));
  if (found) {
    if (fs.existsSync(live("Local Storage"))) copyInto(null, "before move");
    swapIn(userData(), WEB_DIRS);
    console.log("BACKUP: settings and history copied from the Electron version");
  }
  fs.mkdirSync(path.dirname(mark), { recursive: true });
  fs.writeFileSync(mark, JSON.stringify({ at: Date.now(), found }));
}

// Called once at startup, before any window opens the storage.
function onStartup() {
  try {
    if (webStorage) {
      // After a restart the last browser process may still be writing. Leave the storage alone until it is gone.
      if (!webStorage.waitClosed()) throw new Error("the page storage is still in use; nothing was changed");
      moveFromElectron();
    }
    const pendingFile = path.join(root(), PENDING);
    if (fs.existsSync(pendingFile)) {
      // odd-pcs-v1: a damaged marker stayed here and stopped the launch backup at every start.
      let id = null;
      try { id = JSON.parse(fs.readFileSync(pendingFile, "utf-8")).id; } catch {}
      fs.rmSync(pendingFile, { force: true });
      const from = typeof id === "string" && id ? path.join(root(), id) : null;
      if (from && fs.existsSync(path.join(from, "Local Storage"))) {
        copyInto(null, "before restore");
        swapIn(from);
      }
    }
    if (fs.existsSync(live("Local Storage"))) copyInto(null, "launch");
    pruneLaunchBackups();
  } catch (err) {
    console.log(`BACKUP: ${err && err.message}`);
  }
}

function scheduleRestore(id) {
  if (!fs.existsSync(path.join(root(), id, "Local Storage"))) throw new Error("That backup is missing its data.");
  fs.writeFileSync(path.join(root(), PENDING), JSON.stringify({ id }));
  // Quit normally (not app.exit) so Chromium finishes writing the current data first.
  setTimeout(() => { app.relaunch(); app.quit(); }, 300);
}

// While the app runs, Chromium keeps recent localStorage changes in memory for a
// while; write them out before copying the live folders.
async function backUpLive(reason) {
  if (webStorage) await webStorage.flush();
  else {
    session.defaultSession.flushStorageData();
    await new Promise((r) => setTimeout(r, 500));
  }
  return copyInto(null, reason);
}

// IPC handlers for the Backups panel (window.__aimDesktop.backups in preload.js).
function register(ipcMain, getWindow) {
  ipcMain.handle("aim:backups:list", () => list());
  ipcMain.handle("aim:backups:create", () => backUpLive("manual"));
  ipcMain.handle("aim:backups:restore", (_e, id) => scheduleRestore(String(id)));
  ipcMain.handle("aim:backups:open", () => { fs.mkdirSync(root(), { recursive: true }); shell.openPath(root()); });
  ipcMain.handle("aim:backups:export", async (_e, id, locale) => {
    const res = await dialog.showOpenDialog(getWindow(), {
      title: locale === "ru" ? "Выберите папку для резервной копии" : "Choose where to save the backup",
      properties: ["openDirectory", "createDirectory"],
    });
    if (res.canceled || !res.filePaths[0]) return null;
    const source = id ? path.join(root(), String(id)) : path.join(root(), await backUpLive("export"));
    const dest = path.join(res.filePaths[0], `AimTrainer backup ${stamp()}`);
    fs.cpSync(source, dest, { recursive: true });
    shell.showItemInFolder(path.join(dest, "backup.json"));
    return dest;
  });
  ipcMain.handle("aim:backups:import", async (_e, locale) => {
    const res = await dialog.showOpenDialog(getWindow(), {
      title: locale === "ru" ? "Выберите папку с резервной копией AimTrainer" : "Choose an AimTrainer backup folder",
      properties: ["openDirectory"],
    });
    if (res.canceled || !res.filePaths[0]) return null;
    const from = res.filePaths[0];
    if (!fs.existsSync(path.join(from, "Local Storage"))) throw new Error("That folder isn't an AimTrainer backup (no \"Local Storage\" folder inside).");
    const id = copyInto(from, "imported");
    scheduleRestore(id);
    return id;
  });
}

// recover-drills-v1 (19 Dec 2026, user): a drill deleted from Studio is often still in a backup. Every saved copy of
// one Studio file, newest backup first: [{ entry, created }].
function studioDrills(code) {
  if (!/^[a-f0-9]{16}$/.test(String(code))) return [];
  let folders = [];
  try { folders = fs.readdirSync(root(), { withFileTypes: true }).filter((e) => e.isDirectory()); } catch { return []; }
  const found = [];
  for (const { name } of folders) {
    const dir = path.join(root(), name);
    try {
      const entry = JSON.parse(fs.readFileSync(path.join(dir, "studio-drills", `${code}.json`), "utf-8"));
      if (!entry?.drill || !Array.isArray(entry.drill.items) || !entry.item || !entry.scene) continue;
      let created = 0;
      try { created = JSON.parse(fs.readFileSync(path.join(dir, "backup.json"), "utf-8")).created || 0; } catch {}
      found.push({ entry, created: created || fs.statSync(dir).mtimeMs });
    } catch {} // not in this backup, or damaged
  }
  return found.sort((a, b) => b.created - a.created);
}

module.exports = { onStartup, register, studioDrills };

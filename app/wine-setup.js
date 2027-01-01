// wine-setup-v1: first launch of the Linux or Mac app. Downloads the game files and node.exe (and Mach9 on macOS)
// into the engine folder (wine-engine.js ROOT) and checks every one. All versions are pinned: a new one is tested
// first, then changed here. On Linux the Wine itself comes from the system; only node.exe and game files are fetched.
const fs = require("fs");
const path = require("path");
const crypto = require("crypto");
const { execFile } = require("child_process");
const { MAC, ROOT, RESOURCES, wineInstalled } = require("./wine-engine");
const files = require("./game-files");
// Set by build/linux.cjs and build/mac.cjs: the release whose menus are in this app, and the SHA-256 of its file list.
const GAME = require("./package.json").wineGame;
const MACH9 = { name: "Mach9", size: 114815804, sha256: "8919bf14223fe977c82be975122d651f3c5d4e9508d28d2f9ad1a7598b933a25",
  url: "https://github.com/athei/mach9/releases/download/v0.8.1/wine-v0.8.1-macos-arm64.tar.xz", stamp: "mach9/.v0.8.1", team: "WLKUUJD25W" };
// Runs wine-bridge.cjs inside Wine; the same Node version as the game's own Electron.
const NODE_EXE = { name: "node.exe", size: 93882184, sha256: "ba93f9a70bd86fce3ebbb39ec758501458453467aa92a34a0a3602d1e3fc2b9c",
  url: "https://nodejs.org/dist/v24.22.0/win-x64/node.exe", stamp: "node.exe" };
const PARTS = MAC ? [MACH9, NODE_EXE] : [NODE_EXE];
const NOT_NEEDED = new Set(["app.asar", "elevate.exe"]); // the Windows menus and its updater helper
const MANIFEST = path.join(ROOT, `manifest-${GAME.version}.json`);
const at = (...p) => path.join(ROOT, ...p);
const sha256 = (data) => crypto.createHash("sha256").update(data).digest("hex");
const run = (cmd, args) => new Promise((ok, no) => execFile(cmd, args, (err, _out, text) => (err ? no(new Error(`${path.basename(cmd)}: ${text || err.message}`)) : ok())));

function readManifest() {
  try { const data = fs.readFileSync(MANIFEST); return sha256(data) === GAME.manifest ? data : null; } catch { return null; }
}
const wanted = (manifest) => JSON.parse(manifest).files.filter((f) => !NOT_NEEDED.has(f.path));
const missingGame = (manifest) => files.missingFiles(RESOURCES, wanted(manifest).map((f) => [f.path, f.size]));
const missingParts = () => PARTS.filter((p) => !fs.existsSync(at(p.stamp)));

function complete() {
  const manifest = readManifest();
  return wineInstalled() && !!manifest && !missingParts().length && !missingGame(manifest).length;
}

// After an update: files that differ from the previous release's list are removed, so they count as missing even when
// their size stayed the same.
function dropChanged(root, resources, manifest) {
  const now = new Map(JSON.parse(manifest).files.map((f) => [f.path, f.sha256]));
  for (const name of fs.readdirSync(root).filter((n) => /^manifest-[\d.]+\.json$/.test(n))) {
    for (const f of JSON.parse(fs.readFileSync(path.join(root, name))).files) {
      if (!NOT_NEEDED.has(f.path) && now.has(f.path) && now.get(f.path) !== f.sha256) fs.rmSync(path.join(resources, ...f.path.split("/")), { force: true });
    }
    fs.rmSync(path.join(root, name));
  }
}

const damaged = (what) => Object.assign(new Error(`${what} did not pass its check.`), { kind: "damaged" });

// One file over several connections (GitHub is slow per connection), checked before anything uses it.
async function fetchPart(part, signal, onBytes) {
  const step = Math.ceil(part.size / 6);
  const piece = async (start) => {
    const end = Math.min(part.size, start + step) - 1;
    for (let tries = 1; ; tries++) {
      let got = 0;
      try {
        const res = await fetch(part.url, { headers: { Range: `bytes=${start}-${end}` }, signal: AbortSignal.any([signal, AbortSignal.timeout(20 * 60000)]) });
        if (res.status !== 206) throw Object.assign(new Error(`HTTP ${res.status}`), { kind: "server", status: res.status });
        const chunks = [];
        for await (const c of res.body) { chunks.push(c); got += c.length; onBytes(c.length); }
        if (got !== end - start + 1) throw new Error("A download was cut off.");
        return Buffer.concat(chunks);
      } catch (err) {
        onBytes(-got);
        if (signal.aborted || tries >= 4) throw err;
        await new Promise((r) => setTimeout(r, 1000 * tries));
      }
    }
  };
  const data = Buffer.concat(await Promise.all(Array.from({ length: 6 }, (_, i) => piece(i * step))));
  if (sha256(data) !== part.sha256) throw damaged(part.name);
  return data;
}

async function install(part, data) {
  if (!part.team) { fs.writeFileSync(at(part.stamp + ".part"), data); fs.renameSync(at(part.stamp + ".part"), at(part.stamp)); return; }
  const tmp = at("mach9.part"), archive = at("mach9.tar.xz.part");
  fs.rmSync(tmp, { recursive: true, force: true });
  fs.mkdirSync(tmp, { recursive: true });
  try {
    fs.writeFileSync(archive, data);
    await run("/usr/bin/tar", ["-xJf", archive, "-C", tmp]);
    // Signed by the Mach9 developer, and unchanged since.
    await run("/usr/bin/codesign", ["--verify", "--strict", `-R=anchor apple generic and certificate leaf[subject.OU] = "${part.team}"`, path.join(tmp, "wine/wine.app")]);
    fs.writeFileSync(path.join(tmp, path.basename(part.stamp)), "");
    fs.rmSync(at("mach9"), { recursive: true, force: true });
    fs.renameSync(tmp, at("mach9"));
  } finally { fs.rmSync(archive, { force: true }); }
}

async function setup({ signal, onProgress }) {
  if (!wineInstalled()) throw Object.assign(new Error("Wine is not installed"), { kind: "wine" });
  fs.mkdirSync(ROOT, { recursive: true });
  let manifest = readManifest();
  if (!manifest) {
    const res = await fetch(`${require("./update-release-source.cjs").releaseSource().assets}v${GAME.version}/openVaim-manifest.json`, { signal });
    if (!res.ok) throw Object.assign(new Error(`HTTP ${res.status}`), { kind: "server", status: res.status });
    manifest = Buffer.from(await res.arrayBuffer());
    if (sha256(manifest) !== GAME.manifest) throw damaged("The file list");
    dropChanged(ROOT, RESOURCES, manifest);
    fs.writeFileSync(MANIFEST, manifest);
  }
  const parts = missingParts(), game = missingGame(manifest);
  const need = game.reduce((n, f) => n + f.size, 0) + (parts.length ? (MAC ? 1.5e9 : 2e8) : 0) + 1e9;
  const disk = fs.statfsSync(ROOT);
  if (disk.bavail * disk.bsize < need) throw Object.assign(new Error(`${Math.ceil(need / 1e9)} GB needed`), { code: "ENOSPC", path: ROOT });
  const lengths = new Map(wanted(manifest).map((f) => [f.path, f.length]));
  const total = parts.reduce((n, p) => n + p.size, 0) + game.reduce((n, f) => n + lengths.get(f.path), 0);
  let partBytes = 0, gameBytes = 0, last = 0;
  const report = () => { const t = Date.now(); if (t - last > 200) { last = t; onProgress({ done: partBytes + gameBytes, total }); } };
  for (const p of parts) await install(p, await fetchPart(p, signal, (n) => { partBytes += n; report(); }));
  if (game.length) await files.download({ version: GAME.version, resources: RESOURCES, missing: game, signal,
    fetchImpl: (url, init) => (String(url).endsWith("/openVaim-manifest.json") ? Promise.resolve(new Response(manifest)) : fetch(url, init)),
    onProgress: ({ done }) => { gameBytes = done; report(); } });
  if (!complete()) throw new Error("Some files are still missing.");
}

function explain(err) {
  if (err?.kind === "wine") return { title: "Wine is required",
    body: "openVaim on Linux runs rounds through Wine. Install Wine from your distribution (for example `sudo apt install wine` or `sudo pacman -S wine`), then press Try again." };
  const e = files.explain(err, GAME.version);
  if (err?.code === "ENOSPC") e.body = "The first launch needs about 20 GB free. Free some space, then press Try again.";
  if (e.admin) Object.assign(e, { admin: false, body: `macOS blocked writing to ${ROOT}.` });
  return e;
}

// The Windows game's own download window (game-files.js). Resolves when everything is in place; closing it quits.
function open({ app, BrowserWindow, ipcMain }) {
  return new Promise((resolve) => {
    let busy = null, done = false;
    const win = new BrowserWindow({ width: 560, height: 390, useContentSize: true, resizable: false, maximizable: false, fullscreenable: false,
      title: "openVaim setup", backgroundColor: "#0f1923", show: false,
      webPreferences: { preload: path.join(__dirname, "game-files-preload.js"), sandbox: true, contextIsolation: true } });
    const send = (s) => { if (!win.isDestroyed()) win.webContents.send("game-files:state", s); };
    const start = async () => {
      if (busy) return;
      busy = new AbortController();
      send({ status: "connecting" });
      try { await setup({ signal: busy.signal, onProgress: (p) => send({ status: "downloading", ...p }) }); done = true; resolve(); }
      catch (err) { console.warn("Setup:", err); send({ status: "error", ...explain(err) }); }
      finally { busy = null; }
    };
    ipcMain.on("game-files:retry", start);
    ipcMain.on("game-files:quit", () => win.close());
    win.on("closed", () => { if (!done) { busy?.abort(); app.quit(); } });
    win.once("ready-to-show", () => win.show());
    win.webContents.once("did-finish-load", start);
    const icon = "data:image/x-icon;base64," + fs.readFileSync(path.join(__dirname, "build/icon.ico")).toString("base64");
    win.loadURL("data:text/html;charset=utf-8," + encodeURIComponent(files.page({ version: GAME.version, icon })
      .replace("From the official openVaim release on GitHub.",
        MAC ? "From the official openVaim, Mach9 and Node.js releases." : "From the official openVaim and Node.js releases; rounds use your system's Wine.")));
  });
}

module.exports = { complete, open, dropChanged, setup, explain };

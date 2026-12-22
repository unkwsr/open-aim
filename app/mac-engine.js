// mac-engine-v1: runs the Windows round engine (aimval-engine.exe) on macOS through Wine (Mach9, Direct3D 11 on Metal).
// The menus are this native Electron app. The engine only speaks a Windows named pipe, which a Mac process cannot open,
// so mac-bridge.cjs runs inside Wine (a Windows node.exe) and joins that pipe to a loopback socket.
// Everything lives in one folder, no installer and no admin: <engine folder>/{mach9,node.exe,game,m9prefix}.
const fs = require("fs");
const net = require("net");
const path = require("path");
const crypto = require("crypto");
const { spawn, execFile, execFileSync } = require("child_process");

const MAC = process.platform === "darwin";

// The engine folder: OPENVAIM_ENGINE_DIR, else a filled "openVaim-engine" next to the .app, else the app's data folder,
// which mac-setup.js fills on the first launch. A source checkout uses wine-test/.
function findRoot() {
  if (!MAC) return null;
  if (process.env.OPENVAIM_ENGINE_DIR) return path.resolve(process.env.OPENVAIM_ENGINE_DIR);
  const { app } = require("electron");
  if (!app.isPackaged) return path.resolve(__dirname, "../wine-test");
  const beside = path.resolve(process.execPath, "../../../..", "openVaim-engine");
  return fs.existsSync(path.join(beside, "game/resources/native/aimval-engine.exe")) ? beside : path.join(app.getPath("userData"), "engine");
}
const ROOT = findRoot();
const at = (...p) => path.join(ROOT || "/nonexistent", ...p);
const WINE = at("mach9/wine/bin/wine");
const WINESERVER = at("mach9/wine/bin/wineserver");
const PREFIX = at("m9prefix");
const RESOURCES = at("game/resources");
const NODE_EXE = at("node.exe");
const EXE = at("game/resources/native/aimval-engine.exe");

// Wine shows the Mac's / as drive Z: and the prefix's drive_c as C:.
const toWin = (p) => "Z:" + path.resolve(p).replace(/\//g, "\\");
function toMac(p) {
  const m = /^(?:\\\\\?\\)?([a-z]):[\\/](.*)$/i.exec(String(p || ""));
  if (!m) return p;
  const rest = m[2].replace(/\\/g, "/");
  return m[1].toLowerCase() === "z" ? "/" + rest : path.join(PREFIX, "dosdevices", m[1].toLowerCase() + ":", rest);
}

const available = () => MAC && !!ROOT && [WINE, NODE_EXE, EXE].every((f) => fs.existsSync(f));

const wineEnv = (extra = {}) => {
  const env = { ...process.env, WINEPREFIX: PREFIX, WINEDEBUG: "-all,err+all", WINEDLLOVERRIDES: "winemenubuilder.exe,mscoree,mshtml=", ...extra };
  delete env.APPDATA; // the prefix has its own
  return env;
};

// The engine opens these Windows fonts by file name and falls back to a tiny bitmap font without them. Point the names at
// the closest fonts macOS has (Bahnschrift is a DIN face). Links only: no font file is copied or shipped.
const FONTS = { "bahnschrift.ttf": "DIN Alternate Bold.ttf", "arialbd.ttf": "Arial Bold.ttf", "segoeui.ttf": "Arial.ttf", "seguisb.ttf": "Arial Bold.ttf", "segoeuib.ttf": "Arial Bold.ttf" };
function linkFonts() {
  for (const [name, file] of Object.entries(FONTS)) {
    const from = path.join("/System/Library/Fonts/Supplemental", file), to = path.join(PREFIX, "drive_c/windows/Fonts", name);
    try { if (fs.existsSync(from) && !fs.existsSync(to)) fs.symlinkSync(from, to); } catch {}
  }
}

// First run: make the Windows environment (about 15 s), and let the engine draw in points, not Retina pixels (see upscaling).
let prepared = null;
function prepare(log) {
  const run = (args) => new Promise((resolve, reject) => {
    const c = spawn(WINE, args, { env: wineEnv(), stdio: "ignore" });
    c.on("error", reject); c.on("exit", (code) => (code ? reject(new Error(`wine ${args[0]} exit ${code}`)) : resolve()));
  });
  prepared ??= (async () => {
    const stamp = path.join(PREFIX, ".openvaim-v3");
    if (fs.existsSync(stamp)) { linkFonts(); return; }
    log("mac: preparing the Windows environment");
    fs.mkdirSync(PREFIX, { recursive: true });
    await run(["wineboot", "-u"]);
    // CaptureDisplaysForFullscreen: nothing is drawn over a round. The Game Mode banner locked it to the screen's refresh rate,
    // and a shot while the hidden cursor was over the banner clicked it and paused the round.
    for (const [name, value] of [["RetinaMode", "n"], ["CaptureDisplaysForFullscreen", "y"]])
      await run(["reg", "add", "HKCU\\Software\\Wine\\Mac Driver", "/v", name, "/t", "REG_SZ", "/d", value, "/f"]);
    fs.writeFileSync(stamp, "");
    linkFonts();
  })().catch((err) => { prepared = null; throw err; });
  return prepared;
}

// The engine's HUD has fixed pixel sizes: drawn at full Retina resolution it is half size, at ~320 FPS. So it draws at the
// screen's point size and MetalFX scales the picture up to the real pixels: right HUD size, ~445 FPS (M5 Pro, 3456x2234).
function upscaling() {
  const scale = require("electron").screen.getPrimaryDisplay().scaleFactor;
  return scale > 1 ? { DXMT_METALFX_SPATIAL_SWAPCHAIN: "1", DXMT_CONFIG: `d3d11.metalSpatialUpscaleFactor=${scale.toFixed(1)}` } : {};
}

// Starts the bridge and engine. onSocket(sock) gets the engine's message stream, like the named pipe server on Windows.
function launch({ skinEnv, runDir, logDir, log, onSocket, onServerError, onChild }) {
  const token = crypto.randomBytes(24).toString("hex"); // other local programs must not be able to pose as the engine
  let taken = false;
  const server = net.createServer((sock) => {
    let head = Buffer.alloc(0);
    const first = (d) => {
      head = Buffer.concat([head, d]);
      const i = head.indexOf(10);
      if (i < 0 && head.length < 200) return;
      sock.off("data", first);
      if (taken || i < 0 || head.subarray(0, i).toString() !== token) { sock.destroy(); return; }
      taken = true;
      sock.pause();
      if (head.length > i + 1) sock.unshift(head.subarray(i + 1));
      sock.setNoDelay(true);
      onSocket(sock);
      sock.resume();
    };
    sock.on("data", first);
    sock.on("error", () => {});
  });
  server.on("error", onServerError);
  prepare(log).then(() => server.listen(0, "127.0.0.1", () => {
    fs.mkdirSync(runDir, { recursive: true });
    fs.mkdirSync(logDir, { recursive: true });
    const skins = { ...skinEnv };
    if (skins.AIMVAL_SKIN_ROOT) skins.AIMVAL_SKIN_ROOT = toWin(skins.AIMVAL_SKIN_ROOT);
    // mac-bridge.cjs can sit inside app.asar, which the Windows side cannot open.
    const bridge = path.join(logDir, "mac-bridge.cjs");
    fs.writeFileSync(bridge, fs.readFileSync(path.join(__dirname, "mac-bridge.cjs")));
    const out = fs.openSync(path.join(logDir, "wine.log"), "w");
    const child = spawn(WINE, [NODE_EXE, toWin(bridge)], {
      cwd: path.dirname(EXE), stdio: ["ignore", out, out],
      env: wineEnv({
        ...skins,
        ...upscaling(),
        OV_PORT: String(server.address().port), OV_TOKEN: token, OV_EXE: toWin(EXE), OV_LOG: toWin(path.join(logDir, "bridge.log")),
        AIMVAL_PACK_ROOT: toWin(path.join(RESOURCES, "native/assets-local/content")),
        AIMVAL_UPSTREAM: toWin(RESOURCES),
        AIMVAL_ASSETS: toWin(path.join(RESOURCES, "native/assets-local")),
        AIMVAL_RECORD_DIR: toWin(runDir),
        AIMVAL_LOG_DIR: toWin(logDir),
        AIMVAL_NO_CAPTURE_MIRROR: "1", // draws into the menu window, which is not a Windows window here
      }),
    });
    fs.closeSync(out);
    onChild(child);
  })).catch(onServerError);
  return server;
}

// The engine is a separate Mac app, and Windows' SetForegroundWindow cannot pass the menus' focus to it. Bring it forward
// once its window is up; the menus' own window would otherwise cover the round.
const FRONT = `ObjC.import("AppKit");
function run(argv) {
  for (let i = 0; i < 20; i++) {
    const apps = $.NSWorkspace.sharedWorkspace.runningApplications;
    for (let k = 0; k < apps.count; k++) {
      const a = apps.objectAtIndex(k);
      if (Number(a.activationPolicy) === 0 && String(ObjC.unwrap(a.executableURL.path)).startsWith(argv[0])) { a.activateWithOptions(3); return "ok"; }
    }
    delay(0.05);
  }
  return "no engine window";
}`;
function bringForward(log) {
  execFile("/usr/bin/osascript", ["-l", "JavaScript", "-e", FRONT, fs.realpathSync(at("mach9"))], { timeout: 5000 },
    (err, out) => { const r = err ? err.message : out.trim(); if (r !== "ok") log(`mac: focus: ${r}`); });
}

// Only this folder's Wine; other Wine programs have their own server.
function stopAll() {
  if (available()) try { execFileSync(WINESERVER, ["-k"], { env: wineEnv(), timeout: 5000, stdio: "ignore" }); } catch {}
}

// The minimap's default size (190) is small on a Retina MacBook; 320, the engine's own limit, was picked by eye.
// The player's saved setting is not touched.
const DISPLAY_KEY = "al-display-settings-v1";
function retinaSettings(settings, display) {
  let d;
  try { d = JSON.parse(settings[DISPLAY_KEY] || "{}"); } catch { return settings; }
  if (!d || typeof d !== "object" || Array.isArray(d)) return settings;
  const ratio = Math.max(1, display.scaleFactor);
  const size = Number.isFinite(d.minimapSize) ? d.minimapSize : 190;
  return { ...settings, [DISPLAY_KEY]: JSON.stringify({ ...d, minimapSize: Math.min(320, Math.round(size * ratio)) }) };
}

module.exports = { retinaSettings, MAC, ROOT, EXE, RESOURCES, available, launch, bringForward, stopAll, toWin, toMac };

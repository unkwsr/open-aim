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
function prepare() {
  const run = (args) => new Promise((resolve, reject) => {
    const c = spawn(WINE, args, { env: wineEnv(), stdio: "ignore" });
    c.on("error", reject); c.on("exit", (code) => (code ? reject(new Error(`wine ${args[0]} exit ${code}`)) : resolve()));
  });
  prepared ??= (async () => {
    const stamp = path.join(PREFIX, ".openvaim-v3");
    if (fs.existsSync(stamp)) { linkFonts(); return; }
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

// Stands in for net.createServer() in native-round.js: listen(pipe name, ready) makes the Windows environment and opens a
// loopback socket instead of the pipe. onSocket(sock) gets the engine's messages, with their paths as Mac paths.
let link = null; // the newest server and its token, for spawnEngine()
function createServer(onSocket) {
  const token = crypto.randomBytes(24).toString("hex"); // other local programs must not be able to pose as the engine
  let taken = false, closed = false;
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
      onSocket(translated(sock));
      sock.resume();
    };
    sock.on("data", first);
    sock.on("error", () => {});
  });
  const listen = server.listen.bind(server), close = server.close.bind(server);
  server.close = (...args) => { closed = true; return close(...args); };
  server.listen = (_pipe, ready) => {
    prepare().then(() => { if (!closed) listen(0, "127.0.0.1", ready); }, (err) => server.emit("error", err));
    return server;
  };
  link = { server, token };
  return server;
}

// The engine's messages are JSON lines. Files are Windows paths on its side and Mac paths on ours.
const FROM_ENGINE = ["frame", "runFile"], TO_ENGINE = ["watch"];
function translated(sock) {
  const { Duplex } = require("stream");
  const edit = (line, change) => { let m; try { m = JSON.parse(line); } catch { return line; } return change(m) ? JSON.stringify(m) : line; };
  const lines = (onLine) => { let rest = ""; const { StringDecoder } = require("string_decoder"), text = new StringDecoder("utf8");
    return (d) => { rest += typeof d === "string" ? d : text.write(d); const all = rest.split("\n"); rest = all.pop(); return all.map((l) => onLine(l) + "\n").join(""); }; };
  const paths = (m, keys, convert) => keys.filter((k) => typeof m[k] === "string" && m[k]).map((k) => { m[k] = convert(m[k]); }).length > 0;
  const read = lines((l) => edit(l, (m) => paths(m, FROM_ENGINE, toMac)));
  const write = lines((l) => edit(l, (m) => {
    if (["start", "resume", "replay", "restart"].includes(m.type)) bringForward();
    const changed = paths(m, TO_ENGINE, toWin);
    if (!m.storage) return changed;
    m.storage = retinaSettings(m.storage, require("electron").screen.getPrimaryDisplay());
    return true;
  }));
  const out = new Duplex({
    read() { sock.resume(); },
    write(d, _enc, done) { const s = write(d); if (s) sock.write(s, done); else done(); },
    final(done) { sock.end(done); },
    destroy(err, done) { sock.destroy(); done(err); },
  });
  sock.on("data", (d) => { const s = read(d); if (s && !out.push(s)) sock.pause(); });
  sock.on("error", (err) => out.destroy(err));
  sock.on("close", () => out.destroy());
  return out;
}

// Stands in for child_process.spawn(EXE, args, { env }) in native-round.js. The engine settings it is given (AIMVAL_*) are
// passed on with Windows paths; the game's own folders are the engine folder's.
function spawnEngine(_exe, _args, { env: given = {} } = {}) {
  const env = Object.fromEntries(Object.entries(given).filter(([k]) => k.startsWith("AIMVAL_"))
    .map(([k, v]) => [k, path.isAbsolute(String(v)) ? toWin(v) : v]));
  const runDir = given.AIMVAL_RECORD_DIR || at("runs"), logDir = given.AIMVAL_LOG_DIR || path.join(runDir, "../engine-logs");
  for (const dir of [runDir, logDir]) fs.mkdirSync(dir, { recursive: true });
  // mac-bridge.cjs can sit inside app.asar, which the Windows side cannot open.
  const bridge = path.join(logDir, "mac-bridge.cjs");
  fs.writeFileSync(bridge, fs.readFileSync(path.join(__dirname, "mac-bridge.cjs")));
  const out = fs.openSync(path.join(logDir, "wine.log"), "w");
  const child = spawn(WINE, [NODE_EXE, toWin(bridge)], {
    cwd: path.dirname(EXE), stdio: ["ignore", out, out],
    env: wineEnv({
      ...env,
      ...upscaling(),
      OV_PORT: String(link.server.address().port), OV_TOKEN: link.token, OV_EXE: toWin(EXE), OV_LOG: toWin(path.join(logDir, "bridge.log")),
      AIMVAL_PACK_ROOT: toWin(path.join(RESOURCES, "native/assets-local/content")),
      AIMVAL_UPSTREAM: toWin(RESOURCES),
      AIMVAL_ASSETS: toWin(path.join(RESOURCES, "native/assets-local")),
      AIMVAL_RECORD_DIR: toWin(runDir),
      AIMVAL_LOG_DIR: toWin(logDir),
      ...(given.AIMVAL_LANG_DIR ? { AIMVAL_LANG_DIR: toWin(given.AIMVAL_LANG_DIR) } : {}),
      // The engine sets its own DPI mode; 1.6.0 quits when Mach9 has set one before it.
      WINE_COMPATDB: "exe=aimval-engine.exe;dpi_aware=default",
      AIMVAL_NO_CAPTURE_MIRROR: "1", // draws into the menu window, which is not a Windows window here
    }),
  });
  fs.closeSync(out);
  return child;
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
function bringForward() {
  execFile("/usr/bin/osascript", ["-l", "JavaScript", "-e", FRONT, fs.realpathSync(at("mach9"))], { timeout: 5000 },
    (err, out) => { const r = err ? err.message : out.trim(); if (r !== "ok") console.warn(`mac: focus: ${r}`); });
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

module.exports = { MAC, ROOT, EXE, RESOURCES, available, createServer, spawnEngine, stopAll, retinaSettings, toWin, toMac };

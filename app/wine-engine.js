// wine-engine-v1: runs the Windows round engine (aimval-engine.exe) on Linux (system Wine, D3D11 via vkd3d)
// and macOS (Mach9, D3D11 on Metal). The menus are this native Electron app. The engine only speaks a Windows
// named pipe, which a Linux/Mac process cannot open, so wine-bridge.cjs runs inside Wine (a Windows node.exe)
// and joins that pipe to a loopback socket. Everything lives in one folder, no installer and no admin:
// <engine folder>/{node.exe,game,m9prefix|wineprefix}.
const fs = require("fs");
const net = require("net");
const path = require("path");
const crypto = require("crypto");
const { spawn, execFile, execFileSync } = require("child_process");

const MAC = process.platform === "darwin";
const LINUX = process.platform === "linux";
const WINE_PLATFORM = MAC || LINUX;

// The engine folder: OPENVAIM_ENGINE_DIR, else a filled "openVaim-engine" next to the .app/AppImage, else the
// app's data folder, which wine-setup.js fills on the first launch. A source checkout uses wine-test/.
function findRoot() {
  if (!WINE_PLATFORM) return null;
  if (process.env.OPENVAIM_ENGINE_DIR) return path.resolve(process.env.OPENVAIM_ENGINE_DIR);
  const app = electronApp();
  if (!app?.isPackaged) return path.resolve(__dirname, "../wine-test");
  const beside = MAC ? path.resolve(process.execPath, "../../../..", "openVaim-engine")
    : process.env.APPIMAGE ? path.join(path.dirname(process.env.APPIMAGE), "openVaim-engine")
      : path.join(path.dirname(process.execPath), "openVaim-engine");
  return fs.existsSync(path.join(beside, "game/resources/native/aimval-engine.exe")) ? beside : path.join(app.getPath("userData"), "engine");
}
// Outside Electron (plain Node tests and tools) there is no app object; do not load the electron package, whose
// Node entry point downloads the Electron binary and returns a path string.
function electronApp() {
  return process.versions.electron ? require("electron")?.app || null : null;
}
const ROOT = findRoot();
const at = (...p) => path.join(ROOT || "/nonexistent", ...p);
const WINE = MAC ? at("mach9/wine/bin/wine") : (process.env.OPENVAIM_WINE || "wine");
const WINESERVER = MAC ? at("mach9/wine/bin/wineserver") : (process.env.OPENVAIM_WINESERVER || "wineserver");
const PREFIX = at(MAC ? "m9prefix" : "wineprefix");
const RESOURCES = at("game/resources");
const NODE_EXE = at("node.exe");
const EXE = at("game/resources/native/aimval-engine.exe");

function findOnPath(bin) {
  if (path.isAbsolute(bin)) return fs.existsSync(bin) ? bin : null;
  for (const dir of (process.env.PATH || "").split(path.delimiter)) {
    if (!dir) continue;
    const file = path.join(dir, bin);
    try { if (fs.statSync(file).isFile()) return file; } catch {}
  }
  return null;
}
function wineVersion() {
  if (!WINE_PLATFORM || !findOnPath(WINE)) return null;
  try { return execFileSync(WINE, ["--version"], { encoding: "utf8", timeout: 5000 }).trim(); } catch { return null; }
}
const wineInstalled = () => !!wineVersion();

// Wine shows the host's / as drive Z: and the prefix's drive_c as C:.
const toWin = (p) => "Z:" + path.resolve(p).replace(/\//g, "\\");
function toHost(p) {
  const m = /^(?:\\\\\?\\)?([a-z]):[\\/](.*)$/i.exec(String(p || ""));
  if (!m) return p;
  const rest = m[2].replace(/\\/g, "/");
  return m[1].toLowerCase() === "z" ? "/" + rest : path.join(PREFIX, "dosdevices", m[1].toLowerCase() + ":", rest);
}
const toMac = toHost;

const available = () => WINE_PLATFORM && !!ROOT && (MAC ? fs.existsSync(WINE) : wineInstalled()) &&
  [NODE_EXE, EXE].every((f) => fs.existsSync(f));

const wineEnv = (extra = {}) => {
  const env = { ...process.env, WINEPREFIX: PREFIX, WINEDEBUG: "-all,err+all", WINEDLLOVERRIDES: "winemenubuilder.exe,mscoree,mshtml=", ...extra };
  delete env.APPDATA; // the prefix has its own
  return env;
};

// The engine opens these Windows fonts by file name and falls back to a tiny bitmap font without them. Point the
// names at the closest fonts the host has (Bahnschrift is a DIN face). Links only: no font file is copied or shipped.
const FONTS = MAC
  ? { "bahnschrift.ttf": "DIN Alternate Bold.ttf", "arialbd.ttf": "Arial Bold.ttf", "segoeui.ttf": "Arial.ttf",
    "seguisb.ttf": "Arial Bold.ttf", "segoeuib.ttf": "Arial Bold.ttf" }
  : { "bahnschrift.ttf": "DejaVu Sans Condensed:style=Bold", "arialbd.ttf": "Liberation Sans:style=Bold",
    "segoeui.ttf": "Liberation Sans", "seguisb.ttf": "Liberation Sans:style=Bold", "segoeuib.ttf": "Liberation Sans:style=Bold" };
function linkFonts() {
  const dir = path.join(PREFIX, "drive_c/windows/Fonts");
  try { fs.mkdirSync(dir, { recursive: true }); } catch { return; }
  for (const [name, pattern] of Object.entries(FONTS)) {
    let from = pattern;
    if (!MAC) {
      try { from = execFileSync("fc-match", ["-f", "%{file}", pattern], { encoding: "utf8", timeout: 3000 }).trim(); }
      catch { continue; }
    } else from = path.join("/System/Library/Fonts/Supplemental", pattern);
    const to = path.join(dir, name);
    try { if (from && fs.existsSync(from) && !fs.existsSync(to)) fs.symlinkSync(from, to); } catch {}
  }
}

// First run: make the Windows environment (about 15 s), and on the Mac let the engine draw in points, not Retina
// pixels (see upscaling).
let prepared = null;
function prepare() {
  const run = (args) => new Promise((resolve, reject) => {
    const c = spawn(WINE, args, { env: wineEnv(), stdio: "ignore" });
    c.on("error", reject); c.on("exit", (code) => (code ? reject(new Error(`wine ${args[0]} exit ${code}`)) : resolve()));
  });
  prepared ??= (async () => {
    const stamp = path.join(PREFIX, MAC ? ".openvaim-v3" : ".openvaim-v1");
    if (fs.existsSync(stamp)) { linkFonts(); return; }
    fs.mkdirSync(PREFIX, { recursive: true });
    await run(["wineboot", "-u"]);
    if (MAC) {
      // CaptureDisplaysForFullscreen: nothing is drawn over a round. The Game Mode banner locked it to the screen's
      // refresh rate, and a shot while the hidden cursor was over the banner clicked it and paused the round.
      for (const [name, value] of [["RetinaMode", "n"], ["CaptureDisplaysForFullscreen", "y"]])
        await run(["reg", "add", "HKCU\\Software\\Wine\\Mac Driver", "/v", name, "/t", "REG_SZ", "/d", value, "/f"]);
    }
    fs.writeFileSync(stamp, "");
    linkFonts();
  })().catch((err) => { prepared = null; throw err; });
  return prepared;
}

// The Mac engine's HUD has fixed pixel sizes: drawn at full Retina resolution it is half size, at ~320 FPS. So it
// draws at the screen's point size and MetalFX scales the picture up to the real pixels: right HUD size, ~445 FPS
// (M5 Pro, 3456x2234). On Linux Wine renders at the display's native resolution.
function upscaling() {
  if (!MAC) return {};
  const scale = require("electron").screen.getPrimaryDisplay().scaleFactor;
  return scale > 1 ? { DXMT_METALFX_SPATIAL_SWAPCHAIN: "1", DXMT_CONFIG: `d3d11.metalSpatialUpscaleFactor=${scale.toFixed(1)}` } : {};
}

// Stands in for net.createServer() in native-round.js: listen(pipe name, ready) makes the Windows environment and opens a
// loopback socket instead of the pipe. onSocket(sock) gets the engine's messages, with their paths as host paths.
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

// The engine's messages are JSON lines. Files are Windows paths on its side and host paths on ours.
const FROM_ENGINE = ["frame", "runFile"], TO_ENGINE = ["watch"];
function translated(sock) {
  const { Duplex } = require("stream");
  const edit = (line, change) => { let m; try { m = JSON.parse(line); } catch { return line; } return change(m) ? JSON.stringify(m) : line; };
  const lines = (onLine) => { let rest = ""; const { StringDecoder } = require("string_decoder"), text = new StringDecoder("utf8");
    return (d) => { rest += typeof d === "string" ? d : text.write(d); const all = rest.split("\n"); rest = all.pop(); return all.map((l) => onLine(l) + "\n").join(""); }; };
  const paths = (m, keys, convert) => keys.filter((k) => typeof m[k] === "string" && m[k]).map((k) => { m[k] = convert(m[k]); }).length > 0;
  const read = lines((l) => edit(l, (m) => paths(m, FROM_ENGINE, toHost)));
  const write = lines((l) => edit(l, (m) => {
    if (["start", "resume", "replay", "restart"].includes(m.type)) bringForward();
    const changed = paths(m, TO_ENGINE, toWin);
    if (!MAC || !m.storage) return changed;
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

// Stands in for child_process.spawn(EXE, args, { env }) in native-round.js. The engine settings it is given (AIMVAL_*)
// are passed on with Windows paths; the game's own folders are the engine folder's.
function spawnEngine(_exe, _args, { env: given = {} } = {}) {
  const env = Object.fromEntries(Object.entries(given).filter(([k]) => k.startsWith("AIMVAL_"))
    .map(([k, v]) => [k, path.isAbsolute(String(v)) ? toWin(v) : v]));
  const runDir = given.AIMVAL_RECORD_DIR || at("runs"), logDir = given.AIMVAL_LOG_DIR || path.join(runDir, "../engine-logs");
  for (const dir of [runDir, logDir]) fs.mkdirSync(dir, { recursive: true });
  // wine-bridge.cjs can sit inside app.asar, which the Windows side cannot open.
  const bridge = path.join(logDir, "wine-bridge.cjs");
  fs.writeFileSync(bridge, fs.readFileSync(path.join(__dirname, "wine-bridge.cjs")));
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
      // The engine sets its own DPI mode; 1.6.0 quits when Wine has set one before it.
      WINE_COMPATDB: "exe=aimval-engine.exe;dpi_aware=default",
      AIMVAL_NO_CAPTURE_MIRROR: "1", // on macOS it draws into the menu window, which is not a Windows window here
    }),
  });
  fs.closeSync(out);
  return child;
}

// On macOS the engine is a separate app, and Windows' SetForegroundWindow cannot pass the menus' focus to it. Bring
// it forward once its window is up; the menus' own window would otherwise cover the round. On Linux the window
// manager raises the engine's own X11 window.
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
  if (!MAC) return;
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
  if (!MAC) return settings;
  let d;
  try { d = JSON.parse(settings[DISPLAY_KEY] || "{}"); } catch { return settings; }
  if (!d || typeof d !== "object" || Array.isArray(d)) return settings;
  const ratio = Math.max(1, display.scaleFactor);
  const size = Number.isFinite(d.minimapSize) ? d.minimapSize : 190;
  return { ...settings, [DISPLAY_KEY]: JSON.stringify({ ...d, minimapSize: Math.min(320, Math.round(size * ratio)) }) };
}

module.exports = { MAC, LINUX, WINE_PLATFORM, ROOT, EXE, NODE_EXE, RESOURCES, PREFIX, WINE,
  available, wineInstalled, wineVersion, createServer, spawnEngine, stopAll, retinaSettings, toWin, toHost, toMac };

// native-round-v1 (bridge step 4, 8 Dec 2026): play a round in the native engine (aimval.exe, round-only
// mode) instead of the web 3D. Electron keeps all UI; the engine window is owned by the game window, so
// there is one taskbar button. Protocol: native/apps/client/host_link + frame_loop (newline JSON over a pipe,
// we are the pipe server). Page side: native-round-ui.js. Turned on by Video > 3D engine (default Web).
const fs = require("fs");
const net = require("net");
const path = require("path");
const { spawn } = require("child_process");

// native-push is the native test bench since 10 Dec (patch-1, offline only); its assets-local
// and .upstream are junctions into native/.
const NATIVE_ROOT = path.resolve(__dirname, "../../native-push");
const EXE = process.env.AIM_NATIVE_EXE || path.join(NATIVE_ROOT, "build/release/apps/client/aimval.exe");
const NL = "\n";
const BIG_VALUE = 20000; // localStorage values longer than this (history, caches) are not settings

function register({ app, ipcMain, getWindow, itemFor, appId }) {
  const logFile = path.join(app.getPath("userData"), "native-round.log");
  const t0 = Date.now();
  const log = (line) => {
    try { fs.appendFileSync(logFile, `${((Date.now() - t0) / 1000).toFixed(2).padStart(8)} ${line}${NL}`); } catch {}
  };
  try { fs.writeFileSync(logFile, `${new Date().toString()}  exe ${EXE}${NL}`); } catch {}

  let engine = null; // { child, server, sock, hello: Promise, pending }

  const toPage = (message) => {
    const win = getWindow();
    if (win && !win.isDestroyed()) win.webContents.send("aim:native:event", message);
  };

  function send(message) {
    if (!engine || !engine.sock) return false;
    log(`-> ${message.type}${message.drill ? " " + (message.drill.item.shareCode || message.drill.item.name) : ""}`);
    engine.sock.write(JSON.stringify(message) + NL);
    return true;
  }

  function onMessage(m) {
    // studio-take-native-v1: copycat recording rows come every frame; log only the start.
    if (m.type === "studio-take") { if (m.reset) log("<- studio-take (recording started)"); toPage(m); return; }
    // round-record-v1: the per-shot data is large (replay ~100 KB); the log keeps counts only.
    const { shootingErrors, killLog, replay, lives, killFeed, layout, preaim, frame, ...short } = m;
    if (preaim) short.preaimEncounters = preaim.encounters?.length ?? 0;
    if (lives) short.lives = lives.length;
    if (killFeed) short.killFeed = killFeed.length;
    if (replay) short.replaySamples = replay.sampleTick?.length ?? 0;
    if (frame) short.frame = true;
    log(`<- ${JSON.stringify(short)}`);
    // start-preview-v1: "ready" carries the frozen spawn frame for the start screen, like "paused".
    if ((m.type === "paused" || m.type === "ready") && typeof m.frame === "string" && m.frame) {
      try {
        const bytes = fs.readFileSync(m.frame);
        try { fs.unlinkSync(m.frame); } catch {}
        m.frame = `data:image/jpeg;base64,${bytes.toString("base64")}`;
      } catch {
        delete m.frame;
      }
    }
    if (m.type === "hello") engine.helloDone();
    if (m.type === "paused" && (m.reason === "escape" || m.reason === "agent") || m.type === "result" || m.type === "error") {
      const win = getWindow();
      if (win && !win.isDestroyed()) {
        win.show(); win.focus();
        // handback-focus-v1: Windows may refuse the focus while the native window is still the
        // foreground one; check once it has hidden and take it back. (No topmost flip: turning
        // always-on-top off dropped the window behind other apps for ~0.2 s.)
        setTimeout(() => {
          if (win.isDestroyed()) return;
          const before = `focused=${win.isFocused()} visible=${win.isVisible()} enabled=${win.isEnabled()} fullscreen=${win.isFullScreen()}`;
          if (!win.isFocused()) { win.focus(); win.webContents.focus(); }
          log(`handback ${m.type}: ${before} -> focused=${win.isFocused()}`);
        }, m.type === "result" ? 1700 : 400);
      }
    }
    toPage(m);
  }

  function start() {
    const win = getWindow();
    if (!win) return Promise.reject(new Error("no game window"));
    const pipeName = `openvaim-round-${process.pid}`;
    const e = { child: null, server: null, sock: null };
    e.hello = new Promise((resolve, reject) => { e.helloDone = resolve; e.helloFail = reject; });
    engine = e;
    e.server = net.createServer((sock) => {
      e.sock = sock;
      let buf = "";
      sock.setEncoding("utf8");
      sock.on("data", (d) => {
        buf += d;
        for (let i; (i = buf.indexOf(NL)) >= 0;) {
          const line = buf.slice(0, i);
          buf = buf.slice(i + 1);
          try { onMessage(JSON.parse(line)); } catch (err) { log(`bad line: ${err.message}`); }
        }
      });
      sock.on("error", (err) => log(`pipe error ${err.message}`));
      sock.on("close", () => { log("pipe closed"); if (engine === e) e.sock = null; });
    });
    e.server.listen("\\\\.\\pipe\\" + pipeName, () => {
      const hwnd = win.getNativeWindowHandle().readBigUInt64LE(0).toString();
      const args = ["--host-pipe", pipeName, "--owner-hwnd", hwnd, "--app-id", appId];
      log(`spawn ${args.join(" ")}`);
      try {
        e.child = spawn(EXE, args, {
          windowsHide: false,
          env: {
            ...process.env,
            AIMVAL_PACK_ROOT: path.join(NATIVE_ROOT, "assets-local/content"),
            AIMVAL_UPSTREAM: path.resolve(__dirname, "..").replace(/\\/g, "/"),
            AIMVAL_ASSETS: path.join(NATIVE_ROOT, "assets-local"),
          },
        });
      } catch (err) { stop(`spawn failed: ${err.message}`); return; }
      e.child.on("error", (err) => stop(`engine error: ${err.message}`));
      e.child.on("exit", (code) => stop(`engine exit ${code}`));
    });
    e.server.on("error", (err) => stop(`pipe server: ${err.message}`));
    // Setup to hello measured 14-26 s; give it room on slow PCs.
    const timer = setTimeout(() => stop("engine did not start within 90 s"), 90000);
    e.hello.then(() => clearTimeout(timer), () => clearTimeout(timer));
    return e.hello;
  }

  function stop(reason) {
    const e = engine;
    if (!e) return;
    engine = null;
    log(reason);
    e.helloFail(new Error(reason));
    try { e.server.close(); } catch {}
    try { if (e.child && e.child.exitCode === null) e.child.kill(); } catch {}
    toPage({ type: "closed", msg: reason });
  }

  const ensure = () => (engine ? engine.hello : start());
  const available = () => process.platform === "win32" && fs.existsSync(EXE);

  // native-engine-v1: the page's own engine slot (site/local/native-game-bridge.mjs) sends the scene doc the web
  // round would play (rank, shuffle and tweaks already applied) plus the round's brief (code, type, map).
  const NATIVE_TYPES = new Set(["aim", "hold", "flash", "moment", "basic"]);
  // Same list as native engine/sim/src/scene_doc.cpp kMapIds (game-internal map ids).
  const MAPS = new Set(["ascent", "bonsai", "triad", "plummet", "jam", "infinity", "rook", "duality", "juliett", "pitt", "port", "aimrush1", "aimrush2", "fastreflex", "canyon"]);
  function settingsOf(storage) {
    const settings = {};
    for (const [k, v] of Object.entries(storage || {})) {
      if (typeof v === "string" && v.length <= BIG_VALUE) settings[k] = v;
    }
    return settings;
  }
  async function load(doc, brief, storage) {
    if (!available()) throw new Error("native engine not built");
    if (!doc || typeof doc !== "object") throw new Error("no scene");
    await ensure();
    const code = String(brief?.shareCode || "");
    const known = code ? itemFor(code) : null;
    const stamp = new Date().toISOString().slice(0, 19).replace("T", " ");
    const type = String(brief?.type || known?.type || "aim");
    const item = {
      description: "", sort: 0, featured: false, status: 1, playCount: 0, ...(known || {}),
      name: String(doc.meta?.name || brief?.name || known?.name || "Drill"),
      type: NATIVE_TYPES.has(type) ? type : "aim",
      shareCode: code, sceneKey: String(known?.sceneKey || code || "host"),
      createTime: known?.createTime || stamp, updateTime: known?.updateTime || stamp,
    };
    const mapId = doc.environment?.map ?? brief?.mapId ?? known?.mapId;
    if (typeof mapId === "string" && MAPS.has(mapId)) item.mapId = mapId; else delete item.mapId;
    if (typeof item.parSeconds !== "number") delete item.parSeconds;
    if (typeof item.docBytes !== "number") delete item.docBytes;
    const scene = { authorNickname: "", authorUid: "", blockCount: Array.isArray(doc.blocks) ? doc.blocks.length : 0, description: "", doc };
    const settings = settingsOf(storage);
    // No `rank`: the doc already carries the picked (or the drill's own) enemy rank (rank-scene-v1).
    const msg = { type: "load", drill: { item, scene }, storage: settings };
    if (typeof brief?.easyAids === "boolean") msg.easyAids = brief.easyAids; // aim-aids-native-v1
    if (!send(msg)) throw new Error("engine not connected");
    return { ok: true };
  }

  ipcMain.handle("aim:native:state", () => ({ available: available(), running: !!engine }));
  ipcMain.handle("aim:native:warm", async () => {
    if (!available()) return { ok: false };
    try { await ensure(); return { ok: true }; } catch (err) { return { ok: false, msg: err.message }; }
  });
  ipcMain.handle("aim:native:load", async (event, doc, brief, storage) => {
    if (event.sender !== getWindow()?.webContents) return { ok: false, msg: "not the game window" };
    try { return await load(doc, brief, storage); } catch (err) { log(`load failed: ${err.message}`); return { ok: false, msg: err.message }; }
  });
  ipcMain.on("aim:native:cmd", (event, type, storage) => {
    if (event.sender !== getWindow()?.webContents) return;
    // live-settings-v1: resume carries the current settings, so pause-menu changes apply without a restart.
    if (type === "resume" && storage && typeof storage === "object") send({ type, storage: settingsOf(storage) });
    else if (type === "start" || type === "resume" || type === "quit-round" || type === "handback") send({ type });
  });
  app.on("will-quit", () => {
    if (!engine) return;
    send({ type: "shutdown" });
    const child = engine.child;
    setTimeout(() => { try { if (child && child.exitCode === null) child.kill(); } catch {} }, 1500).unref();
  });
}

module.exports = { register };

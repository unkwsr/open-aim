// native-round-v1 (bridge step 4, 8 Dec 2026): play a round in the native engine (aimval-engine.exe, round-only
// mode) instead of the web 3D. Electron keeps all UI; the engine window is owned by the game window, so
// there is one taskbar button. Protocol: native/apps/client/host_link + frame_loop (newline JSON over a pipe,
// we are the pipe server). Page side: native-round-ui.js. Turned on by Video > 3D engine (default Web).
const fs = require("fs");
const net = require("net");
const path = require("path");
const { spawn } = require("child_process");
const mac = process.platform === "darwin" ? require("./mac-engine") : null; // mac-engine-v1: the same engine, through Wine

// native-push is the native test bench since 10 Dec (patch-1, offline only); its assets-local
// and .upstream are junctions into native/.
// installed-layout-v1 (17 Dec 2026): an installed game carries the engine in resources/native (exe, DLLs,
// data/, assets-local/); the web files it reads are resources/site + resources/base (AIMVAL_UPSTREAM).
const { app: { isPackaged: PACKAGED }, engineHost } = require("electron"); // engineHost: web-host-v1, not in Electron
const NATIVE_ROOT = PACKAGED ? path.join(process.resourcesPath, "native") : path.resolve(__dirname, process.env.AIM_NATIVE_ROOT || "../../native-push");
const EXE = process.env.AIM_NATIVE_EXE || path.join(NATIVE_ROOT, PACKAGED ? "aimval-engine.exe" : "build/release/apps/client/aimval-engine.exe");
const UPSTREAM = (PACKAGED ? process.resourcesPath : path.resolve(__dirname, "..")).replace(/\\/g, "/");
const NL = "\n";
const BIG_VALUE = 20000; // localStorage values longer than this (history, caches) are not settings

function register({ app, ipcMain, getWindow, itemFor, shuffleFor, appId }) {
  // run-replay-v1 (16 Dec 2026): the engine writes each finished round's inputs here (runFile in "result");
  // main.js uploads a top-10 one. A "watch" load plays a downloaded run back instead of the player.
  const RUN_DIR = path.join(app.getPath("userData"), "runs");
  // odd-pcs-v1 (19 Dec 2026): the install folder can be read-only, so the engine's log and error text go here.
  const LOG_DIR = path.join(app.getPath("userData"), "engine-logs");
  const lastRuns = new Map(); // share code -> { file, at }
  let pendingWatch = null, watching = null; // { code, file, agent }
  function keepRun(file) {
    const code = /run-([a-f0-9]{16})-\d+\.json$/i.exec(file || "")?.[1]?.toLowerCase();
    if (code) lastRuns.set(code, { file, at: Date.now() });
    try { // keep the newest 30
      const all = fs.readdirSync(RUN_DIR).filter((f) => /^run-.*\.json$/.test(f))
        .map((f) => ({ f, t: fs.statSync(path.join(RUN_DIR, f)).mtimeMs })).sort((a, b) => b.t - a.t);
      for (const old of all.slice(30)) { try { fs.unlinkSync(path.join(RUN_DIR, old.f)); } catch {} }
    } catch {}
  }
  const logFile = path.join(app.getPath("userData"), "native-round.log");
  const t0 = Date.now();
  const log = (line) => {
    try { fs.appendFileSync(logFile, `${((Date.now() - t0) / 1000).toFixed(2).padStart(8)} ${line}${NL}`); } catch {}
  };
  try { fs.writeFileSync(logFile, `${new Date().toString()}  exe ${EXE}${NL}`); } catch {}

  let inRound = false, skinPaused = false;
  let skinRequest = 0, pendingSkin = null;
  const SKIN_WEAPONS = new Set(["classic", "shorty", "frenzy", "ghost", "bandit", "sheriff",
    "stinger", "spectre", "bucky", "judge", "bulldog", "guardian", "warden", "phantom", "vandal",
    "marshal", "outlaw", "operator", "ares", "odin", "melee"]);
  function settleSkin(ok) {
    if (!pendingSkin) return;
    const request = pendingSkin;
    pendingSkin = null;
    clearTimeout(request.timer);
    request.resolve(ok);
  }
  let engine = null; // { child, server, sock, hello: Promise, pending }
  // gpu-card-v1: the card the rounds are drawn with and whether NVIDIA Reflex works on it. The engine says so in "hello". Until
  // then only a PC without any NVIDIA card is certain; null = not known yet.
  let gpu = null;
  Promise.resolve().then(() => app.getGPUInfo("basic")).then((info) => {
    const ids = (info?.gpuDevice ?? []).map((d) => d.vendorId);
    if (!gpu && ids.some((id) => id === 0x1002 || id === 0x8086) && !ids.includes(0x10de)) { gpu = { name: "", vendor: ids[0], reflex: false }; toPage({ type: "gpu", gpu }); }
  }).catch(() => {});
  // handback-race-v1: the delayed focus re-check below must not fire once a new round has
  // started, or it pulls focus off the playing game window and the round pauses ("focus").
  let handbackTimer = null;
  const ROUND_STARTERS = new Set(["start", "resume", "replay", "restart", "load"]);

  const toPage = (message) => {
    const win = getWindow();
    if (win && !win.isDestroyed()) win.webContents.send("aim:native:event", message);
  };

  function send(message) {
    if (!engine || !engine.sock) return false;
    if (ROUND_STARTERS.has(message.type) || message.type === "quit-round" || message.type === "shutdown") {
      skinPaused = false;
      settleSkin(false);
    }
    if (ROUND_STARTERS.has(message.type)) inRound = true;
    if (message.type === "quit-round") inRound = false;
    if (handbackTimer && ROUND_STARTERS.has(message.type)) {
      clearTimeout(handbackTimer);
      handbackTimer = null;
      log("handback re-check cancelled (new round)");
    }
    log(`-> ${message.type}${message.drill ? " " + (message.drill.item.shareCode || message.drill.item.name) : ""}`);
    // odd-pcs-v1: a drill name cut in the middle of an emoji leaves half a character, which the engine cannot read
    // (the drill then never loaded). JSON.stringify writes such halves as \udxxx; send the "unknown" character instead.
    const json = JSON.stringify(message).replace(/\\\\|\\ud[89a-f][0-9a-f]{2}/g, (m) => (m === "\\\\" ? m : "\ufffd"));
    engine.sock.write(json + NL);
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
    if (m.type === "skin-ready") {
      if (pendingSkin?.request === m.request && pendingSkin.engine === engine && typeof m.ok === "boolean")
        settleSkin(m.ok);
      return;
    }
    if (m.type === "error" && m.for === "prepare-skin") {
      // A refused/unsupported skin request does not terminate the paused round.
      if (m.request === undefined || pendingSkin?.request === m.request) settleSkin(false);
      return;
    }
    if (m.type === "paused") skinPaused = true;
    else if (m.type === "ready" || m.type === "restarted" || m.type === "result" || m.type === "error") {
      skinPaused = false;
      settleSkin(false);
    }
    if (m.type === "hello") {
      if (m.gpu && typeof m.gpu.name === "string") gpu = { name: m.gpu.name.trim().slice(0, 80), vendor: m.gpu.vendor, reflex: m.gpu.reflex === true }; // gpu-card-v1
      engine.helloDone();
    }
    if (m.type === "result" || (m.type === "error" && m.for === "load")) inRound = false;
    if (m.type === "result") {
      if (m.runFile) keepRun(m.runFile);
      if (m.watch && watching) {
        const win = getWindow();
        const detail = { code: watching.code, place: watching.place, name: watching.name, verified: !!m.watch.verified, recorded: m.watch.recorded?.score ?? null, got: m.score ?? null, played: m.watch.played, inputs: m.watch.inputs, tick: m.watch.tick };
        log(`watch result ${JSON.stringify(detail)}`);
        try { win?.webContents.executeJavaScript(`window.dispatchEvent(new CustomEvent("aim-watch-result",{detail:${JSON.stringify(detail)}}))`); } catch {}
      }
    }
    // focus-return-v1: "nofocus" = the round window never got the foreground (Windows refused), so the
    // menu window comes forward with its pause screen; plain "focus" (player Alt+Tabbed away) does not.
    if (m.type === "paused" && (m.reason === "escape" || m.reason === "agent" || m.reason === "nofocus") || m.type === "result" || m.type === "error") {
      const win = getWindow();
      if (win && !win.isDestroyed()) {
        win.show(); win.focus();
        // handback-focus-v1: Windows may refuse the focus while the native window is still the
        // foreground one; check once it has hidden and take it back. (No topmost flip: turning
        // always-on-top off dropped the window behind other apps for ~0.2 s.)
        if (handbackTimer) clearTimeout(handbackTimer);
        handbackTimer = setTimeout(() => {
          handbackTimer = null;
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
    // The outgoing idle engine may exit after its replacement has started.
    const stopThis = reason => { if (engine === e) stop(reason); };
    e.hello = new Promise((resolve, reject) => { e.helloDone = resolve; e.helloFail = reject; });
    engine = e;
    e.server = (mac || net).createServer((sock) => {
      e.sock = sock;
      let buf = "";
      sock.setEncoding("utf8");
      sock.on("data", (d) => {
        buf += d;
        for (let i; (i = buf.indexOf(NL)) >= 0;) {
          const line = buf.slice(0, i);
          buf = buf.slice(i + 1);
          try { if (engine === e) onMessage(JSON.parse(line)); } catch (err) { log(`bad line: ${err.message}`); }
        }
      });
      sock.on("error", (err) => {
        log(`pipe error ${err.message}`);
        if (engine === e) { skinPaused = false; settleSkin(false); }
      });
      sock.on("close", () => {
        log("pipe closed");
        if (engine === e) { e.sock = null; skinPaused = false; settleSkin(false); if (engineHost) stop("The game engine stopped"); }
      });
    });
    e.server.listen("\\\\.\\pipe\\" + pipeName, () => {
      if (engine !== e) return;
      const env = {
        ...require("./custom-skins.js").current().env,
        AIMVAL_PACK_ROOT: path.join(NATIVE_ROOT, "assets-local/content"),
        AIMVAL_UPSTREAM: UPSTREAM,
        AIMVAL_ASSETS: path.join(NATIVE_ROOT, "assets-local"),
        AIMVAL_RECORD_DIR: RUN_DIR,
        AIMVAL_LOG_DIR: LOG_DIR,
        APPDATA: process.env.APPDATA || app.getPath("appData"),
      };
      if (engineHost) { log(`engine: this program's own, pipe ${pipeName}`); engineHost.start(pipeName, env); return; }
      const hwnd = win.getNativeWindowHandle().readBigUInt64LE(0).toString();
      const args = ["--host-pipe", pipeName, "--owner-hwnd", hwnd, "--app-id", appId];
      log(`spawn ${args.join(" ")}`);
      try {
        e.child = (mac ? mac.spawnEngine : spawn)(EXE, args, {
          windowsHide: false,
          env: { ...process.env, ...env },
        });
      } catch (err) { stop(`spawn failed: ${err.message}`); return; }
      e.child.on("error", (err) => stopThis(`engine error: ${err.message}`));
      // engine-error-text-v1 (18 Dec 2026): on a startup error the engine writes the reason to client-error.txt in
      // LOG_DIR and exits 1. Players' logs only said "engine exit 1"; put that reason in the log and the failure screen.
      const spawnedAt = Date.now();
      e.child.on("exit", (code) => {
        let why = "";
        if (code !== 0) {
          try {
            const file = path.join(LOG_DIR, "client-error.txt");
            if (fs.statSync(file).mtimeMs >= spawnedAt - 2000) why = fs.readFileSync(file, "utf8").trim().split(/\r?\n/)[0].slice(0, 300);
          } catch {}
        }
        stopThis(`engine exit ${code}${why ? ": " + why : ""}`);
      });
    });
    e.server.on("error", (err) => stopThis(`pipe server: ${err.message}`));
    // Setup to hello measured 14-26 s; give it room on slow PCs.
    const timer = setTimeout(() => stopThis("engine did not start within 90 s"), 90000);
    e.hello.then(() => clearTimeout(timer), () => clearTimeout(timer));
    return e.hello;
  }

  function stop(reason) {
    const e = engine;
    if (!e) return;
    engine = null;
    skinPaused = false;
    settleSkin(false);
    inRound = false;
    if (engineHost) hostEnded = reason;
    log(reason);
    e.helloFail(new Error(reason));
    try { e.server.close(); } catch {}
    try { if (e.child && e.child.exitCode === null) e.child.kill(); } catch {}
    toPage({ type: "closed", msg: reason });
  }

  // web-host-v1: the engine that shows the menus starts once; when it is gone, only a restart of the game brings it back.
  let hostEnded = "";
  const ensure = () => (engine ? engine.hello : hostEnded ? Promise.reject(new Error(`${hostEnded}. Restart openVaim to play.`)) : start());
  const available = () => mac ? mac.available() : process.platform === "win32" && (!!engineHost || fs.existsSync(EXE));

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
    if (settings["aim-native-agent"] === "smonk") settings["aim-agent"] = "smonk";
    return settings;
  }
  // drill-locks-v1 (16 Dec 2026): a drill with rules.lockAgent plays that agent whatever the player picked.
  const LOCK_AGENTS = new Set(["none", "jett", "neon", "chamber", "reyna", "iso", "raze", "cypher", "smonk"]);
  let lockedAgent = null;
  let missingShown = false; // install-check-v1
  const withLock = (settings) => (lockedAgent ? { ...settings, "aim-agent": lockedAgent } : settings);
  async function load(doc, brief, storage) {
    // install-check-v1: an installed game without the engine exe = a broken install. The loading screen only says
    // "Preparation failed", so a Windows message box says what happened (once per session).
    if (!available()) {
      if (!PACKAGED) throw new Error("native engine not built");
      const msg = `aimval-engine.exe is missing from\n${path.dirname(EXE)}\n\nThe install is incomplete. Please run openVaim-Setup.exe again (your settings and scores are kept). If it happens again, tell us on Discord or GitHub.`;
      if (!missingShown) {
        missingShown = true;
        const { dialog } = require("electron");
        const win = getWindow();
        dialog.showMessageBox(win && !win.isDestroyed() ? win : undefined, { type: "warning", title: "openVaim", message: "The game engine is missing", detail: msg,
          buttons: ["OK"], noLink: true }).catch(() => {});
      }
      throw new Error(msg);
    }
    if (!doc || typeof doc !== "object") throw new Error("no scene");
    await ensure();
    const code = String(brief?.shareCode || "");
    const known = code ? itemFor(code) : null;
    // The host has already picked weapons and crouch. Only reselect unlocked appearances in native.
    const shuffle = code && shuffleFor?.(code);
    if (Array.isArray(shuffle?.groups)) {
      doc.aimShuffle = {
        agentCount: Number.isInteger(shuffle.agentCount) ? Math.max(0, Math.min(8, shuffle.agentCount)) : 0,
        groups: shuffle.groups.filter(g => Array.isArray(g?.actors)).map(g => ({
          actors: g.actors, keepLook: !!g.keepLook, keepWeapon: true,
        })),
      };
    }
    const stamp = new Date().toISOString().slice(0, 19).replace("T", " ");
    const type = String(brief?.type || known?.type || "aim");
    const item = {
      description: "", sort: 0, featured: false, status: 1, playCount: 0, ...(known || {}),
      name: String(doc.meta?.name || brief?.name || known?.name || "Drill"),
      type: NATIVE_TYPES.has(type) ? type : "aim",
      shareCode: code, sceneKey: String(known?.sceneKey || code || "host"),
      createTime: known?.createTime || stamp, updateTime: known?.updateTime || stamp,
    };
    // item-nulls-v1 (18 Dec 2026): Workshop items can carry null/odd fields (seen: description null on
    // OVERALL AIM (HARD)); the engine requires these to be the right type, or the drill fails to load.
    item.description = typeof item.description === "string" ? item.description : "";
    for (const k of ["sort", "status", "playCount"]) if (!Number.isInteger(item[k])) item[k] = k === "status" ? 1 : 0;
    item.featured = item.featured === true;
    item.createTime = String(item.createTime || stamp); item.updateTime = String(item.updateTime || stamp);
    // replay-defaults-v1 (18 Dec 2026): some published drills (seen: "Audio peek: hear it, turn, kill", 5e022d6877fbb95d)
    // have live Hunter replays without hz/playback/hold/fireWhen; the engine requires them. Same defaults as studio/drill.js.
    for (const actor of Array.isArray(doc.actors) ? doc.actors : []) {
      for (const b of Array.isArray(actor?.behaviors) ? actor.behaviors : []) {
        if (!b || b.kind !== "replay") continue;
        const live = Number.isFinite(b.live) && b.live > 0;
        if (!Number.isFinite(b.hz) || b.hz <= 0) b.hz = 30;
        if (typeof b.playback !== "string") b.playback = live ? "once" : "loop";
        if (typeof b.fireWhen !== "string") b.fireWhen = "sees";
        if (typeof b.hold !== "string") b.hold = b.live === 1 ? "move" : "stop";
        if (!Array.isArray(b.frames)) b.frames = [];
      }
    }
    const mapId = doc.environment?.map ?? brief?.mapId ?? known?.mapId;
    if (typeof mapId === "string" && MAPS.has(mapId)) item.mapId = mapId; else delete item.mapId;
    if (typeof item.parSeconds !== "number") delete item.parSeconds;
    if (typeof item.docBytes !== "number") delete item.docBytes;
    const scene = { authorNickname: "", authorUid: "", blockCount: Array.isArray(doc.blocks) ? doc.blocks.length : 0, description: "", doc };
    lockedAgent = LOCK_AGENTS.has(doc.rules?.lockAgent) ? doc.rules.lockAgent : null;
    let settings = withLock(settingsOf(storage));
    // No `rank`: the doc already carries the picked (or the drill's own) enemy rank (rank-scene-v1).
    const msg = { type: "load", drill: { item, scene }, storage: settings };
    // run-replay-v1: a Watch started for this drill plays the downloaded run, as the agent it was played with.
    watching = null;
    if (pendingWatch && pendingWatch.code === code.toLowerCase() && Date.now() - pendingWatch.at < 120000) {
      watching = pendingWatch;
      msg.watch = watching.file;
      msg.watchName = String(watching.name || ""); // replay-controls-v1: shown on the Watch bar
      if (/^[a-z]{2,16}$/.test(watching.agent || "")) msg.storage = settings = { ...settings, "aim-agent": watching.agent };
    }
    pendingWatch = null;
    if (typeof brief?.easyAids === "boolean") msg.easyAids = brief.easyAids; // aim-aids-native-v1
    if (!send(msg)) throw new Error("engine not connected");
    return { ok: true };
  }

  if (engineHost) {
    engineHost.onFail = (msg) => stop(`The game engine stopped: ${msg}`);
    start().catch(() => {}); // its setup takes a while: begin now
  }
  ipcMain.handle("aim:native:state", () => ({ available: available(), running: !!engine, gpu }));
  ipcMain.handle("aim:native:warm", async () => {
    if (!available()) return { ok: false };
    try { await ensure(); return { ok: true }; } catch (err) { return { ok: false, msg: err.message }; }
  });
  ipcMain.handle("aim:native:load", async (event, doc, brief, storage) => {
    if (event.sender !== getWindow()?.webContents) return { ok: false, msg: "not the game window" };
    inRound = true;
    try { return await load(doc, brief, storage); } catch (err) { inRound = false; log(`load failed: ${err.message}`); return { ok: false, msg: err.message }; }
  });
  ipcMain.handle("aim:native:prepare-skin", (event, weapon, storage) => {
    if (event.sender !== getWindow()?.webContents || !skinPaused || !engine?.sock ||
        !SKIN_WEAPONS.has(weapon) || !storage || typeof storage !== "object" || Array.isArray(storage)) return false;
    const key = "es-" + weapon + "-skin", skin = storage[key];
    if (typeof skin !== "string" || !/^[a-z0-9_-]{1,64}$/.test(skin)) return false;
    const clean = { [key]: skin };
    if (weapon === "vandal" && skin === "prelude-vandal" && storage["es-prelude-chroma"] !== undefined) {
      const chroma = storage["es-prelude-chroma"];
      if (!["standard", "green", "white", "blue"].includes(chroma)) return false;
      clean["es-prelude-chroma"] = chroma;
    }
    if (Object.keys(storage).some(k => !Object.hasOwn(clean, k))) return false;
    // One foreground request per round. An old ACK cannot complete a newer choice.
    if (skinRequest >= Number.MAX_SAFE_INTEGER) return false;
    settleSkin(false);
    const request = ++skinRequest;
    return new Promise(resolve => {
      const timer = setTimeout(() => { if (pendingSkin?.request === request) settleSkin(false); }, 30000);
      pendingSkin = { request, engine, resolve, timer };
      try {
        if (!send({ type: "prepare-skin", request, weapon, storage: clean })) settleSkin(false);
      } catch { settleSkin(false); }
    });
  });
  ipcMain.on("aim:native:cmd", (event, type, storage) => {
    if (event.sender !== getWindow()?.webContents) return;
    // live-settings-v1: resume carries the current settings, so pause-menu changes apply without a restart.
    if ((type === "resume" || type === "replay") && storage && typeof storage === "object") send({ type, storage: withLock(settingsOf(storage)) });
    else if (type === "start" || type === "resume" || type === "quit-round" || type === "handback" || type === "restart") send({ type });
    // replay-controls-v1: Watch controls from the page ({ seek: seconds, speed, paused }).
    else if (type === "watch-control" && watching && storage && typeof storage === "object") {
      const c = { type };
      if (Number.isFinite(storage.seek)) c.seek = storage.seek;
      if (Number.isFinite(storage.speed)) c.speed = storage.speed;
      if (typeof storage.paused === "boolean") c.paused = storage.paused;
      send(c);
    }
  });
  app.on("will-quit", () => {
    if (!engine) return;
    send({ type: "shutdown" });
    const child = engine.child;
    setTimeout(() => { try { if (child && child.exitCode === null) child.kill(); } catch {} }, 1500).unref();
  });
  return {
    inRound: () => inRound,
    // The child mounts its immutable catalog on spawn. Retire only an idle child.
    // The next warm/load starts it with the new list, even after multiple edits.
    // The engine that also shows the menus (WebView2) cannot be retired, so the player has to restart the game: true.
    skinsChanged() {
      if (engine && engineHost) return true;
      if (engine && !inRound) stop("Collection changed");
      return false;
    },
    runDir: RUN_DIR,
    lastRun: (code) => { const r = lastRuns.get(code); return r && Date.now() - r.at < 15 * 60000 ? r.file : null; },
    watch: (w) => { pendingWatch = { ...w, at: Date.now() }; },
    watching: () => watching,
  };
}

module.exports = { register, EXE };

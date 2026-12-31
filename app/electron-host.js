// aim-core-v1 (22 Dec 2026): what require("electron") returns when the game's background code runs in plain Node
// (aim-core.js) with the engine as its window. Only the parts the app uses. Window work and Windows dialogs are asked
// of the host (the engine) as JSON lines on stdout; its answers come back on stdin. Without a host, dialogs count as
// cancelled and window calls only keep their state.
const { EventEmitter } = require("events");
const fs = require("fs");
const os = require("os");
const path = require("path");
const { spawn } = require("child_process");
const { createLink } = require("./core-link");
const { encode, decode } = require("./desktop-codec");

const HOSTED = process.argv.includes("--host");
const out = process.stdout;
const tell = (message) => { if (HOSTED) out.write(JSON.stringify(message) + "\n"); };

// ---- host answers ----
const waiting = new Map();
let nextAsk = 1;
const ask = (message, fallback) => {
  if (!HOSTED) { console.log(`NO HOST: ${message.type} ${message.kind || ""}`); return Promise.resolve(fallback); }
  return new Promise((resolve) => {
    const id = nextAsk++;
    waiting.set(id, (value) => resolve(value ?? fallback));
    tell({ ...message, id });
  });
};
const asDisplay = (d) => ({ scaleFactor: 1, displayFrequency: 0, ...d, size: { width: d.bounds.width, height: d.bounds.height } });
let displays = [asDisplay({ id: 1, primary: true, bounds: { x: 0, y: 0, width: 1920, height: 1080 } })];

function fromHost(message) {
  if (message.type === "reply") { const done = waiting.get(message.id); waiting.delete(message.id); done?.(message.value); }
  else if (message.type === "displays" && Array.isArray(message.list) && message.list.length) displays = message.list.map(asDisplay);
  else if (message.type === "window") win?.fromHost(message);
  else if (message.type === "close") { if (win) win.close(); else app.quit(); }
  else if (message.type === "engine-failed") engineHost?.onFail?.(String(message.msg || "unknown error"));
  else if (message.type === "second-instance") app.emit("second-instance", {}, [], "");
}
if (HOSTED) {
  let text = "";
  process.stdin.setEncoding("utf8");
  process.stdin.on("data", (d) => {
    text += d;
    for (let i; (i = text.indexOf("\n")) >= 0;) {
      const line = text.slice(0, i);
      text = text.slice(i + 1);
      if (line.trim()) try { fromHost(JSON.parse(line)); } catch (err) { console.log(`HOST MESSAGE: ${err.message}`); }
    }
  });
  // The engine is gone: never stay behind as a hidden process holding the port.
  process.stdin.on("end", () => app.quit());
  process.stdin.on("error", () => app.quit());
}

// web-host-v1: the engine started this program, so rounds use that engine (native-round.js) instead of a new one.
const engineHost = HOSTED ? { onFail: null, start: (pipe, env) => tell({ type: "engine", pipe, env }) } : null;

// settings-move-v1: the page's storage in WebView2's profile (backups.js). Edge without the engine (tests) has none.
const webStorage = {
  get dir() { return path.join(app.getPath("userData"), "webview2", "EBWebView", "Default"); },
  // The browser process deletes "lockfile" when it ends. Blocks: only used before anything else runs.
  waitClosed(ms = 8000) {
    const file = path.join(app.getPath("userData"), "webview2", "EBWebView", "lockfile");
    for (const end = Date.now() + ms; ;) {
      try { fs.closeSync(fs.openSync(file, "r+")); return true; } catch (err) { if (err.code === "ENOENT") return true; }
      if (Date.now() > end) return false;
      Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 50);
    }
  },
  // WebView2 has no flush call and writes localStorage some seconds late, in order: write a mark, wait for it on disk.
  async flush(ms = 15000) {
    const mark = `flush-${Date.now()}-${Math.random().toString(36).slice(2)}`;
    const db = path.join(webStorage.dir, "Local Storage", "leveldb");
    const written = () => fs.readdirSync(db).filter((f) => /\.(log|ldb)$/.test(f)).some((f) => {
      try { return fs.readFileSync(path.join(db, f)).includes(mark); } catch { return false; }
    });
    try {
      await win.webContents.executeJavaScript(`localStorage.setItem("aim-flush-v1", ${JSON.stringify(mark)})`);
      for (const end = Date.now() + ms; Date.now() < end; await new Promise((r) => setTimeout(r, 150))) if (written()) return true;
    } catch (err) { console.log(`BACKUP: ${err.message}`); }
    console.log("BACKUP: the newest changes may be missing from this backup");
    return false;
  },
};

// one-window-setup-v1: installed = resources/app/package.json has this mark (scripts/build-one-window.mjs).
const INSTALLED = require("./package.json").openVaimOneWindow === true;
if (INSTALLED) process.resourcesPath = path.join(__dirname, "..");
// Stands in for Electron's version in update manifests: an update with another value needs the full setup.
const runtime = "webview2-1";

// ---- app ----
const paths = {
  appData: process.env.APPDATA || path.join(os.homedir(), "AppData", "Roaming"),
  home: os.homedir(), temp: os.tmpdir(), exe: INSTALLED ? path.join(__dirname, "..", "..", "openVaim.exe") : process.execPath,
};
const switches = [];
let lockFile = null, quitting = false, exiting = false;

const app = Object.assign(new EventEmitter(), {
  isPackaged: INSTALLED,
  commandLine: { appendSwitch(name, value) { switches.push(value === undefined ? name : `${name}=${value}`); } }, // "ready" hands them to WebView2
  setPath(name, value) { paths[name] = value; },
  getPath(name) {
    if (name === "userData" && !paths.userData) return path.join(paths.appData, "AimTrainer");
    if (!paths[name]) throw new Error(`Failed to get '${name}' path`);
    return paths[name];
  },
  getVersion: () => require("./package.json").version,
  getGPUInfo: () => Promise.reject(new Error("not available")),
  getGPUFeatureStatus: () => ({}),
  getAppMetrics: () => [],
  // Two copies on one data folder would overwrite each other's files. Checks this program's own lock and the one
  // a running Electron version holds on the same folder.
  requestSingleInstanceLock() {
    if (lockFile) return true;
    const dir = app.getPath("userData");
    fs.mkdirSync(dir, { recursive: true });
    try { fs.closeSync(fs.openSync(path.join(dir, "lockfile"), "r+")); } catch (err) { if (err.code !== "ENOENT") return false; }
    const file = path.join(dir, "aim-core.lock");
    for (let attempt = 0; attempt < 2; attempt++) {
      try {
        fs.writeFileSync(file, String(process.pid), { flag: "wx" });
        lockFile = file;
        return true;
      } catch (err) {
        if (err.code !== "EEXIST") return false;
        let pid = 0;
        try { pid = Number(fs.readFileSync(file, "utf8")); } catch {}
        // A lock left by a crash: its process is gone (a reused number only costs a refused start).
        try { if (pid > 0) { process.kill(pid, 0); return false; } } catch (gone) { if (gone.code !== "ESRCH") return false; }
        try { fs.unlinkSync(file); } catch { return false; }
      }
    }
    return false;
  },
  releaseSingleInstanceLock() { if (lockFile) { try { fs.unlinkSync(lockFile); } catch {} lockFile = null; } },
  whenReady: () => ready,
  relaunch() { tell({ type: "relaunch" }); },
  quit() {
    if (exiting) return;
    const event = stoppable();
    app.emit("before-quit", event);
    if (event.defaultPrevented) return;
    quitting = true;
    if (win && !win.isDestroyed() && !win.close()) { quitting = false; return; }
    if (exiting) return;
    exiting = true;
    app.emit("will-quit", stoppable());
    // native-round.js sends "shutdown" to a running round from will-quit; let it leave the pipe first.
    setTimeout(() => app.exit(0), 200);
  },
  exit(code = 0) {
    exiting = true;
    app.releaseSingleInstanceLock();
    if (HOSTED) { tell({ type: "exit", code }); out.write("", () => process.exit(code)); setTimeout(() => process.exit(code), 500); }
    else process.exit(code);
  },
});
const ready = new Promise((resolve) => setImmediate(resolve));
function stoppable() { return { defaultPrevented: false, preventDefault() { this.defaultPrevented = true; } }; }
process.on("exit", () => app.releaseSingleInstanceLock());

// ---- ipcMain ----
const handlers = new Map();
const ipcMain = Object.assign(new EventEmitter(), {
  handle(channel, fn) {
    if (handlers.has(channel)) throw new Error(`Attempted to register a second handler for '${channel}'`);
    handlers.set(channel, fn);
  },
  removeHandler(channel) { handlers.delete(channel); },
});
ipcMain.setMaxListeners(0);
const eventFrom = () => ({ sender: win.webContents, senderFrame: win.webContents.mainFrame });

const link = createLink({
  onSync(channel, args) {
    if (!win) throw new Error("no window");
    const event = eventFrom();
    ipcMain.emit(channel, event, ...args);
    return event.returnValue;
  },
});

// ---- the one window ----
let viewStarted = false;
let win = null, page = null; // page = { socket, url, loaded, pending }

link.on("page", (socket) => {
  const self = { socket, url: "", loaded: null, pending: new Map(), next: 1 };
  self.loadedOnce = new Promise((resolve) => { self.loaded = resolve; });
  socket.on("close", () => {
    for (const { reject } of self.pending.values()) reject(new Error("The page was closed."));
    self.pending.clear();
    if (page === self) page = null;
  });
  socket.on("message", (text) => {
    let m;
    try { m = JSON.parse(text); } catch { return; }
    if (m.t === "hello") {
      self.url = String(m.url);
      if (page && page !== self) page.socket.drop();
      page = self;
      return;
    }
    if (page !== self || !win) return; // a page that was already replaced
    const contents = win.webContents;
    if (m.t === "invoke") {
      const reply = (body) => socket.send({ t: "result", id: m.id, ...body });
      Promise.resolve().then(() => {
        const fn = handlers.get(m.channel);
        if (!fn) throw new Error(`No handler registered for '${m.channel}'`);
        return fn(eventFrom(), ...decode(m.args));
      }).then((value) => reply({ v: encode(value) }))
        .catch((err) => {
          console.log(`Error occurred in handler for '${m.channel}': ${err && err.stack || err}`);
          reply({ error: `Error invoking remote method '${m.channel}': ${err}` }); // Electron's own wording; the page strips it
        });
    } else if (m.t === "send") {
      try { ipcMain.emit(m.channel, eventFrom(), ...decode(m.args)); } catch (err) { console.log(`IPC ${m.channel}: ${err && err.stack || err}`); }
    } else if (m.t === "exec-result") {
      const p = self.pending.get(m.id);
      self.pending.delete(m.id);
      if (p) { if (m.error !== undefined) p.reject(new Error(m.error)); else p.resolve(decode(m.v)); }
    } else if (m.t === "dom-ready") {
      win.pageReady();
      contents.emit("dom-ready", {});
    } else if (m.t === "loaded") {
      self.loaded();
      contents.emit("did-finish-load", {});
    } else if (m.t === "key") {
      contents.emit("before-input-event", stoppable(), { type: "keyDown", key: String(m.key), control: !!m.control, shift: !!m.shift, alt: !!m.alt, meta: false });
    } else if (m.t === "open") {
      contents.openHandler?.({ url: String(m.url) });
    } else if (m.t === "leave") {
      const event = stoppable();
      contents.emit("will-navigate", event, String(m.url));
      if (!event.defaultPrevented) contents.loadURL(String(m.url));
    }
  });
});

function run(target, message) {
  if (!target || !target.socket.open) return Promise.reject(new Error("No page is open."));
  return new Promise((resolve, reject) => {
    const id = target.next++;
    target.pending.set(id, { resolve, reject });
    target.socket.send({ ...message, id });
  });
}

class WebContents extends EventEmitter {
  constructor() {
    super();
    this.id = 1;
    this.openHandler = null;
    this.mainFrame = {
      get url() { return page?.url || ""; },
      executeJavaScript: (code) => run(page, { t: "exec", code: String(code) }),
    };
    this.debugger = { attach() { throw new Error("The page profiler needs the Electron version."); }, detach() {}, isAttached: () => false, on() {}, removeListener() {} };
  }
  isDestroyed() { return !win || win.isDestroyed(); }
  isFocused() { return win.isFocused(); }
  focus() { tell({ type: "window", op: "focus-page" }); }
  getURL() { return page?.url || ""; }
  send(channel, ...args) { if (page) page.socket.send({ t: "event", channel, args: encode(args) }); }
  // Waits for the page to finish loading, as Electron does; mainFrame.executeJavaScript runs at once.
  async executeJavaScript(code) {
    const target = page;
    if (target) await target.loadedOnce;
    return run(target, { t: "exec", code: String(code) });
  }
  insertCSS(css) { return run(page, { t: "css", css: String(css) }); }
  setWindowOpenHandler(fn) { this.openHandler = fn; }
  loadURL(url) {
    if (page) page.socket.send({ t: "go", url });
    else tell({ type: "navigate", url });
    return Promise.resolve();
  }
  toggleDevTools() { tell({ type: "window", op: "devtools" }); }
  capturePage() { return Promise.reject(new Error("Screenshots of the page need the Electron version.")); }
}

class BrowserWindow extends EventEmitter {
  constructor(options = {}) {
    super();
    // The engine has one window. Only the first-start download page may come before the game, in the same window.
    const before = win && !win.isDestroyed() ? win : null;
    if (before && !before.setup) throw new Error("aim-core has one window.");
    this.setup = /game-files-preload/.test(options.webPreferences?.preload || "");
    this.state = { fullscreen: !!options.fullscreen, maximized: false, minimized: false, focused: false, visible: false,
      hwnd: "0", bounds: { ...displays[0].bounds } };
    this.gone = false; this.wasReady = false;
    this.webContents = new WebContents();
    win = this;
    if (this.setup) this.op("size", {}, { width: options.width, height: options.height });
    if (before) {
      const { hwnd, bounds } = before.state;
      Object.assign(this.state, { hwnd, bounds, fullscreen: false });
      this.op("hide", { visible: false });
      this.op("size", {}, { width: 0, height: 0 });
      if (options.fullscreen) this.setFullScreen(true);
    }
    app.emit("browser-window-created", {}, this);
  }
  static fromWebContents(contents) { return win && contents === win.webContents ? win : null; }
  static getAllWindows() { return win && !win.gone ? [win] : []; }
  op(op, change = {}, extra = {}) { Object.assign(this.state, change); tell({ type: "window", op, ...change, ...extra }); }
  // What the engine reports about its real window.
  fromHost(m) {
    const before = { ...this.state };
    for (const key of ["fullscreen", "maximized", "minimized", "focused", "visible"]) if (typeof m[key] === "boolean") this.state[key] = m[key];
    if (/^\d+$/.test(m.hwnd || "")) this.state.hwnd = m.hwnd;
    if (m.bounds && ["x", "y", "width", "height"].every((k) => Number.isFinite(m.bounds[k]))) this.state.bounds = m.bounds;
    if (this.state.minimized !== before.minimized) this.emit(this.state.minimized ? "minimize" : "restore");
    if (this.state.focused !== before.focused) this.emit(this.state.focused ? "focus" : "blur");
  }
  pageReady() { if (!this.wasReady) { this.wasReady = true; this.emit("ready-to-show"); } }
  isDestroyed() { return this.gone; }
  isFullScreen() { return this.state.fullscreen; }
  isMaximized() { return this.state.maximized; }
  isMinimized() { return this.state.minimized; }
  isFocused() { return this.state.focused; }
  isVisible() { return this.state.visible; }
  isEnabled() { return true; }
  getBounds() { return { ...this.state.bounds }; }
  getNativeWindowHandle() { const b = Buffer.alloc(8); b.writeBigUInt64LE(BigInt(this.state.hwnd)); return b; }
  setFullScreen(on) { this.op("fullscreen", { fullscreen: on === true }); }
  maximize() { this.op("maximize", { maximized: true }); }
  restore() { this.op("restore", { minimized: false }); }
  show() { this.op("show", { visible: true }); }
  focus() { this.op("focus"); }
  loadURL(url) {
    // The first page: the engine starts its web view with the bridge script, which carries this launch's token.
    if (url.startsWith("data:text/html;charset=utf-8,")) {
      link.setupPage = decodeURIComponent(url.slice(url.indexOf(",") + 1));
      url = link.origin() + link.SETUP_PATH;
    }
    if (!viewStarted) { viewStarted = true; tell({ type: "ready", url, script: bridgeScript(), profile: app.getPath("userData"), switches }); return Promise.resolve(); }
    return this.webContents.loadURL(url);
  }
  close() {
    if (this.gone) return true;
    const event = stoppable();
    this.emit("close", event);
    if (event.defaultPrevented) return false;
    this.destroy();
    return true;
  }
  destroy() {
    if (this.gone) return;
    this.gone = true;
    if (win !== this) { this.emit("closed"); return; } // the game took the window over
    tell({ type: "window", op: "close" });
    this.emit("closed");
    if (!quitting) app.emit("window-all-closed");
  }
}

// Everything the page needs before its own scripts run: codec + bridge + the same preload.js Electron uses.
function bridgeScript() {
  const read = (file) => fs.readFileSync(path.join(__dirname, file), "utf8");
  return read("desktop-bridge.js")
    .replace("/*CODEC*/", () => read("desktop-codec.js"))
    .replace("/*SETUP_PRELOAD*/", () => read("game-files-preload.js"))
    .replace("/*PRELOAD*/", () => read("preload.js"))
    .replace('"/*TOKEN*/"', () => JSON.stringify(link.token));
}

// ---- small services ----
const start = (file, args, options = {}) => new Promise((resolve) => {
  const child = spawn(file, args, { detached: true, stdio: "ignore", ...options });
  child.once("error", (err) => { console.log(`OPEN: ${err.message}`); resolve(err.message); });
  child.once("spawn", () => { child.unref(); resolve(""); });
});
const system = (file) => path.join(process.env.SystemRoot || "C:\\Windows", file);
const shell = {
  async openExternal(url) {
    const target = new URL(url);
    if (!["http:", "https:"].includes(target.protocol)) throw new Error("Only web links can be opened.");
    // Not explorer.exe: it opens Documents for some addresses with a query.
    const error = await start(system("System32\\rundll32.exe"), ["url.dll,FileProtocolHandler", target.href]);
    if (error) throw new Error(error);
  },
  openPath: (folder) => start(system("explorer.exe"), [path.resolve(folder)]),
  showItemInFolder(file) {
    // Explorer wants the quotes around the path only, which Node's own quoting does not do.
    start(system("explorer.exe"), [`/select,"${path.resolve(file)}"`], { windowsVerbatimArguments: true });
  },
};
const dialogOptions = (args) => args.length > 1 ? args[1] : args[0]; // (window, options) or (options)
const dialog = {
  showOpenDialog: (...args) => ask({ type: "dialog", kind: "open", options: dialogOptions(args) }, { canceled: true, filePaths: [] }),
  showMessageBox: (...args) => ask({ type: "dialog", kind: "message", options: dialogOptions(args) }, { response: 0, checkboxChecked: false }),
  showErrorBox(title, content) { console.log(`ERROR BOX: ${title}: ${content}`); tell({ type: "dialog", kind: "error", options: { title, content } }); },
};
const screen = {
  getAllDisplays: () => displays,
  getPrimaryDisplay: () => displays.find((d) => d.primary) || displays[0],
  getDisplayMatching(r) {
    const shared = (d) => Math.max(0, Math.min(r.x + r.width, d.bounds.x + d.bounds.width) - Math.max(r.x, d.bounds.x)) *
      Math.max(0, Math.min(r.y + r.height, d.bounds.y + d.bounds.height) - Math.max(r.y, d.bounds.y));
    return displays.reduce((best, d) => (shared(d) > shared(best) ? d : best), displays[0]);
  },
};
const session = { defaultSession: {
  flushStorageData() { tell({ type: "flush-storage" }); },
  cookies: { flushStore: () => Promise.resolve() },
  webRequest: { onBeforeRequest() {} }, // core-link.js sends the same rule as a Content-Security-Policy
} };

module.exports = { app, BrowserWindow, Menu: { setApplicationMenu() {} }, dialog, ipcMain, screen, session, shell, coreLink: link, engineHost, webStorage, runtime };

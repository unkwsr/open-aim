"use strict";

const fs = require("node:fs");
const Module = require("node:module");
const path = require("node:path");
const { app, BrowserWindow, screen, session } = require("electron");
const { replaceOnce, transform } = require("./patch-trace.cjs");

const scratch = process.env.AIMVAL_TRACE_APP;
const runDir = process.env.AIMVAL_TRACE_RUN;
if (!scratch || !runDir) throw Error("Launch through record.mjs");
const read = fs.readFileSync.bind(fs);
const readText = file => read(file, "utf8");
const workerTrace = readText(path.join(__dirname, "worker-trace.mjs"));
const page = readText(path.join(__dirname, "trace-page.mjs"));
const run = JSON.parse(readText(path.join(runDir, "input.json")));
const originPath = "/aimval-trace";

app.commandLine.appendSwitch("mute-audio");
app.commandLine.appendSwitch("disable-background-networking");
app.commandLine.appendSwitch("disable-component-update");
app.setPath("userData", runDir);

const patched = new Map();
const bundleNames = new Set(["OkAdunfX.js", "CnrSARj_.js"]);
const localNames = new Set(["threaded-game-bridge.mjs", "worker-game-entry.mjs"]);
for (const base of ["next/js", "_assets/r20261021-1/next/js"]) {
  for (const name of bundleNames) {
    const file = path.join(scratch, "site", base, name);
    patched.set(file, transform(file, readText(file), workerTrace));
  }
}
for (const name of localNames) {
  const file = path.join(scratch, "site", "local", name);
  patched.set(file, transform(file, readText(file), workerTrace));
}

const main = path.join(scratch, "main.js");
let source = readText(main);
const rep = (from, to) => { source = replaceOnce(source, from, to); };
rep('process.env.AIM_PROFILE = path.join(TEST_ROOT, "test-data");',
  'process.env.AIM_PROFILE = process.env.AIMVAL_TRACE_RUN;');
rep('const ROOT = app.isPackaged ? process.resourcesPath : path.join(__dirname, "..");',
  "const ROOT = __dirname;");
rep('mainWindow = createWindow(ORIGIN + START_PATH);',
  "mainWindow = globalThis.__aimTraceWindow(ORIGIN);");
rep('require("./release-updates").register(() => mainWindow);', "");
rep("  const requested = decode(url.pathname);",
  "  const requested = decode(url.pathname);\n"
  + "  if (globalThis.__aimTraceResponse(requested, res)) return;");
rep('dialog.showErrorBox("openVaim", msg);', "throw Error(msg);");
patched.set(main, source);

// The upstream worker launcher wraps readFileSync too. It applies its production worker
// transforms to the trace-instrumented source returned here.
fs.readFileSync = function (file, ...args) {
  const value = typeof file === "string" ? patched.get(path.normalize(file)) : undefined;
  if (value === undefined) return read(file, ...args);
  const encoding = typeof args[0] === "string" ? args[0] : args[0]?.encoding;
  return encoding ? value : Buffer.from(value, "utf8");
};

globalThis.__aimTraceResponse = (request, res) => {
  if (request === originPath) {
    res.writeHead(200, { "Content-Type": "text/html; charset=utf-8" });
    res.end('<!doctype html><title>openVaim trace</title>'
      + '<body style="margin:0"><main style="height:100vh"></main>');
  } else if (request === "/aimval-trace.mjs") {
    res.writeHead(200, { "Content-Type": "text/javascript; charset=utf-8" });
    res.end(page);
  } else {
    return false;
  }
  return true;
};

function fail(error) {
  console.error(error);
  app.exit(1);
}

process.on("uncaughtException", fail);
process.on("unhandledRejection", fail);
globalThis.__aimTraceWindow = origin => {
  const secondary = screen.getAllDisplays()
    .filter(display => display.id !== screen.getPrimaryDisplay().id)
    .sort((a, b) => (b.displayFrequency ?? 0) - (a.displayFrequency ?? 0))[0];
  if (!secondary) throw Error("No secondary monitor found");

  const { x, y, width, height } = secondary.workArea;
  const win = new BrowserWindow({
    x, y, width: Math.min(width, 1024), height: Math.min(height, 640),
    show: false,
    webPreferences: { backgroundThrottling: false },
  });
  win.webContents.setAudioMuted(true);
  win.webContents.setWindowOpenHandler(() => ({ action: "deny" }));
  win.webContents.on("will-navigate", event => event.preventDefault());
  session.defaultSession.setPermissionRequestHandler((_contents, _permission, callback) => {
    callback(false);
  });
  win.webContents.on("console-message", event => {
    if (event.level === "error") console.error("PAGE", event.message);
  });
  win.webContents.on("render-process-gone", (_event, details) => fail(Error(details.reason)));
  win.webContents.once("did-finish-load", async () => {
    try {
      win.showInactive();
      if (win.isFocused() || !win.isVisible() || !win.webContents.isAudioMuted()
          || screen.getDisplayMatching(win.getBounds()).id !== secondary.id) {
        throw Error("Trace window failed the monitor, visibility, focus or audio check");
      }
      console.log("Trace window visible on secondary monitor, inactive and muted");
      const record = 'import("/aimval-trace.mjs").then(module=>module.runTrace('
        + JSON.stringify(run) + ')).then(text=>({text}),error=>({error:error.stack??String(error)}))';
      const result = await win.webContents.executeJavaScript(record);
      if (result.error) throw Error(result.error);
      fs.writeFileSync(path.join(runDir, "result.jsonl"), result.text, "utf8");
      app.quit();
    } catch (error) {
      fail(error);
    }
  });
  win.loadURL(origin + originPath).catch(fail);
  return win;
};

// The renderer's normal upstream request filter allows only this app's local assets.
// Disable Node-side requests as well, including upstream's workshop fallback.
globalThis.fetch = async () => { throw Error("Remote services are disabled for trace recording"); };
const launcher = path.join(scratch, "worker-test-main.cjs");
const compiled = new Module(launcher, module);
compiled.filename = launcher;
compiled.paths = Module._nodeModulePaths(scratch);
try {
  compiled._compile(replaceOnce(readText(launcher),
    "const root=path.resolve(__dirname,'..'),profile=path.join(root,'test-data/worker-test');",
    "const root=process.env.AIMVAL_TRACE_RUN,profile=root;"), launcher);
} catch (error) {
  fail(error);
}

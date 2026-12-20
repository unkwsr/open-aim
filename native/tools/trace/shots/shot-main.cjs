"use strict";

// Electron entry for the upstream side of the image compare (docs/IMAGE_COMPARE.md).
// Mirrors tools/trace/trace-main.cjs: it serves a scratch page from the patched
// upstream bundle, opens one inactive muted window on the secondary display and
// patches only the shot entry points. Finished PNGs are POSTed back to the same
// origin so no large buffers cross the executeJavaScript bridge.
const fs = require("node:fs");
const Module = require("node:module");
const path = require("node:path");
const { app, BrowserWindow, screen, session } = require("electron");
const { replaceOnce } = require("../patch-trace.cjs");
const { transform } = require("./patch-shot.cjs");

const scratch = process.env.AIMVAL_SHOT_APP;
const runDir = process.env.AIMVAL_SHOT_RUN;
if (!scratch || !runDir) throw Error("Launch through render-upstream.mjs");
const read = fs.readFileSync.bind(fs);
const readText = file => read(file, "utf8");
const workerShot = readText(path.join(__dirname, "shot-worker.mjs"));
const page = readText(path.join(__dirname, "shot-page.mjs"));
const run = JSON.parse(readText(path.join(runDir, "input.json")));
const originPath = "/aimval-shot";
const pagePath = "/aimval-shot.mjs";
const maxImageBytes = 32 * 1024 * 1024;

app.commandLine.appendSwitch("mute-audio");
app.commandLine.appendSwitch("disable-background-networking");
app.commandLine.appendSwitch("disable-component-update");
app.setPath("userData", runDir);

const patched = new Map();
for (const base of ["next/js", "_assets/r20261021-1/next/js"]) {
  const file = path.join(scratch, "site", base, "OkAdunfX.js");
  patched.set(file, transform(file, readText(file), workerShot));
}
for (const name of ["threaded-game-bridge.mjs", "worker-game-entry.mjs"]) {
  const file = path.join(scratch, "site", "local", name);
  patched.set(file, transform(file, readText(file), workerShot));
}

const main = path.join(scratch, "main.js");
let source = readText(main);
const rep = (from, to) => { source = replaceOnce(source, from, to); };
rep('process.env.AIM_PROFILE = path.join(TEST_ROOT, "test-data");',
  'process.env.AIM_PROFILE = process.env.AIMVAL_SHOT_RUN;');
rep('const ROOT = app.isPackaged ? process.resourcesPath : path.join(__dirname, "..");',
  "const ROOT = __dirname;");
rep('mainWindow = createWindow(ORIGIN + START_PATH);',
  "mainWindow = globalThis.__aimShotWindow(ORIGIN);");
rep('require("./release-updates").register(() => mainWindow);', "");
rep("  const requested = decode(url.pathname);",
  "  const requested = decode(url.pathname);\n"
  + "  if (globalThis.__aimShotResponse(requested, req, res)) return;");
rep("  if (req.method !== \"GET\" && req.method !== \"HEAD\" && !lookupPost) {",
  "  const shotPost = req.method === \"POST\""
  + " && decode(new URL(req.url, ORIGIN).pathname) === \"/aimval-shot-upload\";\n"
  + "  if (req.method !== \"GET\" && req.method !== \"HEAD\" && !lookupPost && !shotPost) {");
rep('dialog.showErrorBox("openVaim", msg);', "throw Error(msg);");
patched.set(main, source);

// Upstream's worker launcher wraps readFileSync too. It applies its production
// transforms to the shot-instrumented source returned here.
fs.readFileSync = function (file, ...args) {
  const value = typeof file === "string" ? patched.get(path.normalize(file)) : undefined;
  if (value === undefined) return read(file, ...args);
  const encoding = typeof args[0] === "string" ? args[0] : args[0]?.encoding;
  return encoding ? value : Buffer.from(value, "utf8");
};

globalThis.__aimShotResponse = (request, req, res) => {
  if (request === originPath) {
    res.writeHead(200, { "Content-Type": "text/html; charset=utf-8" });
    res.end('<!doctype html><title>openVaim shot</title>'
      + '<body style="margin:0;background:#111820"><main style="height:100vh"></main>');
  } else if (request === pagePath) {
    res.writeHead(200, { "Content-Type": "text/javascript; charset=utf-8" });
    res.end(page);
  } else if (request === "/aimval-shot-upload") {
    const url = new URL(req.url, "http://localhost");
    if (url.searchParams.get("token") !== run.receiver.token) {
      res.writeHead(403).end();
      return true;
    }
    const name = url.searchParams.get("name") ?? "";
    if (!/^[0-9]+\.png$/.test(name)) {
      res.writeHead(400).end();
      return true;
    }
    const chunks = [];
    let size = 0;
    req.on("data", chunk => {
      size += chunk.length;
      if (size > maxImageBytes) {
        res.writeHead(413).end();
        req.destroy();
        return;
      }
      chunks.push(chunk);
    });
    req.on("end", () => {
      if (res.writableEnded) return;
      try {
        const target = path.join(run.outDir, name);
        fs.mkdirSync(path.dirname(target), { recursive: true });
        fs.writeFileSync(target, Buffer.concat(chunks));
        res.writeHead(204, { "Cache-Control": "no-store" }).end();
      } catch (error) {
        console.error(error);
        res.writeHead(500).end();
      }
    });
    req.on("error", () => res.writeHead(400).end());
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

// Finished PNGs are POSTed back to the same local origin, so the game server keeps
// serving port 8123 and no extra listener or large IPC payload is needed.


globalThis.__aimShotWindow = origin => {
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
        throw Error("Shot window failed the monitor, visibility, focus or audio check");
      }
      console.log("Shot window visible on secondary monitor, inactive and muted");
      fs.writeFileSync(path.join(runDir, "input.json"), JSON.stringify(run), "utf8");
      const capture = 'import("/aimval-shot.mjs").then(module=>module.runShot('
        + JSON.stringify(run) + ')).then(value=>({value}),error=>({error:error.stack??String(error)}))';
      const result = await win.webContents.executeJavaScript(capture);
      if (result.error) throw Error(result.error);
      const images = result.value?.images ?? [];
      if (images.length !== run.poses.length) {
        throw Error("Rendered " + images.length + " of " + run.poses.length + " poses");
      }
      for (const [index, pose] of run.poses.entries()) {
        const file = path.join(run.outDir, (pose.name ?? String(index)) + ".png");
        const stat = fs.statSync(file);
        if (stat.size < 4096) throw Error("Short PNG: " + file);
      }
      console.log("Rendered " + images.length + " poses to " + run.outDir);
      app.exit(0);
    } catch (error) {
      fail(error);
    }
  });
  win.loadURL(origin + originPath).catch(fail);
  return win;
};

// The renderer's normal upstream request filter allows only this app's local assets.
// Disable Node-side requests as well, including upstream's workshop fallback.
globalThis.fetch = async () => { throw Error("Remote services are disabled for shot capture"); };
const launcher = path.join(scratch, "worker-test-main.cjs");
const compiled = new Module(launcher, module);
compiled.filename = launcher;
compiled.paths = Module._nodeModulePaths(scratch);
try {
  compiled._compile(replaceOnce(readText(launcher),
    "const root=path.resolve(__dirname,'..'),profile=path.join(root,'test-data/worker-test');",
    "const root=process.env.AIMVAL_SHOT_RUN,profile=root;"), launcher);
} catch (error) {
  fail(error);
}

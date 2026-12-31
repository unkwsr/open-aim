// aim-core-v1 (22 Dec 2026): the game's background program without Electron (webview2-engine-plan.md, step 1).
//   node aim-core.js --host [--port=8137]
// Runs the same main.js; require("electron") gives electron-host.js instead. Started by the engine, which reads
// JSON lines from stdout ("ready" has the page address and the script to inject) and answers on stdin.
const { Console } = require("console");
const Module = require("module");
const path = require("path");

// stdout belongs to the host; logs go to stderr.
globalThis.console = new Console(process.stderr, process.stderr);

const host = path.join(__dirname, "electron-host.js");
const resolve = Module._resolveFilename;
Module._resolveFilename = function (request, ...rest) {
  return request === "electron" ? host : resolve.call(this, request, ...rest);
};
// The installed game starts through the same file as with Electron (its release-only changes, package.json extraMetadata).
require(require("electron").app.isPackaged ? "./worker-test-main.cjs" : "./main.js");

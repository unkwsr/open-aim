// mac-engine-v1: runs INSIDE Wine (Windows openVaim.exe as plain Node). Serves the engine's named pipe and joins it to
// the Mac app's loopback socket, byte for byte. Ends with either side, so no engine is left behind.
const net = require("net");
const fs = require("fs");
const { spawn } = require("child_process");
const { OV_PORT, OV_TOKEN, OV_EXE, OV_LOG, ...env } = process.env;
delete env.ELECTRON_RUN_AS_NODE;
const log = (s) => { try { fs.appendFileSync(OV_LOG, `${new Date().toISOString()} ${s}\n`); } catch {} };
let child = null;
const end = (why, code = 1) => { log(why); try { if (child && child.exitCode === null) child.kill(); } catch {} process.exit(code); };
process.on("uncaughtException", (e) => end("error " + e.stack));
const name = `openvaim-round-${process.pid}`;
const mac = net.connect(Number(OV_PORT), "127.0.0.1", () => {
  mac.setNoDelay(true);
  mac.write(OV_TOKEN + "\n");
  mac.pause();
  net.createServer((pipe) => {
    log("engine connected");
    pipe.on("data", (d) => mac.write(d));
    mac.on("data", (d) => pipe.write(d));
    mac.resume();
    pipe.on("error", (e) => log("pipe " + e.message));
  }).listen("\\\\.\\pipe\\" + name, () => {
    child = spawn(OV_EXE, ["--host-pipe", name], { env, stdio: "ignore", windowsHide: false });
    child.on("error", (e) => end("spawn " + e.message));
    child.on("exit", (code) => end("engine exit " + code, code ?? 1));
  });
});
mac.on("error", (e) => end("socket " + e.message));
mac.on("close", () => setTimeout(() => end("app closed", 0), 1500));

// Coach in a real Electron, the way the game loads it: `pnpm run smoke` after `pnpm run build`. A stand-in page takes the
// game's place. It checks that Coach starts, links to the page, comes back after a crash, can be switched off and on, and
// answers through the MCP server that Claude starts. Everything is in temporary folders.
const { app, BrowserWindow, ipcMain } = require("electron");
const { spawn } = require("node:child_process");
const { mkdtempSync, readFileSync } = require("node:fs");
const http = require("node:http");
const { tmpdir } = require("node:os");
const { join } = require("node:path");

const temp = mkdtempSync(join(tmpdir(), "coach-smoke-"));
app.setPath("userData", join(temp, "electron"));
process.env.VAIM_COACH_HOME = join(temp, "VaimCoach");
process.env.VAIM_DEMOS_DIR = join(temp, "Demos");
const home = process.env.VAIM_COACH_HOME;
const dir = join(__dirname, "..", "embed");

const json = (file) => {
  try {
    return JSON.parse(readFileSync(file, "utf8"));
  } catch {
    return null;
  }
};
const alive = (pid) => {
  try {
    process.kill(pid, 0);
    return true;
  } catch {
    return false;
  }
};
async function until(what, check, ms = 40_000) {
  const start = Date.now();
  for (;;) {
    const v = await check();
    if (v) {
      console.log(`ok   ${what} (${((Date.now() - start) / 1000).toFixed(1)} s)`);
      return v;
    }
    if (Date.now() - start > ms) throw new Error(`not in time: ${what}`);
    await new Promise((r) => setTimeout(r, 200));
  }
}
const api = () => json(join(home, "api.json"));
const attached = async () => {
  const a = api();
  if (!a) return false;
  const r = await fetch(`http://127.0.0.1:${a.port}/v1/health`, { headers: { authorization: `Bearer ${a.token}` } }).catch(() => null);
  return !!r?.ok && (await r.json()).openVaimAttached;
};
/** Asks the MCP server for the tools and one answer, as Claude does. */
const askMcp = () =>
  new Promise((resolve, reject) => {
    const p = spawn(process.execPath, [join(dir, "mcp.mjs")], { env: { ...process.env, ELECTRON_RUN_AS_NODE: "1" }, stdio: ["pipe", "pipe", "inherit"], windowsHide: true });
    const timer = setTimeout(() => (p.kill(), reject(new Error("the MCP server did not answer"))), 20_000);
    let out = "";
    p.stdout.on("data", (d) => {
      out += d;
      const hit = out.split("\n").find((l) => l.includes('"id":2'));
      if (!hit) return;
      clearTimeout(timer);
      p.kill();
      const r = JSON.parse(hit).result;
      if (r?.isError || !/unreviewedClips/.test(JSON.stringify(r))) reject(new Error(hit.slice(0, 500)));
      else resolve(true);
    });
    const send = (m) => p.stdin.write(JSON.stringify({ jsonrpc: "2.0", ...m }) + "\n");
    send({ id: 1, method: "initialize", params: { protocolVersion: "2025-06-18", capabilities: {}, clientInfo: { name: "smoke", version: "1" } } });
    send({ method: "notifications/initialized" });
    send({ id: 2, method: "tools/call", params: { name: "get_profile_summary", arguments: {} } });
  });

async function run() {
  await app.whenReady();
  await new Promise((r) => http.createServer((_q, a) => a.end("<!doctype html><title>game</title><body></body>")).listen(8000, "127.0.0.1", r));
  const win = new BrowserWindow({ show: false, webPreferences: { preload: join(__dirname, "embed-preload.cjs") } });
  await win.loadURL("http://localhost:8000/aim");

  const ready = [];
  const coach = require(join(dir, "main.cjs")).createEmbeddedCoach({ exe: process.execPath, version: "0.0.0", isolated: true, onReady: (r) => ready.push(r), getWindow: () => win, log: console.log });
  ipcMain.on("page", (_e, m) => coach.fromPage(m));
  coach.start();
  const first = (await until("Coach runs", api)).pid;
  await until("linked to the page", attached);
  await askMcp();
  console.log("ok   MCP answers while the game runs");

  win.webContents.reload();
  await new Promise((r) => setTimeout(r, 1_000));
  await until("linked again after a reload", attached);

  process.kill(first, "SIGKILL");
  await until("back after a crash", async () => api()?.pid !== first && (await attached()));
  await coach.off();
  if (api() || coach.running()) throw new Error("still there after switching off");
  coach.start(true);
  await until("switched off and on again", async () => ready.length === 3 && (await attached()));
  const last = api().pid;
  coach.stop();
  await until("ends with the game", () => !alive(last), 5_000);
  await askMcp();
  console.log("ok   MCP answers while the game is closed");
}
app.on("window-all-closed", () => {});
run().then(
  () => app.exit(0),
  (e) => {
    console.error(e);
    try {
      console.error(readFileSync(join(home, "logs", "coach.log"), "utf8").slice(-4_000));
    } catch {
      /* no log */
    }
    app.exit(1);
  },
);

// patch-updater-v1 helper. Started by the game (its own exe with ELECTRON_RUN_AS_NODE=1) from a plain copy in
// <install>/.openvaim-update/, after the changed files were downloaded and verified there.
//   1. wait for the game process to exit (its files are locked while it runs)
//   2. move each old file into backup/ and the new one into resources/; move removed files into backup/
//   3. on any error put every moved file back, so the old version still works
//   4. write update-result.json for the game, start the game again, delete the staging folder
// Usage: <exe> patch-apply.cjs <plan.json> <game pid>
"use strict";
// original-fs: Electron's fs (also in run-as-node mode) would treat app.asar as a folder.
const fs = (() => { try { return require("original-fs"); } catch { return require("node:fs"); } })();
const path = require("node:path");
const { spawn, spawnSync } = require("node:child_process");

const planFile = process.argv[2];
const gamePid = Number(process.argv[3]);
const plan = JSON.parse(fs.readFileSync(planFile, "utf8"));
const resources = path.join(plan.installDir, "resources");
const staged = path.join(plan.staging, "files");
const backup = path.join(plan.staging, "backup");
const log = [];
const note = text => log.push(new Date().toISOString() + " " + text);
const sleep = ms => new Promise(r => setTimeout(r, ms));
const parts = rel => rel.split("/");

function alive(pid) { try { process.kill(pid, 0); return true; } catch (e) { return e.code === "EPERM"; } }
// Antivirus or the closing game can hold a file for a moment: retry for up to ~20 s.
async function retry(fn) {
  for (let i = 0; ; i++) {
    try { return fn(); } catch (e) {
      if (i >= 40 || !["EBUSY", "EPERM", "EACCES", "ENOTEMPTY"].includes(e.code)) throw e;
      await sleep(500);
    }
  }
}
function moveSync(from, to) {
  fs.mkdirSync(path.dirname(to), { recursive: true });
  fs.renameSync(from, to); // staging lives inside the install folder: same drive, so a rename
}

async function main() {
  const started = Date.now();
  while (Number.isInteger(gamePid) && gamePid > 0 && alive(gamePid)) {
    if (Date.now() - started > 120000) throw new Error("The game did not close.");
    await sleep(200);
  }
  await sleep(300);
  const journal = []; // [kind, a, b] to undo in reverse
  try {
    for (const rel of plan.remove) {
      const target = path.join(resources, ...parts(rel));
      if (!fs.existsSync(target)) continue;
      await retry(() => moveSync(target, path.join(backup, ...parts(rel))));
      journal.push(["restore", rel]);
    }
    for (const rel of plan.replace) {
      const target = path.join(resources, ...parts(rel));
      if (fs.existsSync(target)) {
        await retry(() => moveSync(target, path.join(backup, ...parts(rel))));
        journal.push(["restore", rel]);
      }
      await retry(() => moveSync(path.join(staged, ...parts(rel)), target));
      journal.push(["unplace", rel]);
    }
    note(`replaced ${plan.replace.length}, removed ${plan.remove.length}`);
  } catch (error) {
    note("apply failed: " + (error.stack || error));
    for (const [kind, rel] of journal.reverse()) {
      const target = path.join(resources, ...parts(rel));
      try {
        if (kind === "unplace") await retry(() => fs.rmSync(target, { force: true }));
        else await retry(() => moveSync(path.join(backup, ...parts(rel)), target));
      } catch (e) { note("rollback " + rel + " failed: " + e.message); }
    }
    throw error;
  }
  // Windows "Installed apps" version (best effort; the next full installer would also fix it).
  try {
    const root = "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
    const query = spawnSync("reg", ["query", root, "/s", "/v", "InstallLocation"], { encoding: "utf8", windowsHide: true });
    let key = null;
    for (const line of (query.stdout || "").split(/\r?\n/)) {
      if (line.startsWith("HKEY_")) key = line.trim();
      const m = /InstallLocation\s+REG_\w+\s+(.*)$/i.exec(line);
      if (line.startsWith("HKEY_")) continue;
      if (key && m && path.resolve(m[1].trim()).toLowerCase() === path.resolve(plan.installDir).toLowerCase()) {
        spawnSync("reg", ["add", key, "/v", "DisplayVersion", "/t", "REG_SZ", "/d", plan.version, "/f"], { windowsHide: true });
        note("registry version set on " + key);
      }
    }
  } catch (e) { note("registry: " + e.message); }
}

function relaunch() {
  try {
    const exe = ["openVaim.exe", "AimTrainer.exe"].map(n => path.join(plan.installDir, n)).find(f => fs.existsSync(f));
    const env = { ...process.env }; delete env.ELECTRON_RUN_AS_NODE;
    if (exe && !plan.noRelaunch) spawn(exe, [], { detached: true, stdio: "ignore", env, cwd: plan.installDir }).unref();
  } catch (e) { note("relaunch: " + e.message); }
}
function writeResult(result) {
  try { fs.writeFileSync(plan.resultFile, JSON.stringify({ ...result, version: plan.version, at: Date.now(), log }, null, 1)); } catch {}
}

main().then(() => {
  writeResult({ ok: true });
  relaunch();
  try { fs.rmSync(plan.staging, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }); } catch {}
}, error => {
  writeResult({ ok: false, error: String(error && error.message || error) });
  relaunch();
  // keep the staging folder only if a rollback might have left files in backup/
  try { if (!fs.existsSync(backup) || !fs.readdirSync(backup).length) fs.rmSync(plan.staging, { recursive: true, force: true }); } catch {}
});

// patch-updater-v1 helper. Started by the game (its own exe with ELECTRON_RUN_AS_NODE=1) from a plain copy in
// <install>/.openvaim-update/, after the changed files were downloaded and verified there.
// The on-disk transaction covers resource changes before the final atomic app.asar switch.
// The game can roll them back on its next startup if this helper is interrupted.
// Usage: <exe> patch-apply.cjs <plan.json> <game pid>
"use strict";
// original-fs: Electron's fs (also in run-as-node mode) would treat app.asar as a folder.
const fs = (() => { try { return require("original-fs"); } catch { return require("node:fs"); } })();
const path = require("node:path");
const { spawn, spawnSync } = require("node:child_process");

const STAGING = ".openvaim-update";
const ARCHIVE = "app.asar";
const log = [];
const note = text => log.push(new Date().toISOString() + " " + text);
const sleep = ms => new Promise(r => setTimeout(r, ms));

function updatePaths(installDir) {
  const staging = path.join(installDir, STAGING);
  return {
    staging,
    resources: path.join(installDir, "resources"),
    staged: path.join(staging, "files"),
    backup: path.join(staging, "backup"),
    transaction: path.join(staging, "transaction.json"),
  };
}

function atomicJson(file, data) {
  fs.writeFileSync(file + ".tmp", JSON.stringify(data), { flush: true });
  fs.renameSync(file + ".tmp", file);
}

function hasPendingPatch(installDir) {
  const dirs = updatePaths(installDir);
  // Keep the remaining backups of older helpers too, even if they have no transaction.
  return fs.existsSync(dirs.transaction) || fs.existsSync(dirs.backup);
}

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

function begin(dirs, plan) {
  const archive = plan.replace.find(rel => rel.toLowerCase() === ARCHIVE);
  for (const rel of plan.replace) fs.statSync(path.join(dirs.staged, rel));
  const replace = plan.replace.filter(rel => rel !== archive);
  const added = replace.filter(rel => !fs.existsSync(path.join(dirs.resources, rel)));
  const transaction = { pid: process.pid, version: plan.version, replace, remove: plan.remove, added, archive };
  atomicJson(dirs.transaction, transaction);
  return transaction;
}

function rollBack(dirs, transaction) {
  const added = new Set(transaction.added);
  for (const rel of [...transaction.remove, ...transaction.replace].reverse()) {
    const saved = path.join(dirs.backup, rel);
    const target = path.join(dirs.resources, rel);
    if (fs.existsSync(saved)) moveSync(saved, target);
    else if (added.has(rel)) fs.rmSync(target, { force: true });
  }
}

function finish(dirs, resultFile, version, result) {
  atomicJson(resultFile, { ...result, version, at: Date.now(), log });
  fs.rmSync(dirs.transaction, { force: true });
  try { fs.rmSync(dirs.staging, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }); } catch {}
}

function recoverInterruptedPatch(installDir, userData) {
  const dirs = updatePaths(installDir);
  if (!fs.existsSync(dirs.transaction)) return true;
  const transaction = JSON.parse(fs.readFileSync(dirs.transaction, "utf8"));
  if (alive(transaction.pid)) return false;
  // The staged archive disappears only when its atomic rename has committed the update.
  const committed = !!transaction.archive && !fs.existsSync(path.join(dirs.staged, transaction.archive));
  if (!committed) rollBack(dirs, transaction);
  finish(dirs, path.join(userData, "update-result.json"), transaction.version, committed
    ? { ok: true }
    : { ok: false, error: "The quick update was interrupted and rolled back." });
  return true;
}

async function apply(dirs, transaction, gamePid) {
  const started = Date.now();
  while (Number.isInteger(gamePid) && gamePid > 0 && alive(gamePid)) {
    if (Date.now() - started > 120000) throw new Error("The game did not close.");
    await sleep(200);
  }
  await sleep(300);
  for (const rel of [...transaction.remove, ...transaction.replace]) {
    const target = path.join(dirs.resources, rel);
    if (fs.existsSync(target)) await retry(() => moveSync(target, path.join(dirs.backup, rel)));
  }
  for (const rel of transaction.replace) {
    await retry(() => moveSync(path.join(dirs.staged, rel), path.join(dirs.resources, rel)));
  }
  if (transaction.archive) {
    await retry(() => moveSync(path.join(dirs.staged, transaction.archive), path.join(dirs.resources, transaction.archive)));
  }
}

function setDisplayVersion(plan) {
  // Windows "Installed apps" version (best effort; the next full installer would also fix it).
  try {
    const root = "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
    const query = spawnSync("reg", ["query", root, "/s", "/v", "InstallLocation"], { encoding: "utf8", windowsHide: true });
    // odd-pcs-v1: "reg" prints in the PC's old code page, so letters like \u00e9 do not match; compare the plain letters.
    const plain = (dir) => path.resolve(dir).toLowerCase().replace(/(?:[^\x20-\x7e]|\?)+/g, "?");
    let key = null;
    for (const line of (query.stdout || "").split(/\r?\n/)) {
      if (line.startsWith("HKEY_")) key = line.trim();
      const m = /InstallLocation\s+REG_\w+\s+(.*)$/i.exec(line);
      if (line.startsWith("HKEY_")) continue;
      if (key && m && plain(m[1].trim()) === plain(plan.installDir)) {
        spawnSync("reg", ["add", key, "/v", "DisplayVersion", "/t", "REG_SZ", "/d", plan.version, "/f"], { windowsHide: true });
        note("registry version set on " + key);
      }
    }
  } catch (e) { note("registry: " + e.message); }
}

function relaunch(plan) {
  try {
    const exe = ["openVaim.exe", "AimTrainer.exe"].map(n => path.join(plan.installDir, n)).find(f => fs.existsSync(f));
    const env = { ...process.env }; delete env.ELECTRON_RUN_AS_NODE;
    if (exe && !plan.noRelaunch) spawn(exe, [], { detached: true, stdio: "ignore", env, cwd: plan.installDir }).unref();
  } catch (e) { note("relaunch: " + e.message); }
}

async function run(planFile, gamePid) {
  const plan = JSON.parse(fs.readFileSync(planFile, "utf8"));
  const dirs = updatePaths(plan.installDir);
  let transaction;
  let result;
  try {
    transaction = begin(dirs, plan);
    process.send?.("ready", () => { if (process.connected) process.disconnect(); });
    await apply(dirs, transaction, gamePid);
    result = { ok: true };
  } catch (error) {
    note("apply failed: " + (error.stack || error));
    if (transaction) await retry(() => rollBack(dirs, transaction));
    result = { ok: false, error: error.message };
  }
  finish(dirs, plan.resultFile, plan.version, result);
  if (result.ok) setDisplayVersion(plan);
  relaunch(plan);
}

if (require.main === module) {
  run(process.argv[2], Number(process.argv[3])).catch(error => {
    console.error(error);
    process.exitCode = 1;
  });
}

module.exports = { STAGING, hasPendingPatch, recoverInterruptedPatch, run };

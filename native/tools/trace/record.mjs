import assert from "node:assert/strict";
import { spawn, spawnSync } from "node:child_process";
import {
  copyFileSync, existsSync, lstatSync, mkdirSync, mkdtempSync, readFileSync, readdirSync,
  realpathSync, renameSync, rmSync, symlinkSync, writeFileSync,
} from "node:fs";
import net from "node:net";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";
import { scenario } from "./scenarios.mjs";
import { transform } from "./patch-trace.cjs";

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, "../..");
const scratch = path.join(root, "build/upstream-app");
const temp = path.join(root, "build/tmp/trace");
const upstream = path.resolve(process.env.AIMVAL_UPSTREAM ?? path.join(root, ".upstream/open-aim"));
const pinned = "91eb5be6415a952ccb07fec2aa953f56569d221a";
const port = 8123;

function command(exe, args, options = {}) {
  const result = spawnSync(exe, args, { encoding: "utf8", windowsHide: true, ...options });
  if (result.error) throw result.error;
  if (result.status !== 0) throw Error(exe + " failed: " + result.stderr?.trim());
  return result.stdout?.trim();
}

function prepareScratch() {
  const commit = command("git", ["-C", upstream, "rev-parse", "HEAD"]);
  assert.equal(commit, pinned, "Use the pinned upstream checkout");
  for (const dir of [scratch, temp]) {
    mkdirSync(dir, { recursive: true });
    assert.equal(realpathSync(dir).toLowerCase(), dir.toLowerCase(), "Scratch path is redirected");
  }

  const appSource = path.join(upstream, "app");
  for (const item of readdirSync(appSource, { withFileTypes: true })) {
    if (!item.isFile()) continue;
    const destination = path.join(scratch, item.name);
    if (existsSync(destination)) assert.ok(!lstatSync(destination).isSymbolicLink(), destination);
    copyFileSync(path.join(appSource, item.name), destination);
  }
  for (const [name, source] of Object.entries({
    base: path.join(upstream, "base"),
    site: path.join(appSource, "site"),
    i18n: path.join(appSource, "i18n"),
    studio: path.join(appSource, "studio"),
  })) {
    const link = path.join(scratch, name);
    if (!existsSync(link)) symlinkSync(source, link, "junction");
    assert.equal(realpathSync(link).toLowerCase(), realpathSync(source).toLowerCase(), name);
  }

  // Validate our anchors in both upstream bundle trees before Electron can open a window.
  const worker = readFileSync(path.join(here, "worker-trace.mjs"), "utf8");
  for (const file of [
    "next/js/OkAdunfX.js", "next/js/CnrSARj_.js",
    "_assets/r20261021-1/next/js/OkAdunfX.js", "_assets/r20261021-1/next/js/CnrSARj_.js",
    "local/threaded-game-bridge.mjs", "local/worker-game-entry.mjs",
  ]) {
    transform(file, readFileSync(path.join(scratch, "site", file), "utf8"), worker);
  }

  const electron = path.join(scratch, "node_modules/electron/dist/electron.exe");
  if (!existsSync(electron)) {
    const env = {
      ...process.env,
      npm_config_cache: path.join(temp, "npm-cache"),
      ELECTRON_CACHE: path.join(temp, "electron-cache"),
    };
    command(process.env.ComSpec ?? "cmd.exe", ["/d", "/c", "npm.cmd ci --no-audit --no-fund"],
      { cwd: scratch, env, stdio: "inherit" });
    if (!existsSync(electron)) {
      command(process.execPath, ["node_modules/electron/install.js"],
        { cwd: scratch, env, stdio: "inherit" });
    }
  }
  assert.ok(existsSync(electron), "Electron binary is missing after npm ci");
  return electron;
}

async function assertPortFree() {
  const probe = net.createServer();
  await new Promise((resolve, reject) => {
    probe.once("error", reject);
    probe.listen(port, "127.0.0.1", () => probe.close(resolve));
  });
}

function outputPath(name, requested) {
  const output = path.resolve(requested ?? path.join(temp, name + ".jsonl"));
  let parent = path.dirname(output);
  while (!existsSync(parent)) parent = path.dirname(parent);
  const resolved = path.resolve(realpathSync(parent), path.relative(parent, output));
  const relative = path.relative(realpathSync(root), resolved);
  assert.ok(["traces", path.join("build", "tmp")]
    .some(folder => relative.startsWith(folder + path.sep)),
  "Trace output must be under the worktree's traces or build/tmp directory");
  if (existsSync(output)) assert.ok(!lstatSync(output).isSymbolicLink(), "Trace output is redirected");
  return resolved;
}

function validate(text, tape) {
  assert.ok(text.endsWith("\n"), "Trace is missing the final newline");
  const rows = text.trimEnd().split("\n").map(line => JSON.parse(line));
  assert.equal(rows.length, tape.length, "Trace frame count");
  for (const [index, row] of rows.entries()) {
    assert.equal(row.frame, index);
    assert.equal(row.tick, index + 1);
    assert.equal(row.dt, 1 / 128);
    for (const field of ["keys", "buttons", "mouse"]) {
      assert.deepEqual(row.input[field], tape[index][field]);
    }
    for (const field of ["camera", "player"]) {
      assert.ok([row[field].yaw, row[field].pitch, ...Object.values(row[field].position)]
        .every(Number.isFinite), "Invalid " + field + " in frame " + index);
    }
  }
  return rows;
}

async function record() {
  const { values } = parseArgs({ options: {
    scenario: { type: "string" },
    out: { type: "string" },
    "check-patches": { type: "boolean" },
  } });
  if (!values.scenario && !values["check-patches"]) {
    throw Error("Usage: node tools/trace/record.mjs --scenario NAME [--out FILE]");
  }
  const run = values.scenario ? scenario(values.scenario, upstream) : null;
  const electron = prepareScratch();
  if (values["check-patches"]) {
    console.log("Trace patch anchors passed in both upstream bundle trees");
    return;
  }
  const output = outputPath(values.scenario, values.out);
  const guard = path.join(path.dirname(fileURLToPath(import.meta.url)), "..", "game-guard.mjs");
  command(process.execPath, [guard], { stdio: "inherit" });
  await assertPortFree();

  const runDir = mkdtempSync(path.join(temp, values.scenario + "-"));
  writeFileSync(path.join(runDir, "input.json"), JSON.stringify(run), "utf8");
  const env = { ...process.env, AIMVAL_TRACE_APP: scratch, AIMVAL_TRACE_RUN: runDir };
  delete env.ELECTRON_RUN_AS_NODE;
  const child = spawn(electron, [
    path.join(here, "trace-main.cjs"),
    "--port=" + port, "--user-data-dir=" + runDir, "--mute-audio",
  ], {
    cwd: scratch,
    env,
    stdio: ["ignore", "pipe", "pipe"],
    windowsHide: true,
  });
  child.stdout.pipe(process.stdout);
  child.stderr.pipe(process.stderr);
  const finished = new Promise((resolve, reject) => {
    child.once("error", reject);
    child.once("close", (code, signal) => {
      if (code === 0) resolve();
      else reject(Error("Electron exited: " + (signal ?? code)));
    });
  });
  const killTree = () => {
    if (child.pid && child.exitCode === null && child.signalCode === null) {
      spawnSync("taskkill.exe", ["/PID", String(child.pid), "/T", "/F"],
        { stdio: "ignore", windowsHide: true, timeout: 5000 });
    }
  };
  const interrupt = () => killTree();
  process.on("SIGINT", interrupt);
  process.on("SIGTERM", interrupt);
  let timedOut = false;
  const timeout = setTimeout(() => { timedOut = true; killTree(); }, 150_000);
  try {
    await finished;
  } catch (error) {
    if (timedOut) throw Error("Electron trace timed out: " + runDir, { cause: error });
    throw error;
  } finally {
    clearTimeout(timeout);
    process.off("SIGINT", interrupt);
    process.off("SIGTERM", interrupt);
    killTree();
  }

  const result = path.join(runDir, "result.jsonl");
  const rows = validate(readFileSync(result, "utf8"), run.tape);
  mkdirSync(path.dirname(output), { recursive: true });
  renameSync(result, output);
  assert.equal(realpathSync(runDir).toLowerCase(), runDir.toLowerCase());
  rmSync(runDir, { recursive: true, maxRetries: 3 });
  console.log(rows.length + " frames from " + values.scenario + " -> " + output);
}

record().catch(error => {
  console.error(error);
  process.exitCode = 1;
});

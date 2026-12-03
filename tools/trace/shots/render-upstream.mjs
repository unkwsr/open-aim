import assert from "node:assert/strict";
import { spawn, spawnSync } from "node:child_process";
import {
  copyFileSync, existsSync, lstatSync, mkdirSync, mkdtempSync, readFileSync, readdirSync,
  realpathSync, rmSync, symlinkSync, writeFileSync,
} from "node:fs";
import net from "node:net";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";
import { transform } from "./patch-shot.cjs";

// Renders fixed camera poses with the pinned upstream openVaim renderer at
// 1920x1080. See docs/IMAGE_COMPARE.md. Provisioning mirrors tools/trace/record.mjs;
// the scratch app lives under build/ and links the read-only upstream asset trees.
const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, "../../..");
const scratch = path.join(root, "build/upstream-app");
const temp = path.join(root, "build/tmp/shots");
const upstream = path.resolve(process.env.AIMVAL_UPSTREAM ?? path.join(root, ".upstream/open-aim"));
const pinned = "f74986c5b731826985c9a325efd165d404b0d5b8";
const port = 8123;
const defaultOut = path.join(root, "build/validation/m2-upstream-shots");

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

  // Validate our anchors in both upstream bundle trees before Electron opens a window.
  const shotWorker = readFileSync(path.join(here, "shot-worker.mjs"), "utf8");
  for (const file of [
    "next/js/OkAdunfX.js", "_assets/r20261021-1/next/js/OkAdunfX.js",
    "local/threaded-game-bridge.mjs", "local/worker-game-entry.mjs",
  ]) {
    transform(file, readFileSync(path.join(scratch, "site", file), "utf8"), shotWorker);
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

function loadPoses(requested) {
  const file = path.resolve(requested ?? process.env.AIMVAL_POSES
    ?? path.join(root, "build/tmp/poses.json"));
  if (!existsSync(file)) {
    throw Error("Pose file not found: " + file
      + "\nCopy data/render/poses.json from the content worktree to build/tmp/poses.json"
      + " or pass --poses <file>.");
  }
  return { file, catalog: JSON.parse(readFileSync(file, "utf8")) };
}

function sceneDoc(source, pose) {
  const file = path.join(upstream, "scenarios", source);
  const parsed = JSON.parse(readFileSync(file, "utf8"));
  const { doc } = parsed.scene;
  const scene = typeof doc === "string" ? JSON.parse(doc) : structuredClone(doc);
  // Map only: no bots, spawners, props or training blocks.
  scene.actors = [];
  scene.spawners = [];
  delete scene.dispatchers;
  scene.blocks = [];
  scene.environment = pose.environment;
  scene.playerSpawn = {
    position: { x: pose.eye[0], y: pose.eye[1] - 1.75, z: pose.eye[2] },
    yaw: pose.yaw,
    pitch: pose.pitch ?? 0,
  };
  return scene;
}

function safeId(value) {
  assert.ok(/^[a-z0-9_-]+$/.test(value), "Invalid map id " + value);
  return value;
}

async function run() {
  const { values } = parseArgs({ options: {
    map: { type: "string" },
    pose: { type: "string" },
    count: { type: "string" },
    poses: { type: "string" },
    out: { type: "string" },
    viewmodel: { type: "string" },
  } });
  if (!values.map) {
    throw Error("Usage: node tools/trace/shots/render-upstream.mjs --map <id>"
      + " [--pose <n> | --count <n>] [--poses <file>] [--viewmodel <id>] [--out <dir>]");
  }
  const map = safeId(values.map);
  const { catalog } = loadPoses(values.poses);
  const all = catalog.maps?.[map];
  if (!all?.length) throw Error("No poses for map " + map);
  const count = values.count === undefined ? all.length : Number(values.count);
  if (!Number.isInteger(count) || count < 1 || count > all.length ||
      (values.count !== undefined && values.pose !== undefined)) {
    throw Error("--count must select 1 to " + all.length + " poses without --pose");
  }
  const selected = values.pose === undefined
    ? all.slice(0, count).map((pose, index) => ({ pose, index }))
    : (() => {
      const index = Number(values.pose);
      if (!Number.isInteger(index) || index < 0 || index >= all.length) {
        throw Error("Pose must be 0.." + (all.length - 1));
      }
      return [{ pose: all[index], index }];
    })();
  const outBase = path.resolve(values.out ?? defaultOut);
  const outDir = path.join(outBase, map);
  mkdirSync(outDir, { recursive: true });

  const electron = prepareScratch();
  const guard = path.join(path.dirname(fileURLToPath(import.meta.url)), "..", "..", "game-guard.mjs");
  command(process.execPath, [guard], { stdio: "inherit" });
  await assertPortFree();

  const runDir = mkdtempSync(path.join(temp, map + "-"));
  const doc = sceneDoc(selected[0].pose.source, selected[0].pose);
  const input = {
    doc,
    poses: selected.map(({ pose, index }) => ({
      index,
      name: String(index),
      eye: pose.eye,
      yaw: pose.yaw,
      pitch: pose.pitch ?? 0,
      environment: pose.environment,
    })),
    // Output names are the original pose indexes.
    outDir,
    receiver: {
      token: Math.random().toString(36).slice(2) + Date.now().toString(36),
      viewmodel: values.viewmodel === undefined ? undefined : safeId(values.viewmodel),
    },
  };
  writeFileSync(path.join(runDir, "input.json"), JSON.stringify(input), "utf8");

  const env = { ...process.env, AIMVAL_SHOT_APP: scratch, AIMVAL_SHOT_RUN: runDir };
  delete env.ELECTRON_RUN_AS_NODE;
  const child = spawn(electron, [
    path.join(here, "shot-main.cjs"),
    "--port=" + port, "--user-data-dir=" + runDir, "--mute-audio",
  ], { cwd: scratch, env, stdio: ["ignore", "pipe", "pipe"], windowsHide: true });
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
  const timeout = setTimeout(() => { timedOut = true; killTree(); }, 300_000);
  try {
    await finished;
  } catch (error) {
    if (timedOut) throw Error("Electron shot run timed out: " + runDir, { cause: error });
    throw error;
  } finally {
    clearTimeout(timeout);
    process.off("SIGINT", interrupt);
    process.off("SIGTERM", interrupt);
    killTree();
  }

  const written = [];
  for (const { index } of selected) {
    const file = path.join(outDir, index + ".png");
    assert.ok(existsSync(file), "Missing capture " + file);
    const stat = readFileSync(file);
    assert.ok(stat.length > 4096, "Short capture " + file);
    written.push({ file, bytes: stat.length });
    if (stat.readUInt32BE(0) !== 0x89504e47) throw Error("Not a PNG: " + file);
    const width = stat.readUInt32BE(16);
    const height = stat.readUInt32BE(20);
    assert.equal(width, 1920, "Capture width in " + file);
    assert.equal(height, 1080, "Capture height in " + file);
  }
  rmSync(runDir, { recursive: true, maxRetries: 3 });
  for (const { file, bytes } of written) console.log(file + " (" + bytes + " bytes)");
  console.log(map + ": " + written.length + " 1920x1080 captures in " + outDir);
}

run().catch(error => {
  console.error(error);
  process.exitCode = 1;
});

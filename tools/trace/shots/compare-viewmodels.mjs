import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync } from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = fileURLToPath(new URL("../../../", import.meta.url));
const executable = path.join(root, "build/dev/apps/client/aimval-engine.exe");
if (!existsSync(executable)) throw Error("Build the dev AimVal client before comparing shots.");

const results = path.join(root, "build/validation/viewmodel");
mkdirSync(results, { recursive: true });
const run = mkdtempSync(path.join(results, "compare-"));
const map = "ascent";
const count = 5;
const poses = path.join(root, "data/render/poses.json");
const project = process.cwd();

function expect(exe, args) {
  const result = spawnSync(exe, args, { cwd: root, stdio: "inherit", windowsHide: true });
  if (result.error) throw result.error;
  if (result.status === 0) return;
  throw Error(exe + " failed with exit " + result.status);
}

const guard = path.join(path.dirname(fileURLToPath(import.meta.url)), "..", "..", "game-guard.mjs");
expect(process.execPath, [guard]);
for (const id of ["vandal", "ares"]) {
  const upstream = path.join(run, id, "upstream");
  const aimval = path.join(run, id, "aimval");
  const target = path.join(aimval, map);
  mkdirSync(target, { recursive: true });
  expect(process.execPath, ["tools/trace/shots/render-upstream.mjs", "--map", map,
    "--count", String(count), "--viewmodel", id, "--poses", poses, "--out", upstream]);
  for (let i = 0; i < count; ++i) {
    expect(executable, ["--shot", map, String(i), "--viewmodel", id, "--state", "idle",
      "--out", path.join(target, i + ".png")]);
  }
  expect(process.execPath, ["tools/render/compare-shots.mjs", upstream, aimval,
    "--out", path.join(run, id, "ssim.json")]);
}
console.log("Viewmodel comparisons written to " + path.relative(project, run));

#!/usr/bin/env node
// vc-runtime-v1 (17 Dec 2026): aimval-engine.exe and its DLLs need Microsoft's C++ runtime (msvcp140*.dll,
// vcruntime140*.dll). PCs without the "Visual C++ Redistributable" could not start a native round, so the setup
// carries the runtime next to the engine (app-local, allowed by Microsoft). Copies the newest x64 CRT folder of the
// installed Visual Studio into app/build/vc-runtime; package.json puts it in resources/native. Runs in prebuild.
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const out = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..", "app", "build", "vc-runtime");
const roots = [process.env["ProgramFiles(x86)"], process.env.ProgramFiles].filter(Boolean).map(p => path.join(p, "Microsoft Visual Studio"));
const found = [];
const dirs = (p) => { try { return fs.readdirSync(p, { withFileTypes: true }).filter(e => e.isDirectory()).map(e => e.name); } catch { return []; } };
for (const vs of roots) for (const year of dirs(vs)) for (const ed of dirs(path.join(vs, year))) {
  const msvc = path.join(vs, year, ed, "VC", "Redist", "MSVC");
  for (const ver of dirs(msvc).filter(v => /^\d+\.\d+\.\d+$/.test(v))) {
    for (const crt of dirs(path.join(msvc, ver, "x64")).filter(n => /^Microsoft\.VC\d+\.CRT$/.test(n))) {
      found.push({ ver, dir: path.join(msvc, ver, "x64", crt) });
    }
  }
}
const cmp = (a, b) => a.split(".").map(Number).reduce((r, n, i) => r || n - Number(b.split(".")[i]), 0);
found.sort((a, b) => cmp(b.ver, a.ver));
if (!found.length) throw new Error("No Visual C++ runtime (VC\\Redist\\MSVC\\<ver>\\x64\\Microsoft.VC*.CRT) found. Install Visual Studio Build Tools.");
const src = found[0].dir;
fs.rmSync(out, { recursive: true, force: true });
fs.mkdirSync(out, { recursive: true });
const need = ["msvcp140.dll", "msvcp140_1.dll", "msvcp140_2.dll", "vcruntime140.dll", "vcruntime140_1.dll"];
for (const name of fs.readdirSync(src).filter(n => n.toLowerCase().endsWith(".dll"))) fs.copyFileSync(path.join(src, name), path.join(out, name));
const missing = need.filter(n => !fs.existsSync(path.join(out, n)));
if (missing.length) throw new Error("C++ runtime folder lacks " + missing.join(", ") + ": " + src);
console.log(`vc-runtime: ${fs.readdirSync(out).length} DLLs from ${src}`);

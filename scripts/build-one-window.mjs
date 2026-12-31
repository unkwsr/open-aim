#!/usr/bin/env node
// one-window-setup-v1 (22 Dec 2026, webview2-engine-plan.md step 4): the installable game without Electron.
//   openVaim.exe                     small start file (native-push/apps/shell_launcher)
//   resources/native/                aimval-engine.exe (window, 3D, menus through WebView2), node.exe, DLLs, data
//   resources/app/                   what used to be app.asar
//   resources/base, resources/site   as before
// electron-builder only wraps that folder in the same NSIS setup as before: same app ID, shortcuts and upgrade path.
//
// Usage: node scripts/build-one-window.mjs [--out app/dist-one-window] [--no-setup] [--test] [--version 9.9.9]
//   --test: own app ID and shortcut name, so installing it never touches the installed openVaim.
import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url)), appDir = path.resolve(here, "..", "app"), original = path.resolve(here, "..");
const nativeRoot = path.resolve(process.env.AIMVAL_NATIVE_ROOT || path.join(original, "..", "native-push"));
const release = path.join(nativeRoot, "build", "release", "apps");
const has = (name) => process.argv.includes("--" + name);
const value = (name) => { const i = process.argv.indexOf("--" + name); return i > 0 ? process.argv[i + 1] : null; };
const out = path.resolve(value("out") || path.join(appDir, "dist-one-window"));
const test = has("test");
const pkg = JSON.parse(fs.readFileSync(path.join(appDir, "package.json"), "utf8"));
const version = value("version") || pkg.version;
if (!/^\d+\.\d+\.\d+$/.test(version)) throw new Error("--version must look like 1.7.0");

const node = (...args) => { const r = spawnSync(process.execPath, args, { stdio: "inherit", cwd: appDir }); if (r.status) throw new Error(`${args[0]} failed`); };
node(path.join(here, "build-scenarios.mjs"));
node(path.join(here, "content-list.mjs"));
node(path.join(here, "copy-vc-runtime.mjs"));

const stage = path.join(out, "app"), resources = path.join(stage, "resources");
if (fs.existsSync(stage)) {
  if (!fs.existsSync(path.join(resources, "app", "aim-core.js"))) throw new Error(`${stage} is not a folder of this script; not deleted.`);
  fs.rmSync(stage, { recursive: true, force: true });
}
fs.mkdirSync(resources, { recursive: true });
const copy = (from, to, keep = () => true) => {
  if (!fs.existsSync(from)) throw new Error("Missing: " + from);
  fs.cpSync(from, to, { recursive: true, dereference: true, filter: (src) => keep(path.relative(from, src).split(path.sep).join("/"), path.basename(src)) });
};

copy(path.join(release, "shell_launcher", "openVaim.exe"), path.join(stage, "openVaim.exe"));

// resources/app: the same files package.json "build.files" puts in app.asar.
const app = path.join(resources, "app"), skip = new Set(["worker-trace-main.cjs", "test-maps.mjs"]);
for (const e of fs.readdirSync(appDir, { withFileTypes: true })) {
  if (e.isFile() && !skip.has(e.name) && !/\.bak/.test(e.name) && (/\.(js|cjs|mjs|css)$/.test(e.name) || ["training-set.json", "content-list.json"].includes(e.name))) {
    copy(path.join(appDir, e.name), path.join(app, e.name));
  }
}
for (const dir of ["i18n", "studio"]) copy(path.join(appDir, dir), path.join(app, dir), (rel, name) => !/\.bak/.test(name) && !(dir === "studio" && rel.startsWith("__test")));
copy(path.join(appDir, "build", "icon.ico"), path.join(app, "build", "icon.ico"));
const { name, productName, description, license } = pkg;
fs.writeFileSync(path.join(app, "package.json"), JSON.stringify({ name, productName, version, description, license, main: "aim-core.js", openVaimOneWindow: true }, null, 2));

copy(path.join(original, "base"), path.join(resources, "base"));
copy(path.join(original, "site_meta.json"), path.join(resources, "site_meta.json"));
copy(path.join(appDir, "site"), path.join(resources, "site"), (rel, base) => base !== "source.json" && !/^(aim-maps|aim-viewmodel)(\/|$)/.test(rel));

const native = path.join(resources, "native"), client = path.join(release, "client");
copy(path.join(client, "data"), path.join(native, "data"));
copy(path.join(client, "aimval-engine.exe"), path.join(native, "aimval-engine.exe"));
for (const dir of [client, path.join(appDir, "build", "vc-runtime")]) {
  for (const f of fs.readdirSync(dir).filter((n) => /\.dll$/i.test(n))) copy(path.join(dir, f), path.join(native, f));
}
copy(process.execPath, path.join(native, "node.exe"));
const licenses = path.join(resources, "licenses");
for (const [from, to] of [[path.join(path.dirname(process.execPath), "LICENSE"), "node.txt"], [path.join(nativeRoot, ".tools", "webview2", "LICENSE.txt"), "webview2.txt"]]) {
  if (fs.existsSync(from)) copy(from, path.join(licenses, to)); else console.log("NOTE: no license file at " + from);
}
let bytes = 0, count = 0;
for (const f of fs.readdirSync(stage, { recursive: true, withFileTypes: true })) if (f.isFile()) { bytes += fs.statSync(path.join(f.parentPath, f.name)).size; count++; }
console.log(`${stage}: ${count} files, ${(bytes / 1048576).toFixed(0)} MB`);

if (!has("no-setup")) {
  const { files, extraResources, extraMetadata, portable, ...build } = pkg.build;
  const config = { ...build, directories: { output: path.join(out, "setup") }, extraMetadata: { version },
    win: { ...build.win, target: ["nsis"] },
    nsis: { ...build.nsis, include: "build/installer-one-window.nsh" } };
  if (test) {
    config.appId = "local.openvaim.onewindow.test";
    Object.assign(config.nsis, { shortcutName: "openVaim ONE WINDOW TEST", createDesktopShortcut: false, artifactName: "openVaim-OneWindow-TEST-Setup.exe" });
  }
  const file = path.join(out, "electron-builder.json");
  fs.writeFileSync(file, JSON.stringify(config, null, 2));
  node(path.join(appDir, "node_modules", "electron-builder", "cli.js"), "--win", "nsis", "--prepackaged", stage, "--config", file, "--publish", "never");
}

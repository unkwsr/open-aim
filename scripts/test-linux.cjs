// The Linux Wine app: shared engine/setup/update modules, platform wiring and packaging config.
// No Wine, Electron or network needed.
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const Module = require("node:module");

const APP = path.join(__dirname, "../app");
const read = (name) => fs.readFileSync(path.join(APP, name), "utf8");

function withMock(mocks, fn) {
  const load = Module._load;
  Module._load = function (name, parent, isMain) {
    if (Object.hasOwn(mocks, name) && String(parent?.filename).startsWith(APP)) return mocks[name];
    return load.call(this, name, parent, isMain);
  };
  try { fn(); }
  finally { Module._load = load; for (const key of Object.keys(require.cache)) if (key.startsWith(APP)) delete require.cache[key]; }
}

function loadWithPlatform(platform, mocks = {}, fn) {
  const original = process.platform;
  Object.defineProperty(process, "platform", { value: platform, configurable: true });
  withMock(mocks, () => { try { fn(); } finally { Object.defineProperty(process, "platform", { value: original, configurable: true }); } });
}

test("Linux update checks only offer a newer release with a Linux app", () => {
  loadWithPlatform("linux", {}, () => {
    const { offer } = require(path.join(APP, "wine-update.js"));
    const release = (tag, name = "openVaim-linux-x86_64.AppImage", extra = {}) =>
      ({ tag_name: tag, assets: [{ name, state: "uploaded" }], ...extra });
    assert.equal(offer(release("v1.6.3"), "1.6.2", null), "v1.6.3");
    assert.equal(offer(release("v1.6.3", "openVaim-linux-x86_64.deb"), "1.6.2", null), "v1.6.3");
    assert.equal(offer(release("v1.6.3", "openVaim-Setup.exe"), "1.6.2", null), null);
    assert.equal(offer(release("v1.6.2"), "1.6.2", null), null);
    assert.equal(offer(release("v1.6.3"), "1.6.2", "v1.6.3"), null);
    assert.equal(offer(release("v1.6.3", "openVaim-linux-x86_64.AppImage", { draft: true }), "1.6.2", null), null);
    assert.equal(offer(release("v1.6.3", "openVaim-linux-x86_64.AppImage", { prerelease: true }), "1.6.2", null), null);
  });
});

test("Linux Wine engine translates paths and detects system Wine", () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "openvaim-linux-engine-"));
  const bin = path.join(root, "bin");
  fs.mkdirSync(bin, { recursive: true });
  fs.writeFileSync(path.join(bin, "wine"), "#!/bin/sh\necho 'wine-11.23'\n", { mode: 0o755 });
  const oldEnv = { ...process.env };
  process.env.OPENVAIM_ENGINE_DIR = root;
  process.env.PATH = bin + path.delimiter + (oldEnv.PATH || "");
  try {
    loadWithPlatform("linux", { electron: { app: { isPackaged: false } } }, () => {
      const e = require(path.join(APP, "wine-engine.js"));
      assert.equal(e.MAC, false);
      assert.equal(e.LINUX, true);
      assert.equal(e.ROOT, root);
      assert.equal(e.PREFIX, path.join(root, "wineprefix"));
      assert.equal(e.WINE, "wine");
      assert.equal(e.wineVersion(), "wine-11.23");
      assert.equal(e.wineInstalled(), true);
      assert.equal(e.available(), false); // no node.exe or engine exe yet

      assert.equal(e.toWin("/tmp/aim/a.png"), "Z:\\tmp\\aim\\a.png");
      assert.equal(e.toHost("Z:\\tmp\\aim\\a.png"), "/tmp/aim/a.png");
      assert.equal(e.toHost("C:\\users\\me\\run.json"), path.join(e.PREFIX, "dosdevices", "c:", "users/me/run.json"));
      assert.equal(e.toHost("not a path"), "not a path");
      const settings = { "al-display-settings-v1": '{"minimapSize":190}' };
      assert.deepEqual(e.retinaSettings(settings, { scaleFactor: 2 }), settings);

      fs.writeFileSync(e.NODE_EXE, "node");
      fs.mkdirSync(path.dirname(e.EXE), { recursive: true });
      fs.writeFileSync(e.EXE, "exe");
      assert.equal(e.available(), true);
    });
  } finally {
    process.env = oldEnv;
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test("Linux setup explains a missing system Wine and drops changed files", async () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "openvaim-linux-setup-"));
  const oldEnv = { ...process.env };
  const oldPlatform = process.platform;
  Object.defineProperty(process, "platform", { value: "linux", configurable: true });
  process.env.OPENVAIM_ENGINE_DIR = root;
  process.env.PATH = path.join(root, "empty-bin"); // no wine on PATH
  try {
    const { explain, dropChanged, setup } = loadLinuxSetup(root);
    assert.match(explain({ kind: "wine" }).body, /Wine/);
    await assert.rejects(
      () => setup({ signal: new AbortController().signal, onProgress() {} }),
      (err) => err.kind === "wine"
    );
    const list = (a, b) => JSON.stringify({ files: [{ path: "a/same.bin", sha256: a }, { path: "a/new.bin", sha256: b }] });
    fs.mkdirSync(path.join(root, "res/a"), { recursive: true });
    for (const f of ["same", "new"]) fs.writeFileSync(path.join(root, `res/a/${f}.bin`), "1234");
    fs.writeFileSync(path.join(root, "manifest-1.0.0.json"), list("x", "y"));
    dropChanged(root, path.join(root, "res"), list("x", "z"));
    assert.deepEqual(fs.readdirSync(path.join(root, "res/a")), ["same.bin"]);
  } finally {
    Object.defineProperty(process, "platform", { value: oldPlatform, configurable: true });
    process.env = oldEnv;
    fs.rmSync(root, { recursive: true, force: true });
    for (const key of Object.keys(require.cache)) if (key.startsWith(APP)) delete require.cache[key];
  }
});

function loadLinuxSetup(root) {
  const load = Module._load;
  Module._load = function (name, parent, isMain) {
    if (String(parent?.filename).startsWith(APP)) {
      if (name === "electron") return { app: { isPackaged: false } };
      if (name === "./package.json") return { wineGame: { version: "1.6.2", manifest: "" } };
    }
    return load.call(this, name, parent, isMain);
  };
  try { return require(path.join(APP, "wine-setup.js")); }
  finally { Module._load = load; }
}

test("the Linux build config is code-only and targets AppImage and deb", () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "openvaim-linux-build-"));
  const old = process.env.OPENVAIM_MANIFEST;
  try {
    const version = require(path.join(APP, "package.json")).version;
    const manifest = path.join(root, "openVaim-manifest.json");
    fs.writeFileSync(manifest, JSON.stringify({ version, files: [{ path: "app.asar" }] }));
    process.env.OPENVAIM_MANIFEST = manifest;
    const cfg = require(path.join(APP, "build/linux.cjs"));
    assert.equal(cfg.extraMetadata.main, "wine-main.cjs");
    assert.equal(cfg.extraMetadata.wineGame.version, version);
    assert.match(cfg.extraMetadata.wineGame.manifest, /^[a-f0-9]{64}$/);
    assert.equal(cfg.extraResources, undefined);
    assert.deepEqual(cfg.linux.target.map(t => t.target), ["AppImage", "deb"]);
    assert.equal(cfg.extraMetadata.homepage, "https://github.com/unkwsr/open-aim");
    assert.equal(cfg.appImage.artifactName, "openVaim-linux-x86_64.AppImage");
    assert.equal(cfg.deb.artifactName, "openVaim-linux-x86_64.deb");
  } finally {
    if (old === undefined) delete process.env.OPENVAIM_MANIFEST; else process.env.OPENVAIM_MANIFEST = old;
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test("main, preload and native-round route Linux through the Wine modules", () => {
  assert.match(read("main.js"), /process\.platform !== "darwin" && process\.platform !== "linux".*wine-setup/);
  assert.match(read("main.js"), /process\.platform === "darwin" \|\| process\.platform === "linux" \? "\.\/wine-update"/);
  assert.match(read("preload.js"), /process\.platform === "darwin" \|\| process\.platform === "linux" \? undefined/);
  assert.match(read("native-round.js"), /process\.platform === "darwin" \|\| process\.platform === "linux" \? require\("\.\/wine-engine"\)/);
  for (const shim of ["mac-engine.js", "mac-setup.js", "mac-update.js", "mac-bridge.cjs", "mac-main.cjs"])
    assert.match(read(shim), /wine-/);
});

// The Mac app's update checks (app/mac-update.js, app/mac-setup.js). No network or Mac needed.
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const Module = require("node:module");

// The Mac shims delegate to wine-*.js, which reads process.platform at load time.
function loadMac(name) {
  const original = process.platform;
  Object.defineProperty(process, "platform", { value: "darwin", configurable: true });
  try { return require(path.join(__dirname, "../app", name)); }
  finally { Object.defineProperty(process, "platform", { value: original, configurable: true }); }
}
const { offer, newer } = loadMac("mac-update.js");

test("the Mac app offers only a newer published release that has a Mac app", () => {
  const release = (tag, extra = {}) => ({ tag_name: tag, assets: [{ name: "openVaim-mac.zip", state: "uploaded" }], ...extra });
  assert.equal(newer("v1.10.0", "1.9.9"), true);
  assert.equal(newer("v1.6.2", "1.6.2"), false);
  assert.equal(offer(release("v1.6.3"), "1.6.2", null), "v1.6.3");
  assert.equal(offer(release("v1.6.1"), "1.6.2", null), null);
  assert.equal(offer(release("v1.6.3"), "1.6.2", "v1.6.3"), null);
  assert.equal(offer(release("v1.6.3", { assets: [] }), "1.6.2", null), null);
  assert.equal(offer(release("v1.6.3", { draft: true }), "1.6.2", null), null);
  assert.equal(offer({ message: "rate limited" }, "1.6.2", null), null);
});

test("an update fetches changed files again, also when their size is the same", (t) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "openvaim-mac-"));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  const load = Module._load;
  Module._load = function (name, ...rest) {
    if (name === "./wine-engine") return { ROOT: root, RESOURCES: path.join(root, "res") };
    if (name === "./package.json" && String(rest[0]?.filename).endsWith("wine-setup.js")) return { wineGame: { version: "2.0.0", manifest: "" } };
    return load.call(this, name, ...rest);
  };
  t.after(() => { Module._load = load; });
  const { dropChanged } = loadMac("mac-setup.js");
  // app.asar: left by a Windows install, and a folder to Electron's fs, which cannot remove it.
  const list = (a, b) => JSON.stringify({ files: [{ path: "a/same.bin", sha256: a }, { path: "a/new.bin", sha256: b }, { path: "app.asar", sha256: b }] });
  fs.mkdirSync(path.join(root, "res/a"), { recursive: true });
  for (const f of ["same", "new"]) fs.writeFileSync(path.join(root, `res/a/${f}.bin`), "1234");
  fs.mkdirSync(path.join(root, "res/app.asar"));
  fs.writeFileSync(path.join(root, "manifest-1.0.0.json"), list("x", "y"));
  dropChanged(root, path.join(root, "res"), list("x", "z"));
  assert.deepEqual(fs.readdirSync(path.join(root, "res/a")), ["same.bin"]);
  assert.equal(fs.existsSync(path.join(root, "manifest-1.0.0.json")), false);
});

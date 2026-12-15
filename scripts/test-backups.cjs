const { test } = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const vm = require("node:vm");

function openBackups(appData, userData, selectedFolder) {
  const module = { exports: {} };
  const electron = {
    app: { getPath: key => key === "userData" ? userData : appData },
    dialog: { showOpenDialog: async () => ({ filePaths: [selectedFolder] }) },
    shell: { showItemInFolder() {} },
  };
  const source = fs.readFileSync(path.join(__dirname, "../app/backups.js"), "utf8");
  vm.runInNewContext(source, {
    module, require: name => name === "electron" ? electron : require(name),
    console, process: { platform: process.platform }, setTimeout() {},
  });
  const handlers = new Map();
  module.exports.register({ handle: (name, fn) => handlers.set(name, fn) }, () => null);
  return { onStartup: module.exports.onStartup, handlers };
}

test("export and import restore shell settings and Creator recordings and presets into a clean profile", async t => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "openvaim-backup-test-"));
  t.after(() => fs.rmSync(tmp, { recursive: true, force: true }));
  const profile = path.join(tmp, "source");
  const entries = {
    "Local Storage/leveldb/example": "browser profile",
    "studio-drills/drill.json": "created drill",
    "studio-runs/run.json": "Copycat recording",
    "studio-bots/bot.json": "saved bot",
    "shell-settings.json": '{"vsync":false}',
  };
  for (const [rel, data] of Object.entries(entries)) {
    const file = path.join(profile, rel);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, data);
  }
  const source = openBackups(tmp, profile, tmp);
  source.onStartup();
  const [backup] = source.handlers.get("aim:backups:list")();
  const exported = await source.handlers.get("aim:backups:export")(null, backup.id);

  const destData = path.join(tmp, "destination");
  const destProfile = path.join(destData, "profile");
  fs.mkdirSync(destProfile, { recursive: true });
  const destination = openBackups(destData, destProfile, exported);
  await destination.handlers.get("aim:backups:import")();
  destination.onStartup();
  for (const [rel, data] of Object.entries(entries)) {
    assert.equal(fs.readFileSync(path.join(destProfile, rel), "utf8"), data, rel);
  }
});

test("restoring an older backup preserves settings that the backup never included", async t => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "openvaim-legacy-backup-"));
  t.after(() => fs.rmSync(tmp, { recursive: true, force: true }));
  const profile = path.join(tmp, "profile");
  const legacy = path.join(tmp, "legacy");
  fs.mkdirSync(path.join(legacy, "Local Storage"), { recursive: true });
  fs.writeFileSync(path.join(legacy, "Local Storage/example"), "old");
  fs.mkdirSync(profile);
  fs.writeFileSync(path.join(profile, "shell-settings.json"), '{"vsync":true}');
  const backup = openBackups(tmp, profile, legacy);
  await backup.handlers.get("aim:backups:import")();
  backup.onStartup();
  assert.equal(fs.readFileSync(path.join(profile, "Local Storage/example"), "utf8"), "old");
  assert.equal(fs.readFileSync(path.join(profile, "shell-settings.json"), "utf8"), '{"vsync":true}');
});

const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const source = fs.readFileSync(require.resolve("../app/movement-hud.js"), "utf8");

function load(raw) {
  const window = { addEventListener() {} };
  const document = { documentElement: { dataset: {} }, querySelector: () => null, addEventListener() {} };
  const localStorage = { getItem: key => key === "es-color-grade" ? "warm" : raw };
  vm.runInNewContext(source, { window, document, localStorage, setInterval() {} });
  assert.equal(document.documentElement.dataset.esColorGrade, "warm");
  return () => window.__aimTrainingSettings();
}

test("corrupt storage restores the built-ins without losing color grading", () => {
  const read = load("{");
  const state = read();
  assert.deepEqual(Array.from(state.profiles, p => p.id), ["minimal", "aim", "movement", "full"]);
  assert.equal(state.active, "full");
  assert.equal(state.auto, true);
  assert.equal(state.locked, false);
  assert.equal(state.dedicated, false);
  assert.equal(state.tolerance, 3);
  assert.deepEqual(Array.from(state.profiles, p => [...p.blocks]), [
    ["keyboard", "mouse"],
    ["keyboard", "mouse", "actions", "accuracy", "counterstrafe", "fps"],
    ["keyboard", "mouse", "actions", "speed", "accuracy", "bhop", "counterstrafe"],
    ["keyboard", "mouse", "actions", "speed", "accuracy", "bhop", "counterstrafe", "history", "fps"]
  ]);
  state.profiles[3].blocks.pop();
  assert.equal(read().profiles[3].blocks.length, 9);
});

test("keeps an empty layout and zero ticks, rejects invalid profile data", () => {
  const state = load(JSON.stringify({ active: "missing", enabled: false, tolerance: 0,
    profiles: [null, { id: "full", blocks: [], position: "invalid" },
      { id: "custom-1", name: "One", blocks: ["fps", "fps", "bogus"], scale: -1 },
      { id: "custom-1", name: "Two" }] }))();
  assert.equal(state.active, "full");
  assert.equal(state.enabled, false);
  assert.equal(state.tolerance, 0);
  assert.equal(state.profiles.length, 5);
  assert.deepEqual([...state.profiles[3].blocks], []);
  assert.equal(state.profiles[3].position, "bottom-left");
  assert.deepEqual([...state.profiles[4].blocks], ["fps"]);
  assert.ok(state.profiles[4].scale > 0);
});

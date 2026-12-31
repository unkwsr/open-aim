const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const APP = path.join(__dirname, "..", "app");
const varied = require(path.join(APP, "varied-bots.js"));

const scene = (...replays) => ({ rules: {}, actors: replays.map((r) => ({ behaviors: [{ kind: "replay", ...r }] })) });

test("varied is the default for bots that fight", () => {
  for (const doc of [scene({ live: 2, fight: 2 }), scene({ live: 2, hv: 2 }), scene({ live: 3 })]) {
    assert.equal(varied.apply(doc, {}), true);
    assert.equal(doc.rules.variedBots, true);
  }
});

test("classic clears the rule, even one the drill carried", () => {
  const doc = scene({ live: 3 });
  doc.rules.variedBots = true;
  assert.equal(varied.apply(doc, { [varied.KEY]: "classic" }), false);
  assert.equal("variedBots" in doc.rules, false);
});

test("mirror, reflex rush and plain target drills are left alone", () => {
  for (const doc of [scene({ live: 1 }), scene({ live: 2, fight: 3 }), scene({}), { rules: {}, actors: [] }, {}, null]) {
    assert.equal(varied.apply(doc, {}), false);
  }
});

test("the page and the main process use the same setting key", () => {
  const page = fs.readFileSync(path.join(APP, "varied-bots-setting.js"), "utf8");
  assert.ok(page.includes(`"${varied.KEY}"`));
});

test("a varied round is refused before any score is posted", () => {
  const main = fs.readFileSync(path.join(APP, "main.js"), "utf8");
  const handler = main.slice(main.indexOf('ipcMain.handle("aim:workshop:submitScore"'));
  const gate = handler.indexOf("playedVaried(code)");
  assert.ok(gate > 0 && gate < handler.indexOf('method: "POST"'));
});

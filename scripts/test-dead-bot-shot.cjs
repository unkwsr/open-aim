const { test } = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const os = require("node:os");
const { spawnSync } = require("node:child_process");
const { transform, EDITS } = require("../tools/patch-dead-bot-shot.cjs");

const DIRS = ["app/site/next/js", "app/site/_assets/r20261021-1/next/js"];
const read = (dir, name) => fs.readFileSync(path.join(__dirname, "..", dir, name), "utf8");

function unpatched(name, s) {
  for (const [a, b] of EDITS[name]) {
    assert.equal(s.split(b).length - 1, 1, `${name}: patched text missing: ${b}`);
    s = s.replace(b, () => a);
  }
  return s;
}

for (const name of Object.keys(EDITS)) {
  test(`${name}: both copies carry dead-bot-shot-v1 and re-running is a no-op`, () => {
    const s = read(DIRS[0], name);
    assert.equal(read(DIRS[1], name), s);
    assert.equal(transform(name, s), s);
    assert.equal(transform(name, unpatched(name, s)), s);
  });

  test(`${name}: patched bundle parses cleanly as an ES module`, (t) => {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "aim-dead-bot-shot-"));
    t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
    const file = path.join(dir, name.replace(/\.js$/, ".mjs"));
    fs.writeFileSync(file, read(DIRS[0], name));
    const run = spawnSync(process.execPath, ["--check", file], { encoding: "utf8" });
    assert.equal(run.status, 0, run.stderr);
  });
}

test("dead bot scheduled pendingShotTick is always cancelled regardless of shotTiming", () => {
  const s = read(DIRS[0], "CnrSARj_.js");
  assert.ok(!s.includes("if(G.pendingShotTick=-1,I&&!G.alive)"));
  assert.ok(s.includes("if(G.pendingShotTick=-1,/* dead-bot-shot-v1 */!G.alive){delete G.pendingShotHits;continue}"));
  assert.ok(s.includes('I=/* dead-bot-shot-v1 */g.shotTiming!=="end"'));
});

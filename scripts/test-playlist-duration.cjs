const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");

test("playlist duration accounts for per-round overrides and repetitions", () => {
  const window = { addEventListener() {} };
  const items = [{ code: "a", rounds: 4, secs: 30 }, { code: "b", rounds: 2, secs: 90 }];
  const localStorage = { getItem: key => key === "es-playlists-v1"
    ? JSON.stringify([{ name: "Warmup", id: "warm", items }]) : null };
  vm.runInNewContext(fs.readFileSync(require.resolve("../app/playlist.js"), "utf8"), {
    window, localStorage, sessionStorage: localStorage, document: { addEventListener() {} },
    setInterval() {}, setTimeout() {}, addEventListener() {},
  });
  const duration = () => window.__aimPlaylist.lobby.rows()[0].sub[1];
  assert.equal(duration(), "5 min");
  items[0].secs = 0;
  assert.equal(duration(), "8 min");
});

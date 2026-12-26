const test = require("node:test"), assert = require("node:assert");
const cat = require("../app/drill-catalog.js"), core = require("../app/playlist-core.js");
const stock = [
  { shareCode: "aaaa000000000001", name: "Easy-Abyss — A Main, pre-aim", type: "aim", mapId: "infinity", sceneKey: "x" },
  { shareCode: "aaaa000000000002", name: "Grid shooting", type: "ball", sceneKey: "y" },
  { shareCode: "aaaa000000000003", name: "AI · Slow first shot", type: "aim", mapId: "infinity", sceneKey: "studio-1" },
  { shareCode: "aaaa000000000004", name: "My drill", type: "aim", mapId: "ascent", sceneKey: "studio-2" },
];
const community = [{ code: "bbbb000000000001", title: "Peek it", mapId: "duality", type: "hold", authorName: "Someone" }];
const list = cat.merge({ stock, community, skills: { aaaa000000000002: "Flicking" } }), by = Object.fromEntries(list.map((d) => [d.code, d]));

test("catalog: one list over every source", () => {
  assert.deepEqual(list.map((d) => d.source), ["training", "target", "ai", "yours", "community"]);
  assert.equal(by.aaaa000000000002.type, "Flicking");
  assert.equal(by.aaaa000000000001.mapId, "infinity");
  assert.equal(by.aaaa000000000001.map, "Abyss");
  assert.equal(by.bbbb000000000001.installed, false);
  assert.ok(cat.covers("infinity").length > 1);
});

const info = (code) => by[code] && { ...by[code], codes: [code] };
const mixed = [["aaaa000000000001", 2], ["aaaa000000000002", 1], ["bbbb000000000001", 1], ["dead000000000000", 1]].map(([code, rounds]) => ({ code, rounds }));

test("a mixed playlist runs in order; a drill nobody knows is skipped", async () => {
  const queue = core.queue(mixed, info);
  assert.equal(queue[3].need, "gone");
  let got = 0;
  const bad = await core.prepare(queue, [{ needs: (x) => !x.installed, run: async () => { got++; } }]);
  assert.equal(got, 1);
  assert.deepEqual(bad.map((x) => x.code), ["dead000000000000"]);
  const live = core.begin({ pid: "p", name: "Warm-up", opts: {}, queue }), played = [];
  for (let guard = 0; guard < 20 && live.i < queue.length; guard++) {
    live.r++; played.push(queue[live.i].code); live.results[live.i].scores.push(100);
    const next = core.after(live);
    if (next === "again") continue;
    if (!core.advance(live)) break;
  }
  assert.deepEqual(played, ["aaaa000000000001", "aaaa000000000001", "aaaa000000000002", "bbbb000000000001"]);
  assert.equal(core.summary(live, "r").total, 400);
});

test("a failed download is skipped and cancelling stops", async () => {
  const q = core.queue(mixed.slice(0, 3), info);
  const bad = await core.prepare(q, [{ needs: (x) => !x.installed, run: async () => { throw new Error("offline"); } }]);
  assert.deepEqual([bad.length, bad[0].why], [1, "offline"]);
  assert.equal(await core.prepare(core.queue(mixed, info), [{ needs: () => true, run: async () => {} }], () => {}, () => true), null);
});

test("old share codes still open", () => {
  const code = core.enc({ name: "Aim", items: mixed.slice(0, 2) });
  assert.deepEqual(core.dec(code), { name: "Aim", items: mixed.slice(0, 2) });
  assert.equal(core.dec("PL1.nope"), null);
});

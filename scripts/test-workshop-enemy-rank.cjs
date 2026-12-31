const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const enemyRank = require("../app/enemy-rank.js");

function makeCommunityScene(code, reaction, heads = true, shape = "humanoid") {
  const doc = {
    meta: { id: code },
    environment: { map: "ascent" },
    actors: [
      {
        id: "bot-1",
        body: { shape, weapon: "vandal" },
        behaviors: shape === "humanoid"
          ? [{ kind: "shooter", difficulty: heads ? "hard" : "easy", reaction, aimErrorDeg: 1.1 }]
          : [],
      },
    ],
    spawners: [{ id: "s1", actorTemplateId: "bot-1", position: { x: 10, y: 0, z: 10 } }],
    rules: { duration: 60, scoring: "clicking", weapon: "vandal" },
  };
  return {
    shareCode: code,
    name: "Community Radiant Peek Drill",
    sceneHash: "pw-" + code,
    doc: JSON.stringify(doc),
  };
}

test("Community Workshop scenes with humanoid bots expose default rank and accept easier overrides", () => {
  const radiantDrill = makeCommunityScene("abcdef0123456789", [0.17, 0.23], true, "humanoid");
  const baseInfo = enemyRank.info(radiantDrill, undefined);
  assert.equal(baseInfo.eligible, true);
  assert.equal(baseInfo.made, "radiant");
  assert.equal(baseInfo.rank, "radiant");

  // Lower difficulty to Silver so insta-one-tapping bots become manageable.
  const silverInfo = enemyRank.info(radiantDrill, "silver");
  assert.equal(silverInfo.rank, "silver");
  assert.equal(silverInfo.made, "radiant");

  const adjusted = enemyRank.sceneWithRank(radiantDrill, "silver");
  assert.equal(adjusted.sceneHash, "pw-abcdef0123456789-rsilver");
  const doc = JSON.parse(adjusted.doc);
  const shooter = doc.actors[0].behaviors.find((b) => b.kind === "shooter");
  assert.equal(shooter.difficulty, "easy");
  assert.deepEqual(shooter.reaction, [0.6, 0.75]);
  assert.equal(shooter.aimErrorDeg, 5.5);

  // Turning shooting completely off removes the shooter behavior.
  const noShoot = enemyRank.sceneWithRank(radiantDrill, "off");
  const offDoc = JSON.parse(noShoot.doc);
  assert.equal(offDoc.actors[0].behaviors.find((b) => b.kind === "shooter"), undefined);
});

test("Community Workshop scenes without humanoid bots are not eligible for bot difficulty", () => {
  const spheres = makeCommunityScene("1122334455667788", [0.2, 0.3], false, "sphere");
  const info = enemyRank.info(spheres, undefined);
  assert.equal(info.eligible, false);
});

test("main.js and community-workshop.js wire online workshop rank lookup and drawer dropdown cleanly", () => {
  const mainSrc = fs.readFileSync(path.join(__dirname, "../app/main.js"), "utf8");
  assert.match(mainSrc, /resolveRankScene\s*=\s*async/);
  assert.match(mainSrc, /url\.searchParams\.get\("online"\)\s*===\s*"1"\s*&&\s*codeList\.length\s*===\s*1/);
  assert.match(mainSrc, /communitySceneCache\.set\(c,\s*fetched\)/);

  const cwSrc = fs.readFileSync(path.join(__dirname, "../app/community-workshop.js"), "utf8");
  assert.doesNotThrow(() => new vm.Script(cwSrc, { filename: "community-workshop.js" }));
  assert.match(cwSrc, /syncWorkshopRank\(drawer,\s*code\)/);
  assert.match(cwSrc, /\/api\/local\/enemy-rank\?codes=.*&online=1/);
  assert.match(cwSrc, /es-pw-rank-select/);
  assert.match(cwSrc, /Custom · unranked/);
});

const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");

const botSpots = require("../app/bot-spots.js");
const drillPlan = require("../app/drill-plan.js");

function makeHumanoid(id, extraBehaviors = []) {
  return {
    id,
    name: "Bot " + id,
    body: { shape: "humanoid", headSize: 1, weapon: "vandal" },
    behaviors: [{ kind: "shooter", difficulty: "hard", reaction: [0.2, 0.3], aimErrorDeg: 1.5 }, ...extraBehaviors],
  };
}

function makeScene(code, map, spots, opts = {}) {
  const actors = opts.actors || [makeHumanoid("actor-1")];
  const spawners = spots.map(([x, y, z], i) => ({
    id: `spawner-${i + 1}`,
    kind: "fixed",
    actorTemplateId: actors[i % actors.length].id,
    position: { x, y, z },
    size: { x: 0, y: 0, z: 0 },
    maxAlive: 1,
    spawnDelay: [0.2, 0.5],
    faceTarget: true,
  }));
  const doc = {
    meta: { id: code, seed: 1234 },
    environment: { map },
    playerSpawn: { position: opts.player || { x: 0, y: 0, z: 0 }, yaw: 0 },
    actors,
    spawners,
    ...(opts.dispatchers ? { dispatchers: opts.dispatchers } : {}),
    rules: { duration: 60, scoring: "clicking", weapon: "vandal", ...(opts.rules || {}) },
  };
  return {
    shareCode: code,
    name: opts.name || "Ascent - A Main, pre-aim",
    sceneHash: "hash-" + code,
    doc: opts.asObject ? doc : JSON.stringify(doc),
  };
}

test("Fixed mode leaves scene unchanged and Random expands pool with nearby spots from other drills", () => {
  const drillA = makeScene("aaaa1111bbbb2222", "ascent", [
    [10, 0, 10],
    [15, 0, 10],
    [20, 0, 10],
  ], { player: { x: 0, y: 0, z: 10 } });

  const drillB = makeScene("cccc3333dddd4444", "ascent", [
    [12, 0, 14], // nearby (within 16m, > 4.5m from player, > 1.2m from own)
    [18, 0, 15], // nearby
    [10.4, 0, 10.3], // overlaps drillA spot -> must be skipped
    [1.0, 0, 10.0], // too close to drillA playerSpawn -> must be skipped
    [60, 0, 60], // too far (> 16m) -> must be skipped
  ], { name: "Ascent - A Site, pre-aim" });

  const catalog = botSpots.buildCatalog([
    { code: drillA.shareCode, scene: drillA },
    { code: drillB.shareCode, scene: drillB },
  ]);

  const fixedInfo = botSpots.info(drillA, "fixed", catalog, "aim", drillA.shareCode);
  assert.equal(fixedInfo.eligible, true);
  assert.equal(fixedInfo.mode, "fixed");
  assert.equal(fixedInfo.ownSpots, 3);
  assert.equal(fixedInfo.extraSpots, 2);
  assert.equal(fixedInfo.poolSpots, 5);

  // Fixed returns exact same reference.
  assert.equal(botSpots.apply(drillA, "fixed", catalog, "aim", drillA.shareCode), drillA);

  // Random adds the 2 valid nearby spots and draws the original bot count (3) from all 5.
  const randomized = botSpots.apply(drillA, "random", catalog, "aim", drillA.shareCode);
  assert.notEqual(randomized, drillA);
  assert.equal(randomized.sceneHash, drillA.sceneHash, "records keep the same sceneHash");

  const doc = JSON.parse(randomized.doc);
  assert.equal(doc.spawners.length, 5);
  assert.ok(doc.rules.spawnerPick);
  assert.equal(doc.rules.spawnerPick.count, 3);
  assert.equal(doc.rules.spawnerPick.pool.length, 5);
  assert.equal(new Set(doc.rules.spawnerPick.pool).size, 5);

  // drill-plan.js reflects the expanded pool while keeping active bot count at 3.
  const plan = drillPlan.plan(randomized);
  assert.equal(plan.count, 3);
  assert.equal(plan.spots, 5);
});

test("Existing spawnerPick count is preserved while extending its pool", () => {
  const drillA = makeScene("aaaa1111bbbb2223", "ascent", [
    [10, 0, 10],
    [15, 0, 10],
    [20, 0, 10],
    [25, 0, 10],
  ], {
    player: { x: 0, y: 0, z: 10 },
    rules: { spawnerPick: { pool: ["spawner-1", "spawner-2", "spawner-3"], count: 2 } },
  });
  const drillB = makeScene("cccc3333dddd4445", "ascent", [[13, 0, 15], [17, 0, 16]]);
  const catalog = botSpots.buildCatalog([
    { code: drillA.shareCode, scene: drillA },
    { code: drillB.shareCode, scene: drillB },
  ]);

  const out = botSpots.apply(drillA, "random", catalog, "aim", drillA.shareCode);
  const doc = JSON.parse(out.doc);
  assert.equal(doc.rules.spawnerPick.count, 2);
  assert.equal(doc.rules.spawnerPick.pool.length, 5); // 3 original pool + 2 added
  assert.ok(!doc.rules.spawnerPick.pool.includes("spawner-4"), "fixed non-pool spawner stays fixed");
});

test("Hold-site, flash, arena, tracking, and duel drills are excluded", () => {
  const donor = makeScene("donor00000000001", "ascent", [[12, 0, 14], [18, 0, 14]]);
  const rangeDonor = makeScene("donor00000000002", "range", [[12, 0, 14], [18, 0, 14]]);
  const catalog = botSpots.buildCatalog([
    { code: donor.shareCode, scene: donor },
    { code: rangeDonor.shareCode, scene: rangeDonor },
  ]);

  const holdByType = makeScene("hold000000000001", "ascent", [[10, 0, 10], [15, 0, 10]], { name: "Ascent A Site Hold" });
  assert.equal(botSpots.info(holdByType, "fixed", catalog, "hold", holdByType.shareCode).eligible, false);
  assert.equal(botSpots.info(holdByType, "fixed", catalog, "aim", holdByType.shareCode).eligible, false);

  const flashByType = makeScene("flsh000000000001", "ascent", [[10, 0, 10], [15, 0, 10]], { name: "Ascent Anti-Flash" });
  assert.equal(botSpots.info(flashByType, "fixed", catalog, "flash", flashByType.shareCode).eligible, false);
  assert.equal(botSpots.info(flashByType, "fixed", catalog, "aim", flashByType.shareCode).eligible, false);

  const arena = makeScene("aren000000000001", "aimrush1", [[10, 0, 10], [15, 0, 10]], { name: "Aim Rush" });
  assert.equal(botSpots.info(arena, "fixed", catalog, "aim", arena.shareCode).eligible, false);

  const tracking = makeScene("trck000000000001", "ascent", [[10, 0, 10], [15, 0, 10]], { rules: { trackNoFire: true } });
  assert.equal(botSpots.info(tracking, "fixed", catalog, "aim", tracking.shareCode).eligible, false);

  const iso = makeScene("isod000000000001", "ascent", [[10, 0, 10], [15, 0, 10]], { rules: { isoDuel: true } });
  assert.equal(botSpots.info(iso, "fixed", catalog, "aim", iso.shareCode).eligible, false);

  const dispatched = makeScene("disp000000000001", "ascent", [[10, 0, 10], [15, 0, 10]], { dispatchers: [{ id: "d1", maxAlive: 2, routes: [] }] });
  assert.equal(botSpots.info(dispatched, "fixed", catalog, "aim", dispatched.shareCode).eligible, false);
});

test("Real repository scenarios: eligible pre-aim drills expand cleanly without corrupting scene docs", () => {
  const dir = path.join(__dirname, "../scenarios");
  const loaded = fs.readdirSync(dir).filter((f) => f.endsWith(".json")).map((f) => {
    const j = JSON.parse(fs.readFileSync(path.join(dir, f), "utf8"));
    return { file: f, code: j.item.shareCode, type: j.item.type, scene: j.scene };
  });
  const catalog = botSpots.buildCatalog(loaded);

  let eligible = 0;
  let excludedHoldOrFlash = 0;
  for (const entry of loaded) {
    const info = botSpots.info(entry.scene, "fixed", catalog, entry.type, entry.code);
    if (entry.type === "hold" || entry.type === "flash") {
      assert.equal(info.eligible, false, `${entry.file} (${entry.type}) must not be eligible`);
      excludedHoldOrFlash++;
      continue;
    }
    if (!info.eligible) continue;
    eligible++;
    const randomized = botSpots.apply(entry.scene, "random", catalog, entry.type, entry.code);
    assert.equal(randomized.sceneHash, entry.scene.sceneHash);
    const origDoc = typeof entry.scene.doc === "string" ? JSON.parse(entry.scene.doc) : entry.scene.doc;
    const randDoc = typeof randomized.doc === "string" ? JSON.parse(randomized.doc) : randomized.doc;
    assert.ok(randDoc.spawners.length > origDoc.spawners.length, `${entry.file} should add spots`);
    assert.ok(randDoc.rules.spawnerPick.pool.length > randDoc.rules.spawnerPick.count, `${entry.file} pool > count`);
    const ids = randDoc.spawners.map((s) => s.id);
    assert.equal(new Set(ids).size, ids.length, `${entry.file} spawner IDs must stay unique`);
  }
  assert.ok(eligible >= 70, `expected >= 70 eligible pre-aim drills, got ${eligible}`);
  assert.ok(excludedHoldOrFlash >= 20, `expected >= 20 excluded hold/flash drills, got ${excludedHoldOrFlash}`);
});

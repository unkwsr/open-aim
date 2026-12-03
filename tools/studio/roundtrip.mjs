// Creator import/export stability check against the shipped scenarios.
//
//   node tools/studio/roundtrip.mjs [--scenarios <dir>] [--aimval-drills <exe>] [--keep]
//
// Imports every creator-*.json scenario, exports it, and imports and exports it
// four more times. The scene structure (spawners, dispatchers, routes, actors)
// must match the shipped scene on every pass, and every Creator drill field must
// match the FIRST import, not just the second one: a first export that moves a
// peek route, a copycat track or a note is drift too. Generated item ids and the
// fields that point at them (tradeOf, wave bot refs) are the only exceptions:
// they are new on every import by design. Exit 77 when the upstream scenarios
// are missing (ctest skip). Needs build/dev/apps/tests/aimval_drills.exe by
// default.
import { spawnSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const args = process.argv.slice(2);
const value = (flag, fallback = null) => {
  const i = args.indexOf(flag);
  return i >= 0 && args[i + 1] ? args[i + 1] : fallback;
};
const root = path.resolve(
  path.dirname(new URL(import.meta.url).pathname.replace(/^\/([A-Za-z]:)/, "$1")),
  "../..",
);
const scenarios = value("--scenarios", path.join(root, ".upstream/open-aim/scenarios"));
const exe = value(
  "--aimval-drills",
  path.join(root, "build/dev/apps/tests/aimval_drills.exe"),
);
const keep = args.includes("--keep");
if (!fs.existsSync(scenarios)) {
  console.error(`skip: ${scenarios} is missing`);
  process.exit(77);
}
if (!fs.existsSync(exe)) {
  console.error(`missing ${exe}; build the aimval_drills target first`);
  process.exit(2);
}
const work = fs.mkdtempSync(path.join(os.tmpdir(), "aimval-roundtrip-"));

const run = (cliArgs) => {
  const result = spawnSync(exe, cliArgs, { encoding: "utf8" });
  if (result.status !== 0) {
    throw new Error((result.stderr || result.stdout || "").trim() || "aimval_drills failed");
  }
};

const readJson = (file) => JSON.parse(fs.readFileSync(file, "utf8").replace(/^\uFEFF/, ""));

const structure = (file) => {
  const scene = readJson(file);
  const doc = scene.scene?.doc ?? scene.doc ?? scene;
  const count = (list) => (Array.isArray(list) ? list.length : list ? 1 : 0);
  let routes = 0;
  for (const dispatcher of doc.dispatchers ?? []) {
    routes += (dispatcher.routes ?? []).length;
  }
  return {
    spawners: count(doc.spawners),
    dispatchers: count(doc.dispatchers),
    routes,
    actors: count(doc.actors),
  };
};

// Flat path -> scalar view of a drill, so a failure names the field that moved.
const flatten = (value, at = "", into = {}) => {
  if (Array.isArray(value)) {
    value.forEach((item, i) => flatten(item, `${at}[${i}]`, into));
  } else if (value && typeof value === "object") {
    for (const [key, item] of Object.entries(value)) {
      flatten(item, at ? `${at}.${key}` : key, into);
    }
  } else {
    into[at] = value;
  }
  return into;
};

const generated = (key) =>
  key.endsWith(".id") || key.endsWith(".tradeOf") || key.endsWith(".bot");

const files = fs
  .readdirSync(scenarios)
  .filter((file) => file.startsWith("creator-") && file.endsWith(".json"))
  .sort();
if (!files.length) {
  console.error(`skip: no creator-*.json in ${scenarios}`);
  process.exit(77);
}

let failures = 0;
for (const file of files) {
  const name = file.slice(0, -5);
  try {
    let drill = path.join(work, `${name}-0.drill.json`);
    run(["--studio-import", path.join(scenarios, file), drill]);
    const original = structure(path.join(scenarios, file));
    const structures = [];
    // The first import is the baseline: the first export is already part of the
    // loop, so a field that only moves on that first trip must fail here.
    const drills = [flatten(readJson(drill))];
    for (let pass = 1; pass <= 4; pass += 1) {
      const exported = path.join(work, `${name}-${pass}.scenario.json`);
      run(["--studio-export", drill, exported]);
      structures.push(structure(exported));
      drill = path.join(work, `${name}-${pass}.drill.json`);
      run(["--studio-import", exported, drill]);
      drills.push(flatten(readJson(drill)));
    }
    const problems = [];
    structures.forEach((seen, index) => {
      if (JSON.stringify(seen) !== JSON.stringify(original)) {
        problems.push(`pass ${index + 1}: ${JSON.stringify(seen)} != ${JSON.stringify(original)}`);
      }
    });
    const drift = new Set();
    for (let pass = 1; pass < drills.length; pass += 1) {
      const keys = new Set([...Object.keys(drills[0]), ...Object.keys(drills[pass])]);
      for (const key of keys) {
        if (generated(key)) {
          continue;
        }
        if (JSON.stringify(drills[0][key]) !== JSON.stringify(drills[pass][key])) {
          drift.add(key);
        }
      }
    }
    if (drift.size) {
      problems.push(`${drift.size} fields change: ${[...drift].slice(0, 10).join(", ")}`);
    }
    if (problems.length) {
      failures += 1;
      console.error(`FAIL ${name}`);
      for (const problem of problems) {
        console.error(`  ${problem}`);
      }
    }
  } catch (error) {
    failures += 1;
    console.error(`FAIL ${name}: ${error.message.split("\n")[0]}`);
  }
}
if (!keep) {
  fs.rmSync(work, { recursive: true, force: true });
} else {
  console.log(`kept ${work}`);
}
if (failures) {
  console.error(`FAIL ${failures} of ${files.length} Creator scenarios change on import and export`);
  process.exit(1);
}
console.log(
  `PASS all ${files.length} Creator scenarios keep their scene and fields from the first import over four passes`,
);

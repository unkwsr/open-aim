// Creator gate check against upstream openVaim.
//
//   node tools/studio/verify-upstream.mjs --drill <creator-drill.json> --aimval <compiled-doc.json>
//   node tools/studio/verify-upstream.mjs --fixtures <fixture dir> [--aimval-drills <exe>] [--write]
//
// Compiles the same Creator drill with app/studio/drill.js at the locked upstream
// commit and compares it with the scene doc AimVal wrote. Upstream draws its round
// seed and its random spot and zone picks from Math.random; this script pins
// Math.random to the same seeded stream AimVal uses (std::mt19937_64, seed 1), so
// drills with zones, random spots and random peek modes compare exactly too. The
// first draw is the round seed, which it pins to 1 (AimVal uses the drill seed).
// --fixtures checks every drill against expected/<name>.json and, with
// --aimval-drills, against a fresh AimVal compile. --write refreshes the expected
// files from upstream. Needs the .upstream/open-aim clone; exits 77 when it is
// missing (ctest skip).
import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { pathToFileURL } from "node:url";

const args = process.argv.slice(2);
const value = (flag) => {
  const i = args.indexOf(flag);
  return i >= 0 ? args[i + 1] : null;
};
const flag = (name) => args.includes(name);
const drillPath = value("--drill");
const aimvalPath = value("--aimval");
const fixtures = value("--fixtures");
const aimvalDrills = value("--aimval-drills");
const write = flag("--write");
if (!fixtures && (!drillPath || !aimvalPath)) {
  console.error(
    "usage: node tools/studio/verify-upstream.mjs --drill <json> --aimval <json>\n" +
      "       node tools/studio/verify-upstream.mjs --fixtures <dir> [--aimval-drills <exe>] [--write]",
  );
  process.exit(2);
}
const root = path.resolve(
  path.dirname(new URL(import.meta.url).pathname.replace(/^\/([A-Za-z]:)/, "$1")),
  "../..",
);
const upstream = path.join(root, ".upstream/open-aim/app/studio/drill.js");
if (!fs.existsSync(upstream)) {
  console.error("skip: .upstream/open-aim is missing");
  process.exit(77);
}

// std::mt19937_64 with seed 1, the stream AimVal's Creator compile uses.
const MASK = (1n << 64n) - 1n;
class Mt19937_64 {
  constructor(seed) {
    this.state = new Array(312);
    this.state[0] = BigInt(seed) & MASK;
    for (let i = 1; i < 312; i += 1) {
      const previous = this.state[i - 1];
      this.state[i] =
        (6364136223846793005n * (previous ^ (previous >> 62n)) + BigInt(i)) & MASK;
    }
    this.index = 312;
  }
  twist() {
    for (let i = 0; i < 312; i += 1) {
      const x =
        (this.state[i] & 0xffffffff80000000n) |
        (this.state[(i + 1) % 312] & 0x7fffffffn);
      let shifted = x >> 1n;
      if (x & 1n) shifted ^= 0xb5026f5aa96619e9n;
      this.state[i] = this.state[(i + 156) % 312] ^ shifted;
    }
    this.index = 0;
  }
  next() {
    if (this.index >= 312) this.twist();
    let x = this.state[this.index];
    this.index += 1;
    x ^= (x >> 29n) & 0x5555555555555555n;
    x ^= (x << 17n) & 0x71d67fffeda60000n;
    x ^= (x << 37n) & 0xfff7eee000000000n;
    x ^= x >> 43n;
    return Number((x & MASK) >> 11n) / 9007199254740992;
  }
}

const D = await import(pathToFileURL(upstream).href);
const readJson = (file) => JSON.parse(fs.readFileSync(file, "utf8").replace(/^\uFEFF/, ""));
const upstreamCompile = (drill) => {
  const stream = new Mt19937_64(1);
  let first = true;
  const original = Math.random;
  Math.random = () => {
    if (first) {
      first = false;
      return 0; // the round seed
    }
    return stream.next();
  };
  try {
    return D.compile(JSON.parse(JSON.stringify(drill)), null).doc;
  } finally {
    Math.random = original;
  }
};

const diffsOf = (a, b) => {
  const diffs = [];
  const walk = (left, right, at) => {
    if (Array.isArray(left) || Array.isArray(right)) {
      if (!Array.isArray(left) || !Array.isArray(right) || left.length !== right.length) {
        diffs.push(
          `${at}: array shape ${JSON.stringify(left)?.slice(0, 80)} != ${JSON.stringify(right)?.slice(0, 80)}`,
        );
        return;
      }
      left.forEach((item, i) => walk(item, right[i], `${at}[${i}]`));
      return;
    }
    if (left && typeof left === "object" && right && typeof right === "object") {
      const keys = new Set([...Object.keys(left), ...Object.keys(right)]);
      for (const key of keys) walk(left[key], right[key], at ? `${at}.${key}` : key);
      return;
    }
    if (typeof left === "number" && typeof right === "number") {
      if (Math.abs(left - right) > 1e-9) diffs.push(`${at}: ${left} != ${right}`);
      return;
    }
    if (left !== right) diffs.push(`${at}: ${JSON.stringify(left)} != ${JSON.stringify(right)}`);
  };
  walk(a, b, "");
  return diffs;
};

const compare = (name, left, right, label) => {
  const diffs = diffsOf(left, right);
  if (!diffs.length) return true;
  console.error(`FAIL ${name} ${label}: ${diffs.length} differences`);
  for (const diff of diffs.slice(0, 40)) console.error(`  ${diff}`);
  return false;
};

const pinSeed = (doc) => {
  if (doc && doc.meta) doc.meta.seed = 1;
  return doc;
};

const aimvalCompile = (file) => {
  const result = spawnSync(aimvalDrills, ["--studio-compile", file], { encoding: "utf8" });
  if (result.status !== 0) {
    throw new Error(result.stderr.trim() || `aimval_drills exited ${result.status}`);
  }
  return pinSeed(JSON.parse(result.stdout));
};

if (fixtures) {
  const drillDir = path.join(fixtures, "drills");
  const expectedDir = path.join(fixtures, "expected");
  const names = fs
    .readdirSync(drillDir)
    .filter((file) => file.endsWith(".json"))
    .sort();
  let failures = 0;
  for (const file of names) {
    const name = file.slice(0, -5);
    const drill = readJson(path.join(drillDir, file));
    const upstreamDoc = pinSeed(upstreamCompile(drill));
    const expectedFile = path.join(expectedDir, file);
    if (write) {
      fs.mkdirSync(expectedDir, { recursive: true });
      fs.writeFileSync(expectedFile, JSON.stringify(upstreamDoc, null, 1) + "\n", "utf8");
    } else if (!fs.existsSync(expectedFile)) {
      console.error(`FAIL ${name}: expected/${file} is missing (run with --write)`);
      failures += 1;
      continue;
    } else if (!compare(name, upstreamDoc, readJson(expectedFile), "expected")) {
      failures += 1;
      continue;
    }
    if (aimvalDrills) {
      if (!compare(name, upstreamDoc, aimvalCompile(path.join(drillDir, file)), "AimVal")) {
        failures += 1;
        continue;
      }
    }
    console.log(`PASS ${name}: upstream openVaim compiles the same scene doc as AimVal`);
  }
  if (failures) {
    console.error(`FAIL ${failures} of ${names.length} Creator fixtures`);
    process.exit(1);
  }
  console.log(`PASS all ${names.length} Creator fixtures`);
  process.exit(0);
}

const drill = readJson(drillPath);
const aimval = readJson(aimvalPath);
const upstreamCompiled = upstreamCompile(drill);
if (aimval.meta) upstreamCompiled.meta.seed = aimval.meta.seed;
if (!compare(path.basename(drillPath), upstreamCompiled, aimval, "")) process.exit(1);
console.log(`PASS ${path.basename(drillPath)}: upstream openVaim compiles the same scene doc as AimVal`);

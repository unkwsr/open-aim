import { writeFileSync } from "node:fs";
import { join } from "node:path";
import { createRequire } from "node:module";
import { runInNewContext } from "node:vm";

import { beautified, BUNDLE, REPO_ROOT, upstreamDir } from "../upstream/weapons/source.mjs";

const upstream = upstreamDir();
const source = beautified(upstream, BUNDLE).text;
const begin = source.indexOf("  wA = [");
const end = source.indexOf("const hS", begin);
if (begin === -1 || end === -1 || source.indexOf("  wA = [", begin + 1) !== -1) {
  throw new Error("Could not locate upstream hitbox and collision pose tables");
}
const { wA, fm } = runInNewContext("const " + source.slice(begin, end) + "({wA, fm})", { atob });
const shapes = wA.map(({ zone, kind, radius, length, half }) =>
  ({ zone, kind, radius, halfLength: length === undefined ? undefined : length / 2, half }));
const poses = {};
for (const motion of ["stand", "crouch"]) {
  for (const suffix of ["", ":vandal", ":vandal:ads"]) {
    const pose = motion + suffix;
    const out = new Float32Array(shapes.length * 7);
    fm(pose, 0, out);
    poses[pose] = shapes.map((_, index) =>
      Array.from(out.subarray(index * 7, index * 7 + 7)));
  }
}
const require = createRequire(import.meta.url);
const { RANKS } = require(join(upstream, "app/enemy-rank.js"));

const rules = {
  upstream: "f74986c5b731826985c9a325efd165d404b0d5b8",
  hitboxes: { sphereRadius: 0.36, shapes, poses },
  // BiMsX6Xn.js 6527-6533, 6821-6832, 44169, 44958-44983, 46964-46973, 47676.
  // CnrSARj_.js 2183-2208, 3300-3343.
  combat: {
    playerHealth: 100, botHealth: 150,
    armor: { light: [25, 0.66, 0], heavy: [50, 0.66, 0], regen: [25, 1, 50] },
    regenDelay: 3, regenRate: 10,
    minTargetDistance: 0.05, headOrLegChance: 0.2, sightPadding: 0.05,
    sightGraceTicks: 8, fireInterval: [0.35, 0.55], resumeDelay: [0.4, 0.8],
    resumeRunRatio: 0.2, strafeFireRatio: 0.2, rankRange: 80,
    bodyAimHeight: 0.72, legAimHeight: 0.32,
  },
  bots: {
    jumpGravity: 18, spawnGroundUp: 2.5, spawnGroundDown: 4, groundFollow: 0.45,
    stopEpsilon: 0.01, movingThreshold: 0.2, turnJump: 0.5, turnEpsilon: 0.0001,
    engagedTurnRate: 4 * Math.PI, idleTurnRate: Math.PI / 2,
    engagedTurnEase: 14, idleTurnEase: 6,
    tagFarMeters: 10,
    tag: [[0.75, 0.275, 0, 1.439593], [0.5, 0.7, 0.05695083, 0.772504],
          [0.35, 0.75, 0, 0.63453996]],
  },
  // CnrSARj_.js 732-785 and BiMsX6Xn.js 48591-48676.
  copycatSmoke: {
    radius: 3.35, expansion: 0.6, life: 2.5, fade: 0.75,
    growCurve: [[0, 0], [0.1793, 0.28], [0.35, 0.2], [0.8, 0.2], [1, 1]],
    fadeCurve: [[0, 1], [0.7, 1], [0.78, 0], [1, 0]],
  },
  // CnrSARj_.js 1684-1805 (JQ) and BiMsX6Xn.js 514 (_C): the agents a scene smoke prop can name.
  propSmoke: {
    max: 5, maxLife: 1800,
    agents: {
      brimstone: {
        delay: 1, expand: 0.75, life: 19.25, contract: 0.5, telegraph: 1.5, radius: 4.1, lift: 0,
        expandCurve: [[0, 0.1], [0.33, 0.3], [0.38, 0.6], [1, 1]],
        contractCurve: [[0, 1], [0.43, 1], [0.431, 0], [1, 0]],
      },
      omen: {
        delay: 0.3, expand: 0.5, life: 14.7, contract: 1, telegraph: 1.5, radius: 4.1, lift: 0.65,
        expandCurve: [[0, 0], [0.01, 1], [1, 1]],
        contractCurve: [[0, 1], [0.25, 1], [0.2501, 0], [1, 0]],
      },
      astra: {
        delay: 0, expand: 0.75, life: 15, contract: 0.5, telegraph: 1.5, radius: 4.75, lift: 0,
        expandCurve: [[0, 0], [0.325, 0], [0.4, 0.35], [0.5346, 0.95], [1, 1]],
        contractCurve: [[0, 1], [0.1, 1], [0.71, 0.78], [0.711, 0], [1, 0]],
      },
      clove: {
        delay: 1, expand: 0.75, life: 13.5, contract: 0.5, telegraph: 1.5, radius: 4.1, lift: 0.65,
        expandCurve: [[0, 0], [0.34, 0], [0.36, 0.5], [0.5, 0.95], [1, 1]],
        contractCurve: [[0, 1], [0.8, 1], [0.801, 0], [1, 0]],
      },
      miks: {
        delay: 1, expand: 0.75, life: 16.25, contract: 1, telegraph: 1.5, radius: 4.1, lift: 0,
        expandCurve: [[0, 0], [0.4, 0], [0.45, 1], [1, 1]],
        contractCurve: [[0, 1], [0.62, 1], [0.621, 0], [1, 0]],
      },
    },
  },
  // OkAdunfX.js 421-467 and 9565-9627.
  scoring: {
    killPoints: [1000, 600, 300], reactionBonus: 300,
    quickReaction: 0.3, slowReaction: 1.5, trackingPoints: 36000, trackingBody: 0.5,
  },
  ranks: Object.fromEntries(RANKS.filter(([, , values]) => values)
    .map(([id, , values]) => [id, values])),
};
writeFileSync(join(REPO_ROOT, "data/rulesets/upstream-drills.json"),
  JSON.stringify(rules, null, 2) + "\n", "utf8");

import { execFileSync } from "node:child_process";
import { readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { createRequire } from "node:module";
import { pathToFileURL } from "node:url";
import { runInNewContext } from "node:vm";

import { beautified, BUNDLE, GAME_BUNDLE, REPO_ROOT, upstreamDir } from "../upstream/weapons/source.mjs";

const upstream = upstreamDir();
const source = beautified(upstream, BUNDLE).text;
const begin = source.indexOf("  wA = [");
const end = source.indexOf("const hS", begin);
if (begin === -1 || end === -1 || source.indexOf("  wA = [", begin + 1) !== -1) {
  throw new Error("Could not locate upstream hitbox and collision pose tables");
}
const { wA } = runInNewContext("const " + source.slice(begin, end) + "({wA})", { atob });
// The committed shape table has always carried 5 decimals; 1.5.0 re-authored the same table
// as float32 noise (0.2645451 for 0.26455), so round half up on the decimal form to keep the
// values 1.4.3 had instead of churning every shape line.
const round5 = value => Math.round((value + Math.sign(value) * 1e-9) * 1e5) / 1e5;
const shapes = wA.map(({ zone, kind, radius, length, half }) => ({
  zone, kind,
  radius: radius === undefined ? undefined : round5(radius),
  halfLength: length === undefined ? undefined : round5(length) / 2,
  half: half === undefined ? undefined : half.map(round5),
}));

const gameText = readFileSync(join(upstream, GAME_BUNDLE), "utf8");
const modelBin = readFileSync(join(upstream, GAME_BUNDLE.replace(/\.js$/, ".models.bin")));
function extractExpr(text, marker, skip = marker.length) {
  const idx = text.indexOf(marker);
  if (idx === -1 || text.indexOf(marker, idx + 1) !== -1) {
    throw new Error(`Could not uniquely locate ${marker} in ${GAME_BUNDLE}`);
  }
  const start = idx + skip;
  const open = text[start];
  const close = open === "[" ? "]" : "}";
  let depth = 0;
  let inStr = false;
  let esc = false;
  for (let i = start; i < text.length; i += 1) {
    const ch = text[i];
    if (inStr) {
      if (esc) esc = false;
      else if (ch === "\\") esc = true;
      else if (ch === '"') inStr = false;
      continue;
    }
    if (ch === '"') inStr = true;
    else if (ch === open) depth += 1;
    else if (ch === close) {
      depth -= 1;
      if (depth === 0) return text.slice(start, i + 1);
    }
  }
  throw new Error(`Unterminated literal for ${marker}`);
}
const __aimB = (offset, length) => modelBin.subarray(offset, offset + length).toString("base64");
const animated = JSON.parse(extractExpr(gameText, ",PD="));
const names = JSON.parse(extractExpr(gameText, ",Zw="));
const vw = runInNewContext("(" + extractExpr(gameText, ",vw=") + ")");
const bases = runInNewContext("(" + extractExpr(gameText, ",MC=") + ")", { __aimB });
const tracks = runInNewContext("(" + extractExpr(gameText, ',go={"jump"', 4) + ")", { __aimB });
const clips = runInNewContext("(" + extractExpr(gameText, ",TQ=") + ")");
const pitchMatch = /AIM_PITCH_BONES=(\[\[.*?\]\])/.exec(gameText);
if (!pitchMatch) {
  throw new Error(`Could not locate AIM_PITCH_BONES in ${GAME_BUNDLE}`);
}
const pitchBones = runInNewContext(pitchMatch[1]);
const { nativeHitboxAttachments } = await import(
  pathToFileURL(join(upstream, "app/site/local/native-hitbox-attachments.mjs")).href
);
const attachments = nativeHitboxAttachments.map(({ bone, kind, centerCm, quaternion }) =>
  ({ bone, kind, centerCm, quaternion }));
// Valorant counts a hit on the Neck body as a head hit: a shot about 1/8 of a head height below the
// chin still scores a headshot. The physics asset has no zones and upstream tags the Neck shape as
// body, so tag it head and swap it with the last shape. Indices 10 to 12 stay the skull shapes,
// which code that wants the first head shape relies on. Shape i belongs to attachments[i].
const neck = attachments.findIndex(attachment => attachment.bone === "Neck");
const last = shapes.length - 1;
if (neck < 0 || neck >= last) throw new Error("Could not locate the Neck hitbox");
shapes[neck].zone = "head";
[shapes[neck], shapes[last]] = [shapes[last], shapes[neck]];
[attachments[neck], attachments[last]] = [attachments[last], attachments[neck]];
const upstreamCommit = execFileSync("git", ["-C", upstream, "rev-parse", "HEAD"], { encoding: "utf8" }).trim();

const require = createRequire(import.meta.url);
const { RANKS } = require(join(upstream, "app/enemy-rank.js"));

const rules = {
  upstream: upstreamCommit,
  hitboxes: {
    sphereRadius: 0.36,
    shapes,
    attachments,
    rig: {
      names,
      parents: vw.parents,
      animated,
      bind: { t: vw.t, q: vw.q },
      bases,
      tracks,
      clips,
      pitchBones,
    },
  },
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
  // BiMsX6Xn.js 249620-249660, 249890-249900
  flash: {
    popSeconds: 0.6, maxBlindSeconds: 1.1, minFraction: 0.0675, minSeconds: 0.05,
    turnAwayDegrees: 120, throwHeight: 1.2, occlusionMargin: 0.05,
    blindedDegrees: 70, minAffectedSeconds: 0.07425,
    yawCurve: [
      { t: 50, v: 1, cubic: true, arrive: -0.11685656, leave: -0.11685656 },
      { t: 65, v: 0.0675 },
    ],
    pitchCurve: [
      { t: 34, v: 1, cubic: true, arrive: -0.09712256, leave: -0.09712256 },
      { t: 54, v: 0.0675 },
    ],
    arc: {
      speed: 14, timestep: 0.042857, bendTime: 0.6, upDegrees: 6,
      bend: [[0, -25], [0.6, 90]],
      speedCurve: [[0, 1], [0.5, 1], [1, 0.7]],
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

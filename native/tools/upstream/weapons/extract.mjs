// Regenerates data/rulesets/upstream-weapons.json from the pinned openVaim bundles.
//
// Every table is located by shape, not by its minified variable name, and must match exactly
// once. A bundle change that no longer matches makes this tool exit nonzero with the shape it
// looked for, so docs/UPSTREAM_SYNC.md step 4 forces an explicit review instead of silent
// wrong numbers.
//
// Run: node tools/upstream/weapons/extract.mjs [--check]
//   AIMVAL_UPSTREAM=<clone>   open-aim checkout at upstream.lock.json
//   --check                   write nothing and fail if the committed JSON differs

import { writeFileSync, readFileSync, existsSync, mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { parseExpression, ExpressionError } from './expressions.mjs';
import { sampleArrayCurve } from './curves.mjs';
import {
  BUNDLE,
  GAME_BUNDLE,
  REPO_ROOT,
  UPSTREAM_COMMIT,
  beautified,
  lineRange,
  upstreamDir,
} from './source.mjs';

const OUT = join(REPO_ROOT, 'data', 'rulesets', 'upstream-weapons.json');
const AIM_VIEWMODEL = 'app/site/aim-viewmodel';

const isObject = (v) => v !== null && typeof v === 'object' && !Array.isArray(v);
const isNumber = (v) => typeof v === 'number' && Number.isFinite(v);
const escape = (text) => text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');

const REGEX_KEYWORDS = new Set([
  'return', 'case', 'throw', 'typeof', 'void', 'delete', 'in',
  'instanceof', 'new', 'else', 'yield', 'await', 'export', 'default', 'do',
]);

// Marks byte offsets at module top level (brace/bracket/paren depth 0), so minified names
// reused as locals inside later functions (e.g. `for (let gx = 0; ...)`) do not collide.
function computeTopLevelMask(text) {
  const n = text.length;
  const mask = new Uint8Array(n);
  let depth = 0;
  const templateBraceDepths = [];
  let canStartRegex = true;
  let i = 0;
  while (i < n) {
    const c = text.charCodeAt(i);
    if (c === 32 || c === 9 || c === 13 || c === 10) {
      if (depth === 0) mask[i] = 1;
      i += 1;
      continue;
    }
    if (c === 47 && text.charCodeAt(i + 1) === 47) {
      while (i < n && text.charCodeAt(i) !== 10) i += 1;
      continue;
    }
    if (c === 47 && text.charCodeAt(i + 1) === 42) {
      i += 2;
      while (i + 1 < n && !(text.charCodeAt(i) === 42 && text.charCodeAt(i + 1) === 47)) i += 1;
      i += 2;
      continue;
    }
    if (c === 39 || c === 34) {
      const q = c;
      i += 1;
      while (i < n) {
        const ch = text.charCodeAt(i);
        if (ch === 92) {
          i += 2;
          continue;
        }
        i += 1;
        if (ch === q) break;
      }
      canStartRegex = false;
      continue;
    }
    if (c === 96) {
      i += 1;
      while (i < n) {
        const ch = text.charCodeAt(i);
        if (ch === 92) {
          i += 2;
          continue;
        }
        if (ch === 36 && text.charCodeAt(i + 1) === 123) {
          templateBraceDepths.push(depth);
          depth += 1;
          i += 2;
          canStartRegex = true;
          break;
        }
        i += 1;
        if (ch === 96) {
          canStartRegex = false;
          break;
        }
      }
      continue;
    }
    if (c === 47 && canStartRegex) {
      i += 1;
      let inClass = false;
      while (i < n) {
        const ch = text.charCodeAt(i);
        if (ch === 92) {
          i += 2;
          continue;
        }
        if (ch === 91) inClass = true;
        else if (ch === 93) inClass = false;
        else if (ch === 47 && !inClass) {
          i += 1;
          break;
        } else if (ch === 10) break;
        i += 1;
      }
      while (i < n && /[a-z]/i.test(text[i])) i += 1;
      canStartRegex = false;
      continue;
    }
    if (depth === 0) mask[i] = 1;
    if (c === 123 || c === 40 || c === 91) {
      depth += 1;
      canStartRegex = true;
      i += 1;
      continue;
    }
    if (c === 125 || c === 41 || c === 93) {
      depth = Math.max(0, depth - 1);
      if (
        c === 125 &&
        templateBraceDepths.length > 0 &&
        depth === templateBraceDepths[templateBraceDepths.length - 1]
      ) {
        templateBraceDepths.pop();
        i += 1;
        while (i < n) {
          const ch = text.charCodeAt(i);
          if (ch === 92) {
            i += 2;
            continue;
          }
          if (ch === 36 && text.charCodeAt(i + 1) === 123) {
            templateBraceDepths.push(depth);
            depth += 1;
            i += 2;
            canStartRegex = true;
            break;
          }
          i += 1;
          if (ch === 96) {
            canStartRegex = false;
            break;
          }
        }
        continue;
      }
      canStartRegex = false;
      i += 1;
      continue;
    }
    if ((c >= 65 && c <= 90) || (c >= 97 && c <= 122) || c === 95 || c === 36) {
      const start = i;
      i += 1;
      while (i < n) {
        const ch = text.charCodeAt(i);
        if (
          (ch >= 65 && ch <= 90) ||
          (ch >= 97 && ch <= 122) ||
          (ch >= 48 && ch <= 57) ||
          ch === 95 ||
          ch === 36
        ) {
          if (depth === 0) mask[i] = 1;
          i += 1;
        } else {
          break;
        }
      }
      canStartRegex = REGEX_KEYWORDS.has(text.slice(start, i));
      continue;
    }
    if (c >= 48 && c <= 57) {
      i += 1;
      while (i < n && /[0-9A-Za-z._]/.test(text[i])) i += 1;
      canStartRegex = false;
      continue;
    }
    if (
      (c === 43 && text.charCodeAt(i + 1) === 43) ||
      (c === 45 && text.charCodeAt(i + 1) === 45)
    ) {
      i += 2;
      canStartRegex = false;
      continue;
    }
    canStartRegex = true;
    i += 1;
  }
  return mask;
}

// ---------------------------------------------------------------- expression plumbing

function parseAt(text, index, resolve) {
  return parseExpression(text, index, resolve);
}

// Every `name = <expression>` in the bundle is a candidate. Parsing all of them and keeping
// the distinct values is what makes an ambiguous anchor loud instead of quietly wrong.
function candidates(text, name, resolve, topLevelMask = null) {
  const pattern = new RegExp(`(?<![A-Za-z0-9_$.])${escape(name)}\\s*=(?!=)`, 'g');
  const found = [];
  for (let match = pattern.exec(text); match; match = pattern.exec(text)) {
    const start = match.index + match[0].length;
    try {
      const parsed = parseAt(text, start, resolve);
      found.push({
        name,
        value: parsed.value,
        start,
        end: parsed.end,
        topLevel: topLevelMask ? topLevelMask[match.index] === 1 : true,
      });
    } catch (error) {
      if (!(error instanceof ExpressionError)) throw error;
      if (process.env.AIMVAL_DEBUG_ANCHOR === name) {
        const line = text.slice(0, start).split('\n').length;
        process.stderr.write(`  parse ${name} at line ${line}: ${error.message}\n`);
      }
    }
  }
  return found;
}

function canonical(value) {
  return JSON.stringify(value);
}

// Locate one table by shape. More than one distinct value that satisfies the shape is an
// error, because a silent pick could ship the wrong weapon table.
function findTable(text, label, name, test, resolve, rediscover) {
  const attempt = (candidate) =>
    candidates(text, candidate, resolve).filter((entry) => {
      try {
        return test(entry.value);
      } catch {
        return false;
      }
    });
  let matches = rediscover ? [] : attempt(name);
  if (matches.length === 0 && rediscover) {
    // A sync may rename the minified chunk. Scan every top-level object declaration and let
    // the shape decide, so a rerun needs no edit when only the name changed.
    const pattern = /(?:^|\n)\s{0,4}(?:const\s+)?([A-Za-z_$][A-Za-z0-9_$]*)\s*=\s*\{/g;
    for (let match = pattern.exec(text); match; match = pattern.exec(text)) {
      matches = matches.concat(attempt(match[1]));
    }
  }
  const unique = new Map();
  for (const entry of matches) unique.set(canonical(entry.value), entry);
  if (unique.size === 0) {
    throw new Error(`Anchor ${label} (${name}) did not match once: no value satisfies its shape`);
  }
  if (unique.size > 1) {
    const lines = [...unique.values()].map((entry) => entry.start);
    throw new Error(
      `Anchor ${label} (${name}) is ambiguous: ${unique.size} different values at offsets ${lines.join(', ')}`,
    );
  }
  return matches[0];
}

function makeResolver(text, active) {
  const cache = new Map();
  const attempts = new Map();
  const topLevelMask = computeTopLevelMask(text);
  let parses = 0;
  const resolve = (name) => {
    if (cache.has(name)) return cache.get(name).value;
    if (active.has(name)) throw new ExpressionError(`recursive reference ${name}`);
    if (active.size > 24) throw new ExpressionError('identifier chain deeper than 24');
    parses += 1;
    if (parses > 20000) throw new ExpressionError('identifier resolution budget exceeded');
    active.add(name);
    let found = attempts.get(name);
    if (!found) {
      try {
        found = candidates(text, name, resolve, topLevelMask).filter(
          (entry) => entry.value !== undefined,
        );
      } finally {
        active.delete(name);
      }
      attempts.set(name, found);
    } else {
      active.delete(name);
    }
    let unique = new Map();
    for (const entry of found) unique.set(canonical(entry.value), entry);
    if (unique.size > 1) {
      const top = found.filter((entry) => entry.topLevel);
      if (top.length > 0) {
        unique = new Map();
        for (const entry of top) unique.set(canonical(entry.value), entry);
      }
    }
    if (unique.size !== 1) {
      throw new ExpressionError(
        `identifier ${name} resolves to ${unique.size} values (${[...unique.keys()].map((v) => v.slice(0, 40)).join(' | ')})`,
      );
    }
    const chosen = [...unique.values()][0];
    cache.set(name, chosen);
    return chosen.value;
  };
  // Where the one chosen declaration sits, for docs and JSON citations.
  const locate = (name) => {
    resolve(name);
    const entry = cache.get(name);
    return { lines: lineRange(text, entry.start, entry.end), start: entry.start, end: entry.end };
  };
  return { resolve, locate };
}

// Top-level key extents for one table, so every weapon value can cite its own lines.
function entryRanges(text, found, resolve) {
  const ranges = new Map();
  parseExpression(text, found.start, resolve, (key, start, end) => {
    if (!ranges.has(key)) ranges.set(key, { lines: lineRange(text, start, end), start, end });
  });
  return ranges;
}

// The extent of `key: <identifier>` or `key: { ... }` inside a slice, resolved to where the
// value is defined.
function declarationRange(text, from, to, key, scope) {
  const slice = text.slice(from, to);
  const identifier = new RegExp(`\\b${key}\\s*:\\s*([A-Za-z_$][A-Za-z0-9_$]*)`).exec(slice);
  if (identifier && identifier[1] !== 'null') {
    try {
      return scope.locate(identifier[1]);
    } catch {
      // Fall through to an inline object below.
    }
  }
  const inline = new RegExp(`\\b${key}\\s*:\\s*\\{`).exec(slice);
  if (inline) {
    const at = from + inline.index + inline[0].length - 1;
    const parsed = parseExpression(text, at, scope.resolve);
    return { lines: lineRange(text, at, parsed.end), start: at, end: parsed.end };
  }
  return null;
}

// ---------------------------------------------------------------- curve sampling

// Upstream's yn() for the array form lives in curves.mjs so the trace checker shares it.

// Stance indices in BiMsX6Xn.js 5881-5885: 0 still, 1 run, 2 air, 3 crouch, 4 rope.
const STILL = 0;
const RUN = 1;
const CROUCH = 3;

function firstShot(profile, stance, ads) {
  const error = profile.error;
  const base = ads && error.adsCurve ? sampleArrayCurve(error.adsCurve, 0) : sampleArrayCurve(error.curve, 0);
  const scaled = ads ? base * error.adsMult[stance] + error.adsAdd[stance] : base;
  return scaled * error.state[stance];
}

function movementError(movement, stance) {
  const curve = movement.move[stance];
  return curve.length === 0 ? 0 : sampleArrayCurve(curve, 1);
}

function preview(weapon, hip, movement, zoomed) {
  // Derived numbers only: keep nine decimals so binary noise such as 0.30000000000000004
  // does not end up in the ruleset. The raw curves stay untouched.
  const round = (value) => Number(value.toFixed(9));
  const out = {
    standingStillFirstShotDegrees: round(firstShot(hip, STILL, false)),
    runningFirstShotDegrees: round(firstShot(hip, RUN, false) + movementError(movement, RUN)),
    walkingFirstShotDegrees: round(firstShot(hip, STILL, false) + movementError(movement, STILL)),
    crouchedStillFirstShotDegrees: round(firstShot(hip, CROUCH, false)),
    crouchedMovingFirstShotDegrees: round(firstShot(hip, CROUCH, false) + movementError(movement, CROUCH)),
    note:
      'Degrees. Sampled at firing progress 0 with the movement error curves at speed ratio 1. ' +
      'Upstream adds the firing error and the movement error in CnrSARj_.js 2431-2443; ' +
      'ADS uses the hip profile with the ads multipliers unless the weapon has a zoomed profile.',
  };
  if (zoomed) {
    out.scopedFirstShotDegrees = round(firstShot(zoomed, STILL, false));
    out.scopedRunningFirstShotDegrees = round(
      firstShot(zoomed, RUN, false) + movementError(weapon.movementError.zoomed ?? movement, RUN),
    );
  } else {
    out.adsFirstShotDegrees = round(firstShot(hip, STILL, true));
  }
  return out;
}

// ---------------------------------------------------------------- table shapes

const SHAPES = {
  weaponDefs: (v) =>
    isObject(v) &&
    Object.keys(v).length >= 20 &&
    v.vandal?.label === 'Vandal' &&
    isObject(v.vandal.stability) &&
    isNumber(v.vandal.baseRunSpeedMetersPerSecond),
  hipFire: (v) =>
    isObject(v) &&
    ['vandal', 'phantom', 'sheriff', 'operator'].every(
      (gun) => isNumber(v[gun]?.rate) && Array.isArray(v[gun]?.error?.curve),
    ),
  zoomedFire: (v) =>
    isObject(v) &&
    Object.keys(v).length > 0 &&
    Object.keys(v).length <= 4 &&
    Object.keys(v).every(
      (gun) =>
        ['tourdeforce', 'operator', 'marshal', 'outlaw'].includes(gun) &&
        isNumber(v[gun]?.rate) &&
        Array.isArray(v[gun]?.error?.curve),
    ),
  damage: (v) =>
    isObject(v) &&
    Array.isArray(v.vandal) &&
    v.vandal.every((band) => isNumber(band.startMeters) && isNumber(band.endMeters) && isNumber(band.head)),
  penetration: (v) =>
    isObject(v) && isNumber(v.vandal?.stopping) && isNumber(v.vandal?.power) && v.melee?.stopping === 0,
  reserveAmmo: (v) => isObject(v) && v.vandal === 50 && v.odin === 200,
  reloadSeconds: (v) => isObject(v) && v.vandal === 2.5 && v.odin === 5,
  movementError: (v) =>
    isObject(v) &&
    Array.isArray(v.vandal?.move) &&
    Array.isArray(v.vandal?.tag) &&
    isObject(v.vandal?.decay) &&
    Array.isArray(v.vandal?.land),
};

// Minified names at f74986c. Shapes above are the real anchor; these are only a starting
// point for the search.
const NAMES = {
  weaponDefs: 'Mr',
  hipFire: 'hN',
  zoomedFire: 'dN',
  damage: 'gf',
  penetration: 'Q5',
  reserveAmmo: 'Gt',
  reloadSeconds: 'Ht',
  movementError: 'oM',
};

// ---------------------------------------------------------------- alt fire

// Bucky right-click: CnrSARj_.js 2431-2525 and the request entry at 2906-2911.
function buckyAltFire(gameText) {
  const checks = [
    ['pellets', /const __aimBA = n\.buckyAlt === 1 && n\.bsActive !== 1,/, 1],
    ['alt pellets', /__aimBA\s*\n?\s*\?\s*6\s*\n?\s*:\s*e\.pelletsPerShot/, 1],
    ['alt spread base', /__aimBA\s*\n?\s*\?\s*O\s*\n?\s*\?\s*0\s*\n?\s*:\s*2 \+ QA/, 1],
    ['range', /if \(BA && BA\.distance > 7\.5\) BA = null;/, 1],
    ['damage', /BA\.__dmg =\s*\n?\s*20 \* \(BA\.part === "head" \? 2 : BA\.part === "legs" \? 0\.75 : 1\);/, 1],
  ];
  for (const [label, pattern, expected] of checks) {
    const count = (gameText.match(new RegExp(pattern.source, 'g')) ?? []).length;
    if (count !== expected) {
      throw new Error(`Anchor alt fire ${label} matched ${count} times, expected ${expected}`);
    }
  }
  return {
    trigger: 'secondary fire with bucky held (requestBuckyAlt)',
    pellets: 6,
    spreadDegrees: 2,
    maxRangeMeters: 7.5,
    damageByZone: { head: 40, body: 20, legs: 15 },
    damageNote:
      'First pellet is overridden with 20 body damage times the zone multiplier in CnrSARj_.js 2523-2524.',
  };
}

// Bladestorm right-click throws every remaining knife at 6 degrees. BiMsX6Xn.js 3290-3306
// and CnrSARj_.js 2431-2448.
function bladestormAltFire(gameText) {
  const pattern = /n\.bsActive === 1\s*\n?\s*\?\s*n\.bsBurst\s*\n?\s*\?\s*6\s*\n?\s*:\s*0/;
  const count = (gameText.match(new RegExp(pattern.source, 'g')) ?? []).length;
  if (count !== 1) throw new Error(`Anchor alt fire bladestorm matched ${count} times, expected 1`);
  return {
    trigger: 'secondary fire while Blade Storm is active (requestBladeBurst)',
    spreadDegrees: 6,
    projectiles: 'remaining knives (bsKnives, starts at 5)',
  };
}

// Viewmodel equip clips. The simulation has no equip timer; these are the viewmodel clip
// metadata that M4.3 plays. Only some gun ids ship their own file.
function readEquipSeconds(upstream, gun) {
  const file = join(upstream, AIM_VIEWMODEL, `${gun}.equip.json`);
  if (!existsSync(file)) return null;
  const text = readFileSync(file, 'utf8');
  const match = /"readySeconds"\s*:\s*([0-9.]+)/.exec(text);
  if (!match) throw new Error(`Equip clip ${gun}.equip.json has no readySeconds`);
  const ready = Number(match[1]);
  const clip = /"(?:arms|gun)"\s*:\s*\{[^}]*?"duration"\s*:\s*([0-9.]+)/.exec(text);
  return { readySeconds: ready, clipSeconds: clip ? Number(clip[1]) : null };
}

// ---------------------------------------------------------------- build

function main() {
  const check = process.argv.includes('--check');
  const rediscover = process.argv.includes('--rediscover');
  const upstream = upstreamDir();
  const { text } = beautified(upstream, BUNDLE);
  const game = beautified(upstream, GAME_BUNDLE);
  const scope = makeResolver(text, new Set());
  const resolve = scope.resolve;
  const sources = {};

  const tables = {};
  const entries = {};
  for (const [key, test] of Object.entries(SHAPES)) {
    const found = findTable(text, key, NAMES[key], test, resolve, rediscover);
    tables[key] = found.value;
    if (found.name !== NAMES[key]) {
      process.stderr.write(`Anchor ${key} moved from ${NAMES[key]} to ${found.name}\n`);
    }
    sources[key] = { anchor: found.name, lines: lineRange(text, found.start, found.end) };
    entries[key] = entryRanges(text, found, resolve);
  }

  const defs = tables.weaponDefs;
  const hip = tables.hipFire;
  const zoomed = tables.zoomedFire;
  const damage = tables.damage;
  const penetration = tables.penetration;
  const reserve = tables.reserveAmmo;
  const reload = tables.reloadSeconds;
  const movement = tables.movementError;

  const problems = [];
  const weapons = [];

  for (const [id, def] of Object.entries(defs)) {
    const stability = def.stability;
    const hipEntry = hip[id];
    if (def.canFire && !hipEntry) problems.push(`${id}: no hip fire entry in the active table`);
    if (def.canFire && !Array.isArray(damage[id])) problems.push(`${id}: no damage entry`);
    if (!penetration[id]) problems.push(`${id}: no penetration class`);

    const primaryRate = stability?.firingRatePerSecond;
    const primaryAds = stability?.ads ?? null;
    const adsMultiplier = primaryAds?.fireRateMultiplier ?? null;
    const activeRate = hipEntry?.rate ?? null;
    // CnrSARj_.js 1904-1906 times shots from the primary stability rate, so that value is the
    // one the simulation fires at. The active recoil table repeats it for most guns and is
    // only a sanity check (blade storm differs in the sixth digit upstream).
    if (def.canFire && isNumber(primaryRate) && isNumber(activeRate) && Math.abs(primaryRate - activeRate) > 1e-3) {
      problems.push(`${id}: primary rate ${primaryRate} does not match active rate ${activeRate}`);
    }
    const fireRate = isNumber(primaryRate) ? primaryRate : activeRate;
    if (zoomed[id] && isNumber(fireRate) && isNumber(adsMultiplier)) {
      const expected = fireRate * adsMultiplier;
      if (Math.abs(zoomed[id].rate - expected) > 1e-9) {
        problems.push(
          `${id}: zoomed rate ${zoomed[id].rate} does not match ${fireRate} * ${adsMultiplier}`,
        );
      }
    }

    const movementEntry = movement[id] ?? null;
    const zoomedEntry = zoomed[id] ?? null;
    const defRange = entries.weaponDefs.get(id) ?? null;
    const stabilityRange = defRange
      ? declarationRange(text, defRange.start, defRange.end, 'stability', scope) ?? defRange
      : null;
    const adsRange = stabilityRange
      ? declarationRange(text, stabilityRange.start, stabilityRange.end, 'ads', scope)
      : null;
    const sourceLines = {
      weaponDefs: defRange?.lines ?? null,
      primaryStability: stabilityRange?.lines ?? null,
      ads: adsRange?.lines ?? null,
      hipFire: entries.hipFire.get(id)?.lines ?? null,
      zoomedFire: entries.zoomedFire.get(id)?.lines ?? null,
      movementError: entries.movementError.get(id)?.lines ?? null,
      damageByDistance: entries.damage.get(id)?.lines ?? null,
      penetration: entries.penetration.get(id)?.lines ?? null,
      reserveAmmo: entries.reserveAmmo.get(id)?.lines ?? null,
      reloadSeconds: entries.reloadSeconds.get(id)?.lines ?? null,
      viewmodelEquip: existsSync(join(upstream, AIM_VIEWMODEL, `${id}.equip.json`))
        ? `${AIM_VIEWMODEL}/${id}.equip.json`
        : null,
    };
    const weapon = {
      id,
      label: def.label,
      pickerLabel: def.pickerLabel,
      baseRunSpeedMetersPerSecond: def.baseRunSpeedMetersPerSecond,
      hasAdsPose: def.hasAdsPose,
      canFire: def.canFire,
      magazineSize: stability?.magazineSize ?? null,
      reserveAmmo: reserve[id] ?? null,
      reloadSeconds: reload[id] ?? null,
      pelletsPerShot: stability?.pelletsPerShot ?? null,
      pelletErrorRetries: stability?.pelletErrorRetries ?? 0,
      fireRatePerSecond: fireRate,
      adsFireRateMultiplier: adsMultiplier,
      adsFireRatePerSecond:
        isNumber(fireRate) && isNumber(adsMultiplier)
          ? Number((fireRate * adsMultiplier).toFixed(9))
          : null,
      hipFire: hipEntry ?? null,
      zoomedFire: zoomedEntry,
      movementError: movementEntry,
      ads: primaryAds,
      primaryStability: stability,
      damageByDistance: damage[id] ?? null,
      penetration: penetration[id] ?? null,
      spreadPreviewDegrees: null,
      altFire: null,
      viewmodelEquip: readEquipSeconds(upstream, id),
      sourceLines,
    };
    if (hipEntry && movementEntry) {
      weapon.spreadPreviewDegrees = preview(weapon, hipEntry, movementEntry, zoomedEntry);
    }
    if (id === 'bucky') {
      weapon.altFire = buckyAltFire(game.text);
    }
    if (id === 'bladestorm') weapon.altFire = bladestormAltFire(game.text);
    weapons.push(weapon);
  }

  if (problems.length > 0) {
    process.stderr.write(`Weapon table inconsistencies at ${UPSTREAM_COMMIT}:\n`);
    for (const problem of problems) process.stderr.write(`  ${problem}\n`);
    process.exit(1);
  }

  const payload = {
    schemaVersion: 1,
    generatedBy: 'tools/upstream/weapons/extract.mjs',
    source: {
      repo: 'unkwsr/open-aim',
      commit: UPSTREAM_COMMIT,
      bundle: { path: BUNDLE },
      gameBundle: { path: GAME_BUNDLE },
      beautifier: 'prettier 3.3.3, parser babel',
    },
    units: {
      fireRatePerSecond: 'rounds per second',
      adsFireRateMultiplier: 'multiplier on fireRatePerSecond while zoomed',
      reloadSeconds: 'seconds',
      magazineSize: 'rounds',
      reserveAmmo: 'rounds',
      baseRunSpeedMetersPerSecond: 'meters per second',
      damageByDistance: 'meters for startMeters/endMeters, hit points for head/body/legs',
      curves: 't in seconds or shots (recoil tables count bullets), v in degrees or a multiplier',
      spreadPreviewDegrees: 'degrees',
      penetration: 'stopping and power are unitless surface coefficients',
      viewmodelEquip: 'seconds; viewmodel animation only, the simulation has no equip timer',
    },
    tables: sources,
    simulation: {
      // BiMsX6Xn.js 257-262, 5903-5906, 6354-6356, 7143-7148, 7268-7302, 7308.
      scopeFovThreshold: scope.resolve('Zb'),
      ropeSpeedScale: scope.resolve('nn').state[4].maxSpeed,
      walkSpeedEpsilon: Number(text.match(/r <= qa\(Rc, s\) \+ ([\d.]+) \? Rc : ri/)[1]),
      penetrationBudget: scope.resolve('tS'),
      surfaceResistance: scope.resolve('gd'),
      penetrationCurve: scope.resolve('Lr').map(([t, v, mode, leave, arrive]) =>
        [t, v, mode === 'linear' ? 'Linear' : 'Cubic', arrive, leave]),
      surfaceMergeMeters: scope.resolve('sS'),
      // CnrSARj_.js 2518-2521.
      buckyWallOffset: Number(game.text.match(/BA\.actorId === null \? ([\d.]+) : 0/)[1]),
    },
    weapons,
  };

  const textOut = JSON.stringify(payload, null, 2) + '\n';
  if (check) {
    const current = existsSync(OUT) ? readFileSync(OUT, 'utf8') : '';
    if (current.replace(/\r\n/g, '\n') !== textOut) {
      process.stderr.write(`${OUT} is stale; run node tools/upstream/weapons/extract.mjs\n`);
      process.exit(1);
    }
    process.stdout.write('upstream-weapons.json matches the bundle\n');
    return;
  }
  mkdirSync(join(REPO_ROOT, 'data', 'rulesets'), { recursive: true });
  writeFileSync(OUT, textOut, 'utf8');
  process.stdout.write(
    `Wrote ${weapons.length} weapons to ${OUT} from ${UPSTREAM_COMMIT.slice(0, 7)}\n`,
  );
}

main();

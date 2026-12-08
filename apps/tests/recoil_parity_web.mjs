// recoil-parity-v1: runs the web recoil functions (BiMsX6Xn.js yn..mM, line 48: gM/mM/xA/l5) on the
// web bundle's own hN table, for a standing full-mag spray with no mouse movement, then 0.5 s
// release. Mirrors CnrSARj_.js step(): TB(gM) on hip+zoom, fire -> UD(xA) then l8(mM), then cE.
// Usage: node recoil_parity_web.mjs <BiMsX6Xn.js> <upstream-weapons.json> <native.json>
import { readFileSync } from 'node:fs';

const [bundlePath, jsonPath, nativePath] = process.argv.slice(2);
const lines = readFileSync(bundlePath, 'utf8').split('\n');
const line48 = lines[47];
const start = line48.indexOf('function yn(');
const endMarker = 'Yg(n,e,s+1,i)}';
const end = line48.indexOf(endMarker, line48.indexOf('function mM(')) + endMarker.length;
const helpers = line48.slice(start, end);

function objectLiteral(text, marker) {
  const at = text.indexOf(marker);
  if (at < 0) throw new Error(`missing ${marker}`);
  let i = at + marker.length - 1, depth = 0, quote = null;
  for (; i < text.length; i++) {
    const c = text[i];
    if (quote) { if (c === '\\') i++; else if (c === quote) quote = null; continue; }
    if (c === '"' || c === "'" || c === '`') { quote = c; continue; }
    if (c === '{') depth++;
    else if (c === '}' && --depth === 0) break;
  }
  return text.slice(at + marker.length - 1, i + 1);
}
const hN = new Function(`return ${objectLiteral(lines[4230], 'const hN={')}`)();
const dN = new Function(`return ${objectLiteral(lines[4230], 'dN={')}`)();
const web = new Function(`${helpers}; return {yn,an,qg,gM,mM,xA,l5};`)();

const json = JSON.parse(readFileSync(jsonPath, 'utf8'));
const nativeRaw = readFileSync(nativePath);
const native = JSON.parse(nativeRaw[0] === 0xff && nativeRaw[1] === 0xfe
  ? nativeRaw.toString('utf16le').slice(1) : nativeRaw.toString('utf8'));

function shotRandom(seed) {
  let state = (Math.imul((seed ^ 48879) >>> 0, 2654435761) ^ (48879 << 16)) >>> 0;
  return { next() {
    state = (state + 1831565813) >>> 0;
    let v = state;
    v = Math.imul(v ^ (v >>> 15), v | 1);
    v ^= v + Math.imul(v ^ (v >>> 7), v | 61);
    return ((v ^ (v >>> 14)) >>> 0) / 4294967296;
  } };
}

const TICK = 1 / 128, STANCE = 0, ADS = false;
const report = {};
for (const id of Object.keys(native)) {
  const def = json.weapons.find((w) => w.id === id);
  const gun = hN[id];
  // Drift: bundle hN/dN vs JSON hipFire/zoomedFire (deep compare).
  const zoomOk = !dN[id] || JSON.stringify(dN[id]) === JSON.stringify(def.zoomedFire);
  const drift = JSON.stringify(gun) === JSON.stringify(def.hipFire) && zoomOk ? 'same' : 'DIFFERS';
  const cadence = Math.round(128 / def.fireRatePerSecond);
  const state = web.qg(gun, STANCE, ADS);
  const rng = shotRandom(1);
  const shots = Math.min(def.magazineSize, 30);
  let fired = 0, lastFire = -1e9;
  const rows = [];
  const nat = native[id];
  for (let k = 0; k < nat.length; k++) {
    const tick = k + 1;
    web.gM(state, gun, TICK, STANCE, ADS);
    let f = 0, err = 0;
    if (fired < shots && tick - lastFire >= cadence) {
      const pre = web.xA(state, gun, STANCE, ADS);
      err = pre.errDeg;
      web.mM(state, gun, STANCE, cadence * TICK, rng);
      // CnrSARj_.js iE: the single-pellet cone R8(j, gA, wA, sg) draws angle+radius from the
      // same shot rng after l8 (mM) when the cone is open (standing still: movement error 0).
      if (err > 0) { rng.next(); rng.next(); }
      fired++; lastFire = tick; f = 1;
    }
    const aim = web.xA(state, gun, STANCE, ADS);
    const cam = web.l5(state, gun, STANCE, ADS);
    rows.push({ t: tick, f, err, p: aim.pitchDeg, y: aim.yawDeg, cp: cam.pitchDeg, cy: cam.yawDeg });
  }
  let maxAim = 0, maxCam = 0, maxErr = 0, fireMismatch = 0, worst = null;
  for (let k = 0; k < nat.length; k++) {
    const a = rows[k], b = nat[k];
    if (a.f !== b.f) fireMismatch++;
    const dAim = Math.max(Math.abs(a.p - b.p), Math.abs(a.y - b.y));
    const dCam = Math.max(Math.abs(a.cp - b.cp), Math.abs(a.cy - b.cy));
    const dErr = Math.abs(a.err - b.err);
    if (dAim > maxAim) { maxAim = dAim; worst = { tick: a.t, web: a, native: b }; }
    maxCam = Math.max(maxCam, dCam); maxErr = Math.max(maxErr, dErr);
  }
  const shotRows = rows.filter((r) => r.f);
  const last = rows[rows.length - 1], natLast = nat[nat.length - 1];
  const peak = rows.reduce((m, r) => Math.max(m, r.p), 0);
  report[id] = {
    drift, cadenceTicks: cadence, ticks: nat.length, shots: shotRows.length,
    fireTickMismatch: fireMismatch, maxAimDiffDeg: maxAim, maxCamDiffDeg: maxCam,
    maxSpreadDiffDeg: maxErr, peakPitchDeg: peak,
    afterReleaseWeb: { p: last.p, y: last.y }, afterReleaseNative: { p: natLast.p, y: natLast.y },
    worst: maxAim > 1e-6 ? worst : undefined,
  };
}
console.log(JSON.stringify(report, null, 1));

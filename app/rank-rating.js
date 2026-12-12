// rank-rating-v1 (12 Dec 2026): your competitive RR for the Aim Rush maps.
// Every subrank holds 100 RR (Iron 1 .. Ascendant 3). Immortal uses the user's thresholds: 0-100 RR is
// Immortal 1, 100-200 is Immortal 2, 200-400 is Immortal 3, and 400 RR or more is Radiant.
// The first 3 Aim Rush rounds are placement games; they set the starting rank and no RR changes yet.
// After that each round moves RR by how you did. The round's kills against your own recent kills on that card
// and your accuracy set the size of the gain, and the enemy rank you played against adds to it. A round that
// ends because you died (run.end = "died") always takes RR away: the sooner you died and the fewer kills you
// had, the more you lose. A promotion or demotion of the subrank plays the sound the user gave
// (UI_Eog_Rank_Major_Increase / Decrease); the rank-up ceremony plays on a promotion.
// The state lives in <userData>/rank-rating.json (main.js, /api/local/rank-rating). Page script: rank-rating-ui.js
"use strict";

// Order: the ladder from Iron 1 to Radiant. icon = TX_CompetitiveTier_Large_<n>.png (site/aim-ui/promo/tiers).
// width = how many RR the subrank holds.
const LADDER = [
  ["iron-1", "IRON 1", "IRON", 3, "#868986", "#828282", 100],
  ["iron-2", "IRON 2", "IRON", 4, "#868986", "#828282", 100],
  ["iron-3", "IRON 3", "IRON", 5, "#868986", "#828282", 100],
  ["bronze-1", "BRONZE 1", "BRONZE", 6, "#A5855D", "#7C5521", 100],
  ["bronze-2", "BRONZE 2", "BRONZE", 7, "#A5855D", "#7C5521", 100],
  ["bronze-3", "BRONZE 3", "BRONZE", 8, "#A5855D", "#7C5521", 100],
  ["silver-1", "SILVER 1", "SILVER", 9, "#BBC3C3", "#D2D2D2", 100],
  ["silver-2", "SILVER 2", "SILVER", 10, "#BBC3C3", "#D2D2D2", 100],
  ["silver-3", "SILVER 3", "SILVER", 11, "#BBC3C3", "#D2D2D2", 100],
  ["gold-1", "GOLD 1", "GOLD", 12, "#ECCF56", "#EEC66A", 100],
  ["gold-2", "GOLD 2", "GOLD", 13, "#ECCF56", "#EEC66A", 100],
  ["gold-3", "GOLD 3", "GOLD", 14, "#ECCF56", "#EEC66A", 100],
  ["platinum-1", "PLATINUM 1", "PLATINUM", 15, "#59A9B6", "#00C7C0", 100],
  ["platinum-2", "PLATINUM 2", "PLATINUM", 16, "#59A9B6", "#00C7C0", 100],
  ["platinum-3", "PLATINUM 3", "PLATINUM", 17, "#59A9B6", "#00C7C0", 100],
  ["diamond-1", "DIAMOND 1", "DIAMOND", 18, "#B489C4", "#763AAF", 100],
  ["diamond-2", "DIAMOND 2", "DIAMOND", 19, "#B489C4", "#763AAF", 100],
  ["diamond-3", "DIAMOND 3", "DIAMOND", 20, "#B489C4", "#763AAF", 100],
  ["ascendant-1", "ASCENDANT 1", "ASCENDANT", 25, "#6AE2B0", "#1C7244", 100],
  ["ascendant-2", "ASCENDANT 2", "ASCENDANT", 26, "#6AE2B0", "#1C7244", 100],
  ["ascendant-3", "ASCENDANT 3", "ASCENDANT", 27, "#6AE2B0", "#1C7244", 100],
  ["immortal-1", "IMMORTAL 1", "IMMORTAL", 21, "#C83238", "#4E0608", 100],
  ["immortal-2", "IMMORTAL 2", "IMMORTAL", 22, "#C83238", "#4E0608", 100],
  // The user's threshold: Immortal 3 runs from 200 RR to 400 RR.
  ["immortal-3", "IMMORTAL 3", "IMMORTAL", 23, "#C83238", "#4E0608", 200],
  ["radiant", "RADIANT", "RADIANT", 24, "#FFFFAA", "#6E5820", 0],
];

const TIERS = [];
let cursor = 0;
for (const [id, name, division, icon, color, bg, width] of LADDER) {
  // promo = the rank's row number in the promotion ceremony's Episode 5 table (Tier 3..27, same order).
  TIERS.push({ id, name, division, icon, color, bg, width, start: cursor, promo: 3 + TIERS.length });
  cursor += width;
}
const RADIANT_START = cursor; // 2500 RR: 24 subranks of 100 plus the 200 of Immortal 3
// The Immortal band is shown as one number (0-100 Immortal 1, 100-200 Immortal 2, 200-400 Immortal 3,
// 400+ Radiant), as the user described it, so the number keeps counting up across the three.
const IMMORTAL_START = TIERS.find((t) => t.id === "immortal-1").start;
const PLACEMENTS = 3;
// rank-points-v3 (12 Dec 2026): bigger gains, but a death always costs RR. A survived round at your own
// average gives about 17-20 RR, a very good round about 40, and a death takes 5-20 RR back.
const MAX_GAIN = 42, MAX_LOSS = 20;
const ROUND_SECONDS = 30; // an Aim Rush round runs for 30 s: how much of it you used tells a deep death from an early one

// The enemy rank you played against makes a round worth more: beat Immortal bots and you gain more.
const DIFF = { off: 1, none: 1, iron: 0.8, bronze: 0.85, silver: 0.9, gold: 0.95, platinum: 1, diamond: 1.05, ascendant: 1.12, immortal: 1.2, radiant: 1.3 };

const clamp = (n, lo, hi) => Math.min(hi, Math.max(lo, n));
const isNum = (n) => typeof n === "number" && Number.isFinite(n);

function tierById(id) {
  return TIERS.find((t) => t.id === id) || null;
}

// RR point total -> what the panel shows: the subrank, its RR, and the width of its bar.
function at(total) {
  const n = Math.max(0, Math.round(isNum(total) ? total : 0));
  const radiant = n >= RADIANT_START;
  let pick = TIERS[0];
  for (const t of TIERS) if (t.width > 0 && n >= t.start) pick = t;
  if (radiant) pick = TIERS[TIERS.length - 1];
  const rr = displayRR(n, pick);
  return {
    id: pick.id, name: pick.name, division: pick.division, icon: pick.icon, color: pick.color, bg: pick.bg, promo: pick.promo,
    rr, width: pick.width || 0, total: n, radiant,
  };
}

// The number under the rank: the Immortal band counts as a whole, Radiant from its own entry.
function displayRR(total, rank) {
  const n = Math.max(0, Math.round(total));
  if (n >= RADIANT_START) return n - RADIANT_START;
  if (rank && rank.division === "IMMORTAL") return n - IMMORTAL_START;
  return n - (rank ? rank.start : 0);
}

function toTotal(id, rr) {
  const t = tierById(id);
  if (!t) return 0;
  return Math.max(0, Math.round(t.start + (isNum(rr) ? rr : 0)));
}

// "iron-1" -> "iron": the difficulty key, from a rank id or a sceneHash ending in -r<rank>.
function rankKey(value) {
  const m = /([a-z]+)(?:-\d)?$/.exec(String(value || "").trim().toLowerCase());
  return m ? m[1] : "none";
}
function enemyRankOf(sceneHash) {
  const m = /-r([a-z]+)(?:-|$)/.exec(String(sceneHash || ""));
  return m ? m[1] : null;
}

const scoreOf = (run) => (run && isNum(Number(run.score)) && Number(run.score) > 0 ? Number(run.score) : 0);
const accOf = (run) => (run && isNum(Number(run.accuracy)) ? clamp(Number(run.accuracy), 0, 100) : null);
// Kills in the round. The record has "killed"; older runs without it get a rough guess from the score
// (about 800 points a kill in Aim Rush).
const killsOf = (run) => {
  const k = Number(run && run.killed);
  if (Number.isFinite(k) && k >= 0) return Math.round(k);
  return Math.max(0, Math.round(scoreOf(run) / 800));
};
const secondsOf = (run) => {
  const s = Number(run && run.seconds);
  return Number.isFinite(s) && s > 0 ? s : 0;
};
// The round ended because a bot killed you (the game writes end: "died"). "time" is a full round.
const died = (run) => /^(died|death|killed|eliminated)$/i.test(String((run && run.end) || "").trim());

function median(list) {
  const s = list.slice().sort((a, b) => a - b);
  if (!s.length) return 0;
  const mid = s.length >> 1;
  return s.length % 2 ? s[mid] : (s[mid - 1] + s[mid]) / 2;
}

// How a round did, on its own terms: kills against your own median kills on that card, and accuracy against
// your own average (25% when you have no history yet). q and acc run from -1 (bad) to 1 (best).
function performance(run, history) {
  const score = scoreOf(run);
  const kills = killsOf(run);
  const sec = secondsOf(run);
  const ks = (history || []).map(killsOf).filter((n) => n > 0).slice(-10);
  const base = ks.length >= 2 ? median(ks) : 0;
  // With no history (a placement game) the round is measured against a full 18-kill round instead.
  const q = base > 0 ? clamp((kills / base - 1) / 0.3, -1, 1) : clamp((kills - 12) / 10, -1, 1);
  const accs = (history || []).map(accOf).filter((n) => n !== null);
  const accBase = accs.length ? accs.reduce((a, b) => a + b, 0) / accs.length : 25;
  const got = accOf(run);
  const acc = got === null ? 0 : clamp((got - accBase) / 20, -1, 1);
  return { score, kills, sec, base, q, acc };
}

// The RR a round is worth. A death always costs RR: how much depends on how deep the round went (time used
// and kills against your own kills). A round you survived: p runs from -1 (bad) to +1 (best), and a round at
// your own average (p = 0) gives about 18 RR.
function delta(perf, rankId, run) {
  const diff = DIFF[rankKey(rankId)] ?? 1;
  if (died(run)) {
    const time = clamp(perf.sec / ROUND_SECONDS, 0, 1);
    const killed = clamp(perf.kills / Math.max(6, perf.base || 0), 0, 1);
    const deep = 0.55 * time + 0.45 * killed;
    return -clamp(Math.round(19 - 14 * deep), 4, MAX_LOSS);
  }
  const p = 0.7 * perf.q + 0.3 * perf.acc;
  const raw = (16 + 24 * p) * diff;
  const n = Math.round(raw);
  if (n > 0) return clamp(n, 2, MAX_GAIN);
  if (n < 0) return -clamp(Math.round(-n * 0.9), 3, MAX_LOSS);
  return 0;
}

// Placement games: the average of the three decides where you start. No history to compare with yet, so
// the score itself and the accuracy against 25% carry the round.
const PLACEMENT_START = [
  [-0.55, "iron-2"], [-0.3, "bronze-2"], [-0.1, "silver-2"], [0.1, "gold-1"], [0.3, "gold-3"],
  [0.55, "platinum-2"], [0.8, "diamond-1"], [Infinity, "diamond-3"],
];
function placementStart(avgPerf) {
  const at = PLACEMENT_START.find(([limit]) => avgPerf <= limit);
  return at ? at[1] : "gold-1";
}

function empty() {
  return { total: 0, peak: 0, placements: [], games: 0, updatedAt: 0, last: null };
}

function clean(state) {
  const out = empty();
  if (!state || typeof state !== "object") return out;
  out.total = Math.max(0, Math.round(isNum(Number(state.total)) ? Number(state.total) : 0));
  out.peak = Math.max(out.total, Math.round(isNum(Number(state.peak)) ? Number(state.peak) : 0));
  out.games = Math.max(0, Math.round(isNum(Number(state.games)) ? Number(state.games) : 0));
  out.updatedAt = isNum(Number(state.updatedAt)) ? Number(state.updatedAt) : 0;
  out.placements = Array.isArray(state.placements)
    ? state.placements.filter((p) => p && isNum(Number(p.score))).slice(0, PLACEMENTS)
      .map((p) => ({
        score: Number(p.score), accuracy: isNum(Number(p.accuracy)) ? Number(p.accuracy) : null,
        code: String(p.code || ""), at: isNum(Number(p.at)) ? Number(p.at) : 0,
        q: isNum(Number(p.q)) ? clamp(Number(p.q), -1, 1) : 0, acc: isNum(Number(p.acc)) ? clamp(Number(p.acc), -1, 1) : 0,
      }))
    : [];
  out.last = state.last && typeof state.last === "object" ? state.last : null;
  return out;
}

function view(state) {
  const s = clean(state);
  const placed = s.placements.length >= PLACEMENTS;
  const now = at(placed ? s.total : toTotal("gold-1", 0));
  return {
    placementsDone: s.placements.length, placements: PLACEMENTS, placed,
    total: s.total, rank: placed ? now : null, games: s.games, peak: s.peak ? at(s.peak) : null,
    updatedAt: s.updatedAt,
  };
}

// One finished Aim Rush round. `history` = the runs you played before it on that card (newest first).
// Returns the new state and what the results screen shows.
function award(state, run, history) {
  const s = clean(state);
  const enemy = enemyRankOf(run && run.sceneHash) || "none";
  const perf = performance(run || {}, history || []);
  const placing = s.placements.length < PLACEMENTS;

  if (placing) {
    s.placements.push({ score: perf.score, accuracy: accOf(run), code: String((run && run.shareCode) || ""), at: Date.now(), q: perf.q, acc: perf.acc });
    s.games += 1;
    const done = s.placements.length >= PLACEMENTS;
    let from = null, to = null;
    if (done) {
      const avg = s.placements.reduce((sum, p) => sum + (0.65 * p.q + 0.35 * p.acc), 0) / s.placements.length;
      const id = placementStart(avg);
      s.total = toTotal(id, 50);
      s.peak = Math.max(s.peak, s.total);
      from = at(s.total);
      to = from;
    }
    s.updatedAt = Date.now();
    s.last = { delta: 0, placement: true, rank: enemy, score: perf.score };
    return {
      state: s, view: view(s),
      before: from, after: to, delta: 0,
      placement: { done: s.placements.length, of: PLACEMENTS, finished: done },
      promoted: false, demoted: false, placementRound: { q: perf.q, acc: perf.acc, score: perf.score },
    };
  }

  const before = at(s.total);
  const d = delta(perf, enemy, run);
  s.total = Math.max(0, s.total + d);
  s.games += 1;
  const after = at(s.total);
  const promoted = after.total > before.total && after.id !== before.id;
  const demoted = after.total < before.total && after.id !== before.id;
  s.peak = Math.max(s.peak, s.total);
  s.updatedAt = Date.now();
  s.last = { delta: d, placement: false, rank: enemy, score: perf.score, kills: perf.kills, died: died(run) };
  return {
    state: s, view: view(s), before, after, delta: d,
    placement: null, promoted, demoted,
    performance: { q: Math.round(perf.q * 100) / 100, acc: Math.round(perf.acc * 100) / 100, base: Math.round(perf.base), score: perf.score, kills: perf.kills, sec: perf.sec, died: died(run), enemy },
  };
}

module.exports = { TIERS, RADIANT_START, IMMORTAL_START, PLACEMENTS, displayRR, MAX_GAIN, MAX_LOSS, at, toTotal, tierById, rankKey, enemyRankOf, killsOf, died, performance, delta, placementStart, empty, clean, view, award };

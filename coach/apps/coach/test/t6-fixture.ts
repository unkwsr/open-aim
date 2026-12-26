/**
 * Synthetic "fixture replay" for the viewer: two rounds, me + ally vs two enemies,
 * four engagements, three top clips. Real .vrf fixtures are private (README.md
 * rule 10) and covered by the replay golden tests.
 */
import { DEFAULT_CONFIG, type Clip, type Engagement } from "@vaim-coach/contracts";
import type { ViewerMatch, ViewerMatchData } from "../src/viewer/index.js";

export const ME = "me-puuid";
const ROUND_LEN = 40_000;
const ROUNDS = [
  { round: 0, start_ms: 10_000, end_ms: 10_000 + ROUND_LEN },
  { round: 1, start_ms: 60_000, end_ms: 60_000 + ROUND_LEN },
];
const PLAYERS = [
  { subject: ME, character_net_guids: [1], agent: "Jett", team: "Blue" },
  { subject: "ally", character_net_guids: [2], agent: "Sova", team: "Blue" },
  { subject: "e1", character_net_guids: [3, 30], agent: "Reyna", team: "Red" },
  { subject: "e2", character_net_guids: [4], agent: "Omen", team: "Red" },
];

/** Me at the origin looking along +X; e1 ahead and to the right (+Y), so the crosshair sits LEFT. */
function pos(subject: string, t: number): [number, number, number] {
  const f = (t % ROUND_LEN) / ROUND_LEN;
  switch (subject) {
    case ME:
      return [0, 0, 0];
    case "ally":
      return [-500, 400 + 200 * f, 0];
    case "e1":
      return [2000, 300, 0];
    default:
      return [1500, -1200 + 400 * f, 0];
  }
}

export function fixtureMatch(): ViewerMatch {
  const movement: ViewerMatch["movement"] = [];
  for (const r of ROUNDS) {
    for (let t = r.start_ms; t < r.end_ms; t += 1000 / 64) {
      for (const p of PLAYERS) {
        // e1 reconnects in round 1: second pawn guid.
        const guid = p.subject === "e1" && r.round === 1 ? 30 : (p.character_net_guids[0] ?? 0);
        const [x, y, z] = pos(p.subject, t - r.start_ms);
        movement.push({ time_ms: t, character_net_guid: guid, pos_x: x, pos_y: y, pos_z: z, yaw: 0, pitch: 358, vel_x: 0, vel_y: 0, vel_z: 0 } as ViewerMatch["movement"][number]);
      }
    }
  }
  return {
    match_id: "match-fixture",
    map: "Ascent",
    players: PLAYERS,
    rounds: ROUNDS,
    movement,
    damage: [
      { time_ms: 10_000 + 13_000, victim_subject: "e1", damager_subject: ME, impact: { x: 2000, y: 300, z: 150 }, bone: "Head", killed: true },
      { time_ms: 60_000 + 21_000, victim_subject: ME, damager_subject: "e2", impact: null, bone: "Chest", killed: true },
    ],
    shots: [{ time_ms: 10_000 + 12_800, subject: ME, count: 1 }],
  };
}

const metrics = { xhair_yaw_err: 8.5, xhair_pitch_err: 1, flick_err: 8, overshoot: 0, t_first_shot: 600, t_first_dmg: 800, moving_shot_share: 0, off_head_share: 0.1, settle_ms: 150 };
const eng = (id: string, round: number, enemy: string, from: number, to: number): Engagement => ({
  id,
  matchId: "match-fixture",
  round,
  enemyGuid: enemy,
  enemyAgent: enemy === "e1" ? "Reyna" : "Omen",
  weapon: "Vandal",
  firstSightMs: from,
  firstShotMs: from + 600,
  firstDmgMs: from + 800,
  endMs: to,
  replayMs: (ROUNDS[round]?.start_ms ?? 0) + from,
  metrics,
  firstBullet: "head",
  outcome: "won",
});

export const ENGAGEMENTS: Engagement[] = [
  eng("eng-a", 0, "e2", 4_000, 6_000),
  eng("eng-b", 0, "e1", 12_000, 13_000),
  eng("eng-c", 1, "e1", 8_000, 10_000),
  eng("eng-d", 1, "e2", 19_000, 21_000),
];

const clip = (id: string, e: Engagement, rank: number): Clip => ({
  id,
  matchId: e.matchId,
  engagementId: e.id,
  round: e.round,
  t_round: `0:${String(Math.floor(e.firstSightMs / 1000)).padStart(2, "0")}`,
  t_replay_ms: e.replayMs,
  enemy_agent: e.enemyAgent,
  weapon: e.weapon,
  dominant: "xhair_yaw_err",
  value: 8.5,
  z: 2,
  outcome: e.outcome,
  line: `R${e.round} crosshair 9° left of ${e.enemyAgent}'s peek · ${e.outcome}`,
  score: 3 - rank,
  rank,
  status: "unreviewed",
  note: null,
  reviewedAt: null,
});

export const CLIPS: Clip[] = [clip("clip-1", ENGAGEMENTS[1] as Engagement, 1), clip("clip-2", ENGAGEMENTS[2] as Engagement, 2), clip("clip-3", ENGAGEMENTS[3] as Engagement, 3)];

export const fixtureData = (): ViewerMatchData => ({ match: fixtureMatch(), meSubject: ME, eyeZ: 140, headZ: 150, engagements: ENGAGEMENTS });

export const VIEWER = DEFAULT_CONFIG.viewer;

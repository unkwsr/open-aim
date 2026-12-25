import { describe, expect, it } from "vitest";
import { resolveIdentity } from "../src/identity.js";
import type { RoundInfo } from "../src/ingest/types.js";
import { matchScore } from "../src/score.js";
import { ME, standardMatch } from "./synth.js";

// Pawn GUIDs from synth.ts: me 101, mate 102, enemies 201 / 202.
const round = (n: number, r: Partial<RoundInfo>): RoundInfo => ({ round: n, start_ms: n * 1000, end_ms: n * 1000 + 900, ...r });

function scoreWith(rounds: RoundInfo[]) {
  const match = { ...standardMatch(), rounds };
  const id = resolveIdentity(match, ME);
  if (!id.ok) throw new Error("identity");
  return matchScore(match, id.teamOf, id.me);
}

describe("match score", () => {
  it("finds my colour from who planted and counts my rounds first", () => {
    expect(scoreWith([
      round(0, { winning_team: "Red", attacker_team: "Red", planter_guid: 101 }), // I planted as Red: I am Red
      round(1, { winning_team: "Blue", attacker_team: "Red" }),
      round(2, { winning_team: "Red", attacker_team: "Red" }),
    ])).toEqual({ score: "2-1", result: "win" });
  });

  it("uses defuses and enemy plants too, after the side switch", () => {
    expect(scoreWith([
      round(0, { winning_team: "Blue", attacker_team: "Blue", planter_guid: 201 }), // enemy planted as Blue: I am Red
      round(1, { winning_team: "Blue", attacker_team: "Red", defuser_guid: 202 }), // enemy defused as Blue
      round(2, { winning_team: "Red", attacker_team: "Blue", defuser_guid: 102 }), // mate defused as Red
    ])).toEqual({ score: "1-2", result: "loss" });
  });

  it("is null without winners, without evidence or with a tie", () => {
    expect(scoreWith([round(0, {}), round(1, {})])).toBeNull(); // older parser pack
    expect(scoreWith([round(0, { winning_team: "Red", attacker_team: "Red" })])).toBeNull(); // nobody planted or defused
    expect(scoreWith([
      round(0, { winning_team: "Red", attacker_team: "Red", planter_guid: 101 }),
      round(1, { winning_team: "Red", attacker_team: "Red", planter_guid: 201 }),
    ])).toBeNull(); // the votes disagree
  });
});

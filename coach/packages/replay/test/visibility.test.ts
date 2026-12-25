import { DEFAULT_CONFIG, type CoachConfig } from "@vaim-coach/contracts";
import { describe, expect, it } from "vitest";
import { analyzeMatch } from "../src/analyze.js";
import type { MatchData } from "../src/ingest/types.js";
import { groupSpotted, WalkGrid } from "../src/visibility.js";
import { box, E1, E2, MATE, ME, MatchBuilder } from "./synth.js";

/** Two rooms, y 0..1500 and y 2500..4000, with a 10 m wall band between them nobody walks. */
function rooms(): { x: number; y: number }[] {
  const pts: { x: number; y: number }[] = [];
  for (let x = 0; x < 3000; x += 50)
    for (const [y0, y1] of [[0, 1500], [2500, 4000]] as const) for (let y = y0; y < y1; y += 50) pts.push({ x: x + 25, y: y + 25 });
  return pts;
}

describe("WalkGrid", () => {
  const g = new WalkGrid(rooms());

  it("sees along a walked room and not through the unwalked wall", () => {
    expect(g.blocked({ x: 100, y: 700 }, { x: 2900, y: 700 })).toBe(false);
    expect(g.blocked({ x: 1500, y: 700 }, { x: 1500, y: 3000 })).toBe(true);
    expect(g.longestGap({ x: 1500, y: 700 }, { x: 1500, y: 3000 })).toBeGreaterThan(800);
  });

  it("ignores gaps shorter than the wall threshold", () => {
    const pts = rooms().filter((p) => !(p.y > 600 && p.y < 700 && p.x > 1400 && p.x < 1600));
    expect(new WalkGrid(pts).blocked({ x: 1500, y: 100 }, { x: 1500, y: 1400 })).toBe(false);
  });
});

describe("groupSpotted", () => {
  it("groups one reveal per RPC and drops null references", () => {
    expect(
      groupSpotted([
        { time_ms: 10, packet_id: 1, guid: 201 },
        { time_ms: 10, packet_id: 1, guid: 202 },
        { time_ms: 10, packet_id: 1, guid: 0 },
        { time_ms: 50, packet_id: 3, guid: null },
      ]),
    ).toEqual([{ time_ms: 10, characters: [201, 202] }]);
  });
});

/**
 * Jett stands in the other room, dead ahead of my crosshair, and kills me
 * through the wall. I never fire. Without a wall check this is a "lost" duel.
 */
function wallbang(spotted?: MatchData["spotted"]): MatchData {
  const b = new MatchBuilder();
  const me = { x: 1500, y: 700 };
  const jett = { x: 1500, y: 3000 };
  b.round(1, 0, 20_000);
  b.move(ME, 0, 3000, () => ({ ...me, yaw: 90 }));
  b.move(E1, 0, 20_000, () => jett);
  b.move(E2, 0, 20_000, () => ({ x: 2800, y: 3800 }));
  b.move(MATE, 0, 20_000, () => ({ x: 200, y: 200 }));
  b.hit(E1, ME, 2000, { killed: true, bone: "Chest", fromPos: jett, toPos: me });
  // Identity: one hit of mine on Reyna so both enemies are linked to the other team.
  b.hit(ME, E2, 10_000, { bone: "Chest", fromPos: me, toPos: { x: 2800, y: 3800 } });
  b.hit(E2, MATE, 10_100, { bone: "Chest", fromPos: { x: 2800, y: 3800 }, toPos: { x: 200, y: 200 } });
  b.hit(E1, MATE, 10_200, { bone: "Chest", fromPos: jett, toPos: { x: 200, y: 200 } });
  // Everyone else's footsteps over the match fill both rooms (an unknown pawn).
  rooms().forEach((p, i) => b.movement.push({
    time_ms: 30_000 + i, character_net_guid: 999, pos_x: p.x, pos_y: p.y, pos_z: 0, yaw: 0, pitch: 0, vel_x: 0, vel_y: 0, vel_z: 0,
  }));
  return { ...b.build(), spotted };
}

function lost(match: MatchData, config: CoachConfig = DEFAULT_CONFIG) {
  const r = analyzeMatch({ match, meSubject: ME, config });
  if (r.status !== "ok") throw new Error(r.status);
  return r.engagements.filter((e) => e.outcome === "lost");
}

describe("visibility in engagement detection", () => {
  it("drops a passive death through a wall", () => {
    expect(lost(wallbang())).toHaveLength(0);
  });

  it("keeps it with the wall check off", () => {
    const off = { ...DEFAULT_CONFIG, engagement: { ...DEFAULT_CONFIG.engagement, wallCheck: false } };
    expect(lost(wallbang(), off)).toHaveLength(1);
  });

  it("keeps it when the game's death reveal says I had her in sight", () => {
    expect(lost(wallbang([{ time_ms: 2000, characters: [201] }]))).toHaveLength(1);
  });

  it("ignores a reveal that lists someone else", () => {
    expect(lost(wallbang([{ time_ms: 2000, characters: [202] }]))).toHaveLength(0);
  });
});

describe("map walls", () => {
  const wall = new Float32Array(box([0, 1900, -200], [3000, 2100, 600]));

  it("drops the death when a map wall stands between us", () => {
    const r = analyzeMatch({ match: wallbang(), meSubject: ME, config: DEFAULT_CONFIG, walls: wall });
    if (r.status !== "ok") throw new Error(r.status);
    expect(r.engagements.filter((e) => e.outcome === "lost")).toHaveLength(0);
  });

  it("trusts the walls over the walk grid: no wall in the way, she was in sight", () => {
    const elsewhere = new Float32Array(box([5000, 5000, 0], [5100, 5100, 300]));
    const r = analyzeMatch({ match: wallbang(), meSubject: ME, config: DEFAULT_CONFIG, walls: elsewhere });
    if (r.status !== "ok") throw new Error(r.status);
    expect(r.engagements.filter((e) => e.outcome === "lost")).toHaveLength(1);
  });
});

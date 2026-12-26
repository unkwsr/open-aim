import { toZones } from "../src/ingest/zones.js";
import { throughSmoke } from "../src/visibility.js";
import { DEFAULT_CONFIG, Engagement, WeaknessReport, estimateTokens } from "@vaim-coach/contracts";
import { describe, expect, it } from "vitest";
import { analyzeMatch } from "../src/analyze.js";
import { calibrate } from "../src/calibration.js";
import { resolveIdentity } from "../src/identity.js";
import { buildTracks } from "../src/tracks.js";
import { E1, E2, EYE_Z, HEAD_Z, MATE, ME, MatchBuilder, standardMatch } from "./synth.js";

function run() {
  const r = analyzeMatch({ match: standardMatch(), meSubject: ME, now: 1 });
  if (r.status !== "ok") throw new Error(r.status);
  return r;
}

function nth(i: number) {
  const e = run().engagements[i];
  if (!e) throw new Error(`no engagement ${i}`);
  return e;
}

describe("identity", () => {
  it("infers teams from the damage graph", () => {
    const id = resolveIdentity(standardMatch(), ME);
    expect(id.ok).toBe(true);
    if (!id.ok) return;
    expect([...id.enemies].sort()).toEqual([E1, E2].sort());
    expect([...id.teammates]).toEqual([MATE]);
  });

  it("asks for me when it is missing or not in the match", () => {
    const a = analyzeMatch({ match: standardMatch(), meSubject: null });
    expect(a.status).toBe("identity_unresolved");
    const b = analyzeMatch({ match: standardMatch(), meSubject: "someone-else" });
    expect(b).toMatchObject({ status: "identity_unresolved", reason: "me_not_in_match" });
    if (b.status === "identity_unresolved") expect(b.candidates).toHaveLength(4);
  });
});

describe("calibration", () => {
  it("measures eye and head offsets from damage events", () => {
    const m = standardMatch();
    const c = calibrate(m, buildTracks(m), ME);
    expect(c.source).toBe("data");
    expect(c.eye_z).toBeCloseTo(EYE_Z, 5);
    expect(c.head_z_standing).toBeCloseTo(HEAD_Z, 5);
  });

  it("falls back to defaults with too few samples", () => {
    const m = { ...standardMatch(), damage: [] };
    expect(calibrate(m, buildTracks(m), ME).source).toBe("default");
  });
});

describe("engagements", () => {
  const still = (shots: number[], enemy = { x: 1500, y: 0 }) => {
    const b = new MatchBuilder().round(0, 0, 10_000);
    b.move(ME, 0, 10_000, () => ({ x: 0, y: 0 })).move(E1, 0, 10_000, () => enemy);
    // Only here to put Jett on the other team.
    b.hit(MATE, E2, 9000, { fromPos: { x: 0, y: 0 }, toPos: { x: 0, y: 0 } }).hit(E1, ME, 9500, { fromPos: enemy, toPos: { x: 0, y: 0 } });
    for (const t of shots) b.shot(ME, t);
    const r = analyzeMatch({ match: b.build(), meSubject: ME });
    if (r.status !== "ok") throw new Error(r.status);
    return r.engagements;
  };

  it("gives two fights with the same held enemy their own first sight and id", () => {
    const e = still([4000, 6000]);
    expect(e.length).toBeGreaterThanOrEqual(2);
    expect(new Set(e.map((x) => x.id)).size).toBe(e.length);
    expect(e[1]?.firstSightMs).toBeGreaterThan(4000);
  });

  it("does not pin a shot on an enemy far from the crosshair", () => {
    expect(still([4000], { x: 1500, y: 1000 }).filter((x) => x.firstShotMs !== null)).toEqual([]);
  });

  it("finds one engagement per scripted duel, all contract-valid", () => {
    const { engagements } = run();
    for (const e of engagements) Engagement.parse(e);
    expect(engagements.map((e) => [e.round, e.enemyAgent, e.outcome])).toEqual([
      [1, "Jett", "won"],
      [2, "Reyna", "traded"],
      [3, "Jett", "lost"],
    ]);
  });

  it("R1 known kill: target right of view → crosshair LEFT (yaw_err > 0), overshoot, headshot", () => {
    const e = nth(0);
    expect(e.firstSightMs).toBe(1008); // flick onset (first 16 ms tick of the turn), not cone entry
    expect(e.metrics.xhair_yaw_err).toBeGreaterThan(0);
    expect(e.metrics.xhair_yaw_err).toBeCloseTo(5.71 - (8 / 200) * 9.71, 1);
    expect(e.metrics.overshoot).toBeGreaterThan(3);
    expect(e.metrics.flick_err).toBeLessThan(0.5);
    expect(e.metrics.t_first_shot).toBe(292);
    expect(e.metrics.t_first_dmg).toBe(302);
    expect(e.firstBullet).toBe("head");
    expect(e.weapon).toBe("Vandal");
    expect(e.replayMs).toBe(1008);
  });

  it("R2: slow first shot, traded within the trade window", () => {
    const e = nth(1);
    expect(e.firstSightMs).toBe(2000);
    expect(e.metrics.xhair_yaw_err).toBeCloseTo(10, 1);
    expect(e.metrics.t_first_shot).toBe(600);
    expect(e.metrics.t_first_dmg).toBeNull();
    expect(e.firstBullet).toBe("miss");
    expect(e.replayMs).toBe(22_000);
  });

  it("R3: all shots on the move, leg hit", () => {
    const e = nth(2);
    expect(e.metrics.moving_shot_share).toBe(1);
    expect(e.firstBullet).toBe("miss"); // the leg hit belongs to the 4th shot
    expect(e.outcome).toBe("lost");
  });

  it("an enemy in the cone with no shot or damage within 3 s is not an engagement", () => {
    const m = standardMatch();
    m.damage = m.damage.filter((d) => d.time_ms < 20_000 || d.time_ms >= 40_000);
    m.shots = m.shots.filter((s) => s.time_ms < 20_000 || s.time_ms >= 40_000);
    const r = analyzeMatch({ match: m, meSubject: ME });
    if (r.status !== "ok") throw new Error();
    expect(r.engagements.map((e) => e.round)).toEqual([1, 3]);
  });

  it("an enemy in the wide cone through a wall long before the fight still gives an engagement, anchored at the flick", () => {
    // R1 with Jett standing in my wide cone (but far off the crosshair) before her peek.
    const m = standardMatch();
    for (const r of m.movement) if (r.character_net_guid === 201 && r.time_ms < 1000) {
      r.pos_x = 1500;
      r.pos_y = 1500; // yaw 45°: inside the 51.5° cone, 40° off the crosshair
    }
    // ...and for 8 s before that: longer than confirmWindowMs before the first shot.
    const r1 = m.rounds[0];
    if (r1) r1.start_ms = -8000;
    for (let t = -8000; t < 0; t += 16) {
      m.movement.push({ time_ms: t, character_net_guid: 101, pos_x: 0, pos_y: 0, pos_z: 0, yaw: 0, pitch: 0, vel_x: 0, vel_y: 0, vel_z: 0 });
      m.movement.push({ time_ms: t, character_net_guid: 201, pos_x: 1500, pos_y: 1500, pos_z: 0, yaw: 0, pitch: 0, vel_x: 0, vel_y: 0, vel_z: 0 });
    }
    const r = analyzeMatch({ match: m, meSubject: ME });
    if (r.status !== "ok") throw new Error();
    const e = r.engagements.find((x) => x.round === 1);
    expect(e?.outcome).toBe("won");
    expect(e?.replayMs).toBeGreaterThan(900);
    expect(Math.abs(e?.metrics.xhair_yaw_err ?? 99)).toBeLessThan(10);
  });

  it("every kill I make or take yields an engagement", () => {
    const { engagements } = run();
    const m = standardMatch();
    const kills = m.damage.filter((d) => d.killed && (d.damager_subject === ME || d.victim_subject === ME) && d.time_ms < 60_000);
    expect(engagements.filter((e) => e.outcome !== "disengaged")).toHaveLength(kills.length);
  });

  it("held angle: an enemy walking into a steady 1° placement reports ~1°, not the near-crosshair threshold", () => {
    const b = new MatchBuilder().round(1, 0, 10_000);
    const meAt = { x: 0, y: 0 };
    const stop = { x: 1500, y: 1500 * Math.tan(Math.PI / 180) }; // 1° right of my crosshair
    b.move(ME, 0, 10_000, () => ({ ...meAt, yaw: 0 }));
    // Jett walks in from 22° right of my crosshair (2000..2300 ms), then stands on the 1° spot.
    b.move(E1, 0, 2801, (t) => (t < 2000 ? { x: 1500, y: 600 } : t < 2300 ? { x: 1500, y: 600 + ((t - 2000) / 300) * (stop.y - 600) } : stop));
    b.move(E2, 0, 10_000, () => ({ x: -3000, y: 0 }));
    b.move(MATE, 0, 10_000, () => ({ x: -500, y: -500 }));
    b.shot(ME, 2800);
    b.hit(ME, E1, 2800, { killed: true, fromPos: meAt, toPos: stop });
    const r = analyzeMatch({ match: b.build("held"), meSubject: ME });
    if (r.status !== "ok") throw new Error(r.status);
    const e = r.engagements[0];
    expect(e?.outcome).toBe("won");
    expect(e?.metrics.xhair_yaw_err).toBeGreaterThan(0.8);
    expect(e?.metrics.xhair_yaw_err).toBeLessThan(1.5);
    // first sight is still when she came near the crosshair, so reaction time stays meaningful
    expect(e?.metrics.t_first_shot).toBeGreaterThan(450);
    expect(e?.metrics.t_first_shot).toBeLessThan(560);
  });

  it("is deterministic", () => {
    expect(JSON.stringify(run())).toBe(JSON.stringify(run()));
  });
});

describe("borrowed metrics (Leetify, OP.GG)", () => {
  it("R1: aim settles once the overshoot is pulled back, head level throughout", () => {
    const e = nth(0);
    expect(e.metrics.settle_ms).toBeGreaterThan(280);
    expect(e.metrics.settle_ms).toBeLessThan(320);
    expect(e.metrics.off_head_share).toBe(0);
  });

  /** Jett stands 1° right of my crosshair from 1000 ms; I aim at her feet, then raise to her head at `raiseAt`, shoot at 1600. */
  function lowAim(raiseAt: number, hitAt = 1610) {
    const b = new MatchBuilder().round(1, 0, 10_000);
    const meAt = { x: 0, y: 0 };
    const jett = { x: 1500, y: 1500 * Math.tan(Math.PI / 180) };
    b.move(ME, 0, 10_000, (t) => ({ ...meAt, yaw: 0, pitch: t < raiseAt ? -5 : 0 }));
    b.move(E1, 0, 3000, (t) => (t < 1000 ? { x: 1500, y: 3000 } : jett));
    b.move(E2, 0, 10_000, () => ({ x: -3000, y: 0 }));
    b.move(MATE, 0, 10_000, () => ({ x: -500, y: -500 }));
    b.shot(ME, 1600);
    b.hit(ME, E1, hitAt, { killed: true, fromPos: meAt, toPos: jett });
    const r = analyzeMatch({ match: b.build("low"), meSubject: ME });
    if (r.status !== "ok") throw new Error(r.status);
    const e = r.engagements[0];
    if (!e) throw new Error("no engagement");
    return e;
  }

  it("off_head_share: crosshair at the feet for most of the approach", () => {
    const e = lowAim(1500);
    expect(e.metrics.off_head_share).toBeGreaterThan(0.6);
    expect(lowAim(0).metrics.off_head_share).toBe(0);
  });

  it("t_first_dmg of a second or more is not measured (Leetify)", () => {
    // Held on her for 3 s before the first hit: not a reaction.
    const b = new MatchBuilder().round(1, 0, 10_000);
    const jett = { x: 1500, y: 10 };
    b.move(ME, 0, 10_000, () => ({ x: 0, y: 0, yaw: 0 }));
    b.move(E1, 0, 5000, () => jett);
    b.move(E2, 0, 10_000, () => ({ x: -3000, y: 0 }));
    b.move(MATE, 0, 10_000, () => ({ x: -500, y: -500 }));
    b.shot(ME, 4000);
    b.hit(ME, E1, 4005, { killed: true, fromPos: { x: 0, y: 0 }, toPos: jett });
    const r = analyzeMatch({ match: b.build("slow"), meSubject: ME });
    if (r.status !== "ok") throw new Error(r.status);
    expect(r.engagements[0]?.metrics.t_first_shot).toBeGreaterThanOrEqual(1000);
    expect(r.engagements[0]?.metrics.t_first_dmg).toBeNull();
  });

  it("a fight I was flashed in is kept but not measured or clipped", () => {
    const plain = run();
    const fight = plain.engagements[0];
    if (!fight) throw new Error("no fight");
    const flashed = (start: number, guid = 101) => {
      const m = standardMatch();
      m.debuffs = [{ kind: "blind", character_net_guid: guid, start_ms: start, end_ms: start + 1000 }];
      const r = analyzeMatch({ match: m, meSubject: ME });
      if (r.status !== "ok") throw new Error(r.status);
      return r;
    };
    const r = flashed(fight.replayMs - 500);
    expect(r.engagements).toHaveLength(plain.engagements.length);
    expect(r.engagements[0]?.outcome).toBe(fight.outcome);
    expect(Object.values(r.engagements[0]?.metrics ?? {}).every((v) => v === null)).toBe(true);
    expect(r.clips.some((c) => c.engagementId === fight.id)).toBe(false);
    // Somebody else's flash, or one long over, changes nothing.
    expect(flashed(fight.replayMs - 500, 201).engagements).toEqual(plain.engagements);
    expect(flashed(fight.replayMs - 5000).engagements).toEqual(plain.engagements);
  });

  it("moving shots are a share of run speed (25% of 540 = 135 cm/s)", () => {
    const at = (vy: number) => {
      const m = standardMatch();
      m.movement = m.movement.map((r) => (r.character_net_guid === 101 && r.vel_y === 400 ? { ...r, vel_y: vy } : r));
      const r = analyzeMatch({ match: m, meSubject: ME });
      if (r.status !== "ok") throw new Error(r.status);
      return r.engagements[2]?.metrics.moving_shot_share;
    };
    expect(at(120)).toBe(0);
    expect(at(150)).toBe(1);
  });
});

describe("report", () => {
  it("is contract-valid, ≤ 600 tokens, with template lines", () => {
    const { report, clips } = run();
    WeaknessReport.parse(report);
    expect(estimateTokens(report)).toBeLessThanOrEqual(DEFAULT_CONFIG.report.maxTokens);
    expect(report.clips.length).toBeGreaterThan(0);
    expect(new Set(report.clips.map((c) => c.dominant)).size).toBe(report.clips.length);
    for (const c of report.clips) expect(c.line).toMatch(/^R\d+ \d+:\d{2} · .+ · (won|lost|traded|disengaged)$/);
    expect(clips.map((c) => c.rank)).toEqual(report.clips.map((_, i) => i + 1));
    expect(report.bias.text).toMatch(/left/);
  });

  it("a full 3-clip report with long agent names stays under budget", () => {
    const m = standardMatch();
    for (const p of m.players) p.agent = "Brimstone-Brimstone";
    const r = analyzeMatch({ match: m, meSubject: ME, meta: { mode: "Competitive", score: "13-11", playedAt: 1_766_000_000_000 } });
    if (r.status !== "ok") throw new Error();
    expect(estimateTokens(r.report)).toBeLessThanOrEqual(600);
  });
});

describe("smokes", () => {
  it("block the line through them, not the one beside or short of them", () => {
    const s = { x: 1000, y: 0, z: 0, size: 400 };
    const eye = { x: 0, y: 0, z: 160 };
    expect(throughSmoke(eye, { x: 2000, y: 0, z: 160 }, s)).toBe(true);
    expect(throughSmoke(eye, { x: 2000, y: 2000, z: 160 }, s)).toBe(false);
    expect(throughSmoke(eye, { x: 500, y: 0, z: 160 }, s)).toBe(false);
    expect(toZones([{ cls: "Zone_Wraith_4_Smoke_C", x: 1, y: 2, z: 3, yaw: 0, start: 5, end: null }, { cls: "Other_C", x: 0, y: 0, z: 0, yaw: 0, start: 0, end: 1 }])).toMatchObject([{ kind: "smoke", start_ms: 5 }]);
  });
});

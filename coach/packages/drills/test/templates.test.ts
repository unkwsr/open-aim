import { describe, expect, it } from "vitest";
import { AiDrill, DrillTemplate } from "@vaim-coach/contracts";
import { checkGenerated, checkScenarioFiles, fileNameFor, generateDrill, parseDoc, severityFromZ } from "../src/index.js";
import { NOW } from "./helpers.js";

const all = DrillTemplate.options.map((t) => generateDrill(t, {}, NOW));

describe("templates", () => {
  it.each(DrillTemplate.options)("%s is a valid AI drill", (t) => {
    const d = generateDrill(t, { severity: 0.8, yawBiasDeg: 4 }, NOW);
    expect(AiDrill.safeParse(d).success).toBe(true);
    expect(d.item.name.startsWith("AI · ")).toBe(true);
    expect(checkGenerated(d)).toEqual({ ok: true, errors: [] });
  });

  it("passes the build-scenarios --check rules as one folder", () => {
    const files = all.map((d) => ({ file: fileNameFor(d.item.name), data: JSON.parse(JSON.stringify(d)) }));
    expect(checkScenarioFiles(files)).toEqual({ ok: true, errors: [] });
  });

  it("is deterministic and idempotent by name", () => {
    expect(generateDrill("micro_flick", { severity: 0.3 }, NOW)).toEqual(generateDrill("micro_flick", { severity: 0.3 }, NOW));
    // Re-generating with other params keeps the code, so it replaces the old copy.
    expect(generateDrill("micro_flick", { severity: 0.9 }, NOW).item.shareCode).toBe(generateDrill("micro_flick", {}, NOW).item.shareCode);
  });

  it("severity tightens the drill", () => {
    const r = (s: number) => Number(parseDoc(generateDrill("micro_flick", { severity: s }, NOW)).actors[0]?.body.radius);
    expect(r(1)).toBeLessThan(r(0));
    const quiet = (s: number) => parseDoc(generateDrill("hold_swing", { severity: s }, NOW)).dispatchers?.[0]?.interval[1] ?? 0;
    expect(quiet(1)).toBeGreaterThan(quiet(0));
  });

  it("aim bias moves targets to the side you miss", () => {
    // yaw > 0 = crosshair sat left of the target, so targets lean right (+x).
    const x = (yaw: number) => parseDoc(generateDrill("pre_aim_map", { yawBiasDeg: yaw }, NOW)).spawners[0]?.position.x;
    expect(x(5)).toBeGreaterThan(0);
    expect(x(-5)).toBeLessThan(0);
    expect(generateDrill("pre_aim_map", { pitchBiasDeg: 2 }, NOW).item.description).toContain("2.0° low");
  });

  it("tracking is a tracking-scored strafing bot, faster when severe", () => {
    const doc = (s: number) => parseDoc(generateDrill("tracking", { severity: s }, NOW));
    expect(doc(0.5).rules).toMatchObject({ scoring: "tracking", targetsInvincible: true, trackNoFire: true });
    const speed = (s: number) => (doc(s).actors[0]?.behaviors[0] as { kind: string; speed: number[] });
    expect(speed(0).kind).toBe("strafe");
    expect(speed(1).speed[0]).toBeGreaterThan(speed(0).speed[0] ?? 0);
  });

  it.each(DrillTemplate.options)("%s stays valid with every targeting param", (t) => {
    for (const flickDir of ["left", "right", "up", "down", "mixed"] as const) {
      for (const [lo, hi] of [[2, 6], [20, 60], [40, 10]] as const) {
        for (const distanceM of [3, 10, 40]) {
          const d = generateDrill(t, { severity: 1, flickDir, flickMinDeg: lo, flickMaxDeg: hi, distanceM, targetSpeed: 7, strafeChanges: "erratic", headOnly: true }, NOW);
          expect(checkGenerated(d)).toEqual({ ok: true, errors: [] });
        }
      }
    }
  });

  it("no targeting params = the same drill as before (only shareCode-stable fields differ by params)", () => {
    const base = parseDoc(generateDrill("micro_flick", { severity: 0.5 }, NOW));
    expect(base.spawners).toHaveLength(1);
    expect(base.spawners[0]?.position).toEqual({ x: 0, y: 1.6, z: 0 });
    expect(parseDoc(generateDrill("calibration_flicks", {}, NOW)).blocks[1]?.size.x).toBe(12);
  });

  it("flickDir puts the targets on the weak side at the measured flick size", () => {
    const doc = (flickDir: "left" | "right" | "up" | "down", distanceM = 10) =>
      parseDoc(generateDrill("micro_flick", { flickDir, flickMinDeg: 8, flickMaxDeg: 16, distanceM }, NOW));
    const deg = (a: number, b: number) => (Math.atan2(a, b) * 180) / Math.PI;
    const left = doc("left");
    const [weak, reset] = left.spawners;
    expect(reset?.position.x).toBe(0);
    expect(left.actors.map((a) => a.id)).toEqual(["actor-1", "actor-2"]);
    expect(weak?.position.x).toBeLessThan(0);
    // Band edges seen from the player (10 m away): 8° .. 16° to the left.
    const near = -(weak?.position.x ?? 0) - (weak?.size.x ?? 0) / 2, far = -(weak?.position.x ?? 0) + (weak?.size.x ?? 0) / 2;
    expect(deg(near, 10)).toBeCloseTo(8, 1);
    expect(deg(far, 10)).toBeCloseTo(16, 1);
    expect(doc("right").spawners[0]?.position.x).toBeGreaterThan(0);
    const up = doc("up").spawners, down = doc("down").spawners;
    expect(up[0]?.position.y).toBeGreaterThan(up[1]?.position.y ?? 0);
    expect(down[0]?.position.y).toBeLessThan(down[1]?.position.y ?? 0);
    expect((down[0]?.position.y ?? 0) - (down[0]?.size.y ?? 0) / 2).toBeGreaterThanOrEqual(0.3);
    // Distance moves the plane.
    expect(doc("left", 20).spawners[0]?.position.z).toBe(-10);
    expect(generateDrill("micro_flick", { flickDir: "left", flickMinDeg: 8, flickMaxDeg: 16 }, NOW).item.description).toContain("flick left 8-16°");
  });

  it("mixed with a band sizes the panel to the band", () => {
    const sp = parseDoc(generateDrill("calibration_flicks", { flickDir: "mixed", flickMinDeg: 5, flickMaxDeg: 10 }, NOW)).spawners[0];
    expect(sp?.size.x).toBeCloseTo(2 * 10 * Math.tan((10 * Math.PI) / 180), 1);
    expect(sp?.minAngularGapFromPrevious).toBe(5);
  });

  it("tracking honours speed, direction changes and distance; bots honour headOnly", () => {
    const doc = parseDoc(generateDrill("tracking", { targetSpeed: 6.75, strafeChanges: "erratic", distanceM: 12 }, NOW));
    const strafe = doc.actors[0]?.behaviors[0] as unknown as { speed: number[]; stopGo: { move: number[]; stop: number[] } };
    expect(strafe.speed).toEqual([6.75, 6.75]);
    expect(strafe.stopGo).toEqual({ move: [0.25, 0.8], stop: [0.08, 0.3] });
    expect(doc.spawners[0]?.position.z).toBe(-2);
    const hold = parseDoc(generateDrill("hold_swing", { headOnly: true, distanceM: 25 }, NOW));
    expect(hold.rules).toMatchObject({ headshotOnly: true });
    expect(hold.blocks.find((b) => b.id === "pillar-l")?.position.z).toBe(-15);
    expect(parseDoc(generateDrill("hold_swing", {}, NOW)).rules).not.toHaveProperty("headshotOnly");
  });

  it("rejects bad params (MCP input is untrusted)", () => {
    expect(() => generateDrill("micro_flick", { flickDir: "diagonal" } as never, NOW)).toThrow();
    expect(() => generateDrill("tracking", { targetSpeed: 50 }, NOW)).toThrow();
    expect(() => generateDrill("micro_flick", { severity: 3 }, NOW)).toThrow();
    expect(() => generateDrill("micro_flick", { evil: 1 } as never, NOW)).toThrow();
  });

  it("severityFromZ maps z 1..4 to 0..1", () => {
    expect([0, 1, 2.5, 4, 9].map(severityFromZ)).toEqual([0, 0, 0.5, 1, 1]);
  });
});

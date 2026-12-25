import { describe, expect, it } from "vitest";
import { codeOf, drillForClip, drillsForReport, mapIdOf, pickPreAim, templateWeights } from "../src/index.js";
import { CATALOG, NOW, report } from "./helpers.js";

describe("maps", () => {
  it("normalises display names, codenames and replay paths", () => {
    expect(["Haven", "triad", "/Game/Maps/Triad/Triad", "Split", "nowhere", null].map(mapIdOf)).toEqual(["triad", "triad", "triad", "bonsai", null, null]);
  });
});

describe("plan", () => {
  it("picks a real pre-aim on the same map, easy or hard by severity, never one of ours", () => {
    expect(pickPreAim(CATALOG, "triad", 0.2)?.code).toBe("aaaa000000000001");
    expect(pickPreAim(CATALOG, "triad", 0.9)?.code).toBe("aaaa000000000002");
    expect(pickPreAim(CATALOG, "bonsai", 0.5)).toBeNull();
  });

  it("weights templates from clips and baselines", () => {
    const r = report([["overshoot", 2.5], ["flick_err", 3.1], ["t_first_shot", 1.2]], {
      metrics: [
        { metric: "moving_shot_share", median: 0.4, baseline: 0.2, n: 30, provisional: false },
        { metric: "xhair_yaw_err", median: 9, baseline: 3, n: 10, provisional: true },
      ],
    });
    expect(templateWeights(r)).toEqual({ micro_flick: 3.1, hold_swing: 1.2, counter_strafe: 3 });
  });

  it("drillsForReport: distinct lessons, strongest first, map drills when the lobby has one", () => {
    const r = report([["xhair_yaw_err", 3.5], ["overshoot", 2], ["xhair_pitch_err", 3]]);
    const out = drillsForReport(r, { catalog: CATALOG, now: NOW });
    expect(out.map((c) => c.template)).toEqual(["pre_aim_map", "micro_flick"]);
    expect(out[0]).toMatchObject({ kind: "existing", ref: { code: "aaaa000000000002" } });
    expect(out[1]?.kind).toBe("generated");
  });

  it("drillForClip falls back to a generated arena drill off-map", () => {
    const c = drillForClip({ dominant: "xhair_pitch_err", z: 2 }, { catalog: CATALOG, now: NOW, map: "Lotus" });
    expect(c.kind).toBe("generated");
    expect(codeOf(c)).toMatch(/^[0-9a-f]{16}$/);
  });
});

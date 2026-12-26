import { describe, expect, it } from "vitest";
import { Motion } from "../src/pov/motion.js";
import { cameraTurn, gunAt, motionFor, toMap, verticalFov } from "../src/pov/scene.js";

describe("pov scene maths", () => {
  it("camera looks along the replay's aim: +X is map -Z, yaw grows right", () => {
    expect(toMap([100, 200, 300])).toEqual([2, 3, -1]);
    // three.js camera forward for rotation y (pitch 0) is (-sin y, 0, -cos y).
    const forward = (yaw: number) => [-Math.sin(cameraTurn(yaw, 0).y), -Math.cos(cameraTurn(yaw, 0).y)];
    const ue = (yaw: number) => toMap([Math.cos((yaw * Math.PI) / 180) * 100, Math.sin((yaw * Math.PI) / 180) * 100, 0]);
    for (const yaw of [0, 37, 90, 200, 315]) {
      expect(forward(yaw)[0]).toBeCloseTo(ue(yaw)[0]);
      expect(forward(yaw)[1]).toBeCloseTo(ue(yaw)[2]);
    }
    expect(verticalFov()).toBeCloseTo(70.53, 1);
  });

  it("picks the stride from speed and direction, and never one that does not exist", () => {
    const all = () => true;
    expect(motionFor(0, 0, all)).toBe("stand:vandal");
    expect(motionFor(5.4, -90, all)).toBe("runW:vandal");
    expect(motionFor(2, 135, all)).toBe("walkSE:vandal");
    expect(motionFor(5.4, 90, () => false)).toBe("walk:vandal");
  });
});

describe("match data", () => {
  it("finds a pose between two rows, turns the short way, and leaves holes empty", () => {
    const rows = [0, 0, 0, 0, 350, 355, 100, 100, 200, 0, 10, 5, 1000, 0, 0, 0, 0, 0];
    const m = new Motion(new Float32Array([...rows, 0, 7, 7, 7, 0, 0]), [{ guid: "a", from: 0, rows: 3 }, { guid: "b", from: 3, rows: 1 }]);
    const p = m.poseAt("a", 50);
    expect(p?.pos).toEqual([50, 100, 0]);
    expect(((p?.yaw ?? 1) + 360) % 360).toBeCloseTo(0);
    expect(p?.pitch).toBeCloseTo(0);
    expect(m.poseAt("a", 600)).toBeNull();
    expect(m.poseAt("b", 10)?.pos).toEqual([7, 7, 7]);
    expect(m.poseAt("a", -1)).toBeNull();
    expect(m.poseAt("nobody", 0)).toBeNull();
    expect(() => new Motion(new Float32Array(6), [{ guid: "a", from: 0, rows: 2 }])).toThrow(/cut short/);
  });

  it("holds the gun fired next in the round, else the last one before", () => {
    const shots = [{ t: 100, weapon: "Classic" }, { t: 900, weapon: "Vandal" }, { t: 2500, weapon: null }];
    expect(gunAt(shots, { start: 0, end: 1000 }, 50)).toBe("Classic");
    expect(gunAt(shots, { start: 0, end: 1000 }, 600)).toBe("Vandal");
    expect(gunAt(shots, { start: 0, end: 1000 }, 999)).toBe("Vandal");
    expect(gunAt(shots, { start: 2000, end: 3000 }, 2100)).toBe("Vandal");
    expect(gunAt([], { start: 0, end: 1 }, 0)).toBeNull();
  });
});

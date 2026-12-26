import { describe, expect, it } from "vitest";
import { Hud, type HudState } from "../src/pov/hud.js";

/** A 2D context that records fillText calls and accepts everything else. */
function fakeContext(texts: string[]): CanvasRenderingContext2D {
  const gradient = { addColorStop: () => {} };
  return new Proxy({} as Record<string | symbol, unknown>, {
    get(target, key) {
      if (key in target) return target[key];
      if (key === "fillText") return (t: string) => texts.push(t);
      if (key === "measureText") return (t: string) => ({ width: t.length * 10 });
      if (key === "createRadialGradient") return () => gradient;
      return () => {};
    },
    set(target, key, value) {
      target[key] = value;
      return true;
    },
  }) as unknown as CanvasRenderingContext2D;
}

const base: HudState = { dead: false, hurt: false, hit: null, head: null, frozen: false, enemy: "Sage", debuff: null, t: 1000 };

describe("hud labels", () => {
  const draw = (s: Partial<HudState>) => {
    const texts: string[] = [];
    new Hud(fakeContext(texts), null, { perHeight: 1 / 1080, stretch: 1 }).draw({ ...base, ...s }, 1920, 1080);
    return texts;
  };

  it("writes plates in capitals, keeping the seconds unit", () => {
    expect(draw({ dead: true })).toEqual(["YOU DIED"]);
    expect(draw({ debuff: { kind: "blind", from: 0, to: 2300 } })).toEqual(["FLASHED 1.3s"]);
  });

  it("names the gap to the enemy's head when stopped at first sight", () => {
    expect(draw({ frozen: true, head: { x: 900, y: 500, front: true, yaw: -6, pitch: 4 } })).toEqual(["SAGE'S HEAD: 6° LEFT, 4° UP"]);
  });
});
